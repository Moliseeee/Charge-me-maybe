"""Independent, synthetic operations and balanced radial-network checks.

The simulation starts with the original request denominator, not the requests
the planning optimiser elected to serve.  A destination-parking vehicle keeps
the charging position until its departure; bus reservations are applied before
public arrivals.  Network parameters are explicitly synthetic.
"""
from __future__ import annotations

from collections import defaultdict
import heapq
import math
import numpy as np


def _records(value):
    return list(value.values()) if isinstance(value, dict) else list(value)


def radial_power_flow(case, site_loads):
    """Forward/backward sweep, 3-phase balanced loads, no external package.

    site_loads is {(node, site): a length-H array of grid-side kW}.
    The voltage and trunk impedance come from the explicitly synthetic feeder
    data (0.4 kV in the reference case). Individual synthetic station laterals
    are added. This does not establish feasibility of a real city grid.
    """
    sites = {s['id']: s for s in _records(case['sites'])}
    feeders = {f['id']: f for f in _records(case['feeders'])}
    nodes = _records(case['nodes'])
    nslots = int(case.get('nslots', 336))
    voltage_ll = float(case.get('network_voltage_kv', next(iter(feeders.values())).get('voltage_kv', 20.0))) * 1000
    v0 = voltage_ll / math.sqrt(3)
    pf = float(case.get('network_power_factor', 0.95))
    q_ratio = math.tan(math.acos(pf))
    # The tree is rooted at 0; one trunk per feeder, one lateral per station.
    buses = ['slack'] + [f'f:{f}' for f in feeders] + [f's:{j}' for j in sites]
    index = {b: i for i, b in enumerate(buses)}
    parent = np.zeros(len(buses), dtype=int)
    z = np.zeros(len(buses), dtype=complex)
    amp_limit = np.ones(len(buses)) * float(case.get('network_thermal_a', 150))
    for fid, f in feeders.items():
        i = index[f'f:{fid}']
        km = float(f.get('line_km', 2.0))
        z[i] = complex(f.get('resistance_ohm', f.get('r_ohm_km', 0.18) * km), f.get('reactance_ohm', f.get('x_ohm_km', 0.12) * km))
        amp_limit[i] = float(f.get('thermal_a', f.get('thermal_kw', 150) * 1000 / (math.sqrt(3) * voltage_ll * pf)))
    for sid, s in sites.items():
        i = index[f's:{sid}']
        parent[i] = index[f'f:{s["feeder"]}']
        z[i] = complex(s.get('lateral_resistance_ohm', .002), s.get('lateral_reactance_ohm', .001))
        amp_limit[i] = float(s.get('lateral_thermal_a', s.get('cabinet_kw', 100) * 1000 / (math.sqrt(3) * voltage_ll * pf)))
    worst_voltage = 1.0
    worst_ratio = 0.0
    violations = []
    convergence_failures = 0
    for node in nodes:
        nid = node['id']
        for h in range(nslots):
            p = np.zeros(len(buses))
            for fid, f in feeders.items():
                background = f.get('background', f.get('other', f.get('background_kw', 0.0)))
                if isinstance(background, dict):
                    background = background.get(nid, background.get(str(nid), 0.0))
                if isinstance(background, (list, tuple, np.ndarray)):
                    background = background[h]
                p[index[f'f:{fid}']] = float(background)
            for sid in sites:
                values = site_loads.get((nid, sid), np.zeros(nslots))
                p[index[f's:{sid}']] = float(values[h])
            power = p * 1000 / 3 * complex(1, q_ratio)
            v = np.ones(len(buses), dtype=complex) * v0
            branch = np.zeros(len(buses), dtype=complex)
            for _ in range(100):
                previous = v.copy()
                current = np.conj(power / v)
                branch[:] = current
                for i in range(len(buses) - 1, 0, -1):
                    branch[parent[i]] += branch[i]
                for i in range(1, len(buses)):
                    v[i] = v[parent[i]] - z[i] * branch[i]
                if np.max(np.abs(v - previous)) <= 1e-7:
                    break
            else:
                convergence_failures += 1
            voltage = np.abs(v) / v0
            ratio = np.abs(branch[1:]) / amp_limit[1:]
            worst_voltage = min(worst_voltage, float(voltage.min()))
            worst_ratio = max(worst_ratio, float(ratio.max(initial=0)))
            if voltage.min() < 0.95 - 1e-6 or voltage.max() > 1.05 + 1e-6 or ratio.max(initial=0) > 1 + 1e-6:
                violations.append({'node': nid, 'h': h, 'vmin_pu': float(voltage.min()), 'thermal_ratio': float(ratio.max(initial=0))})
    return {'method': 'balanced radial backward-forward sweep', 'synthetic_network': True,
            'voltage_ll_kv': voltage_ll / 1000, 'power_factor': pf,
            'min_voltage_pu': worst_voltage, 'max_thermal_ratio': worst_ratio,
            'violations': violations, 'convergence_failures': convergence_failures,
            'passed': not violations and convergence_failures == 0}


def simulate(case, result, repetitions=20, seed=20261001):
    """Fixed construction, independent sampled vehicle arrivals and FIFO waits.

    Charging tariffs and path alternatives in this synthetic case have not been
    calibrated.  Public selection minimises synthetic travel plus predicted wait;
    no behavioural-equilibrium claim is made.  ESS/PV operate on the planning
    schedule, with nonnegative imported power and PV curtailment when necessary.
    """
    try:
        from .validation import values_map, asset_state, ancestry
    except ImportError:
        from validation import values_map, asset_state, ancestry
    if not result.get('solution'):
        return {'status': 'not_run', 'reason': 'no feasible planning solution'}
    vals = values_map(result)
    sites = {s['id']: s for s in _records(case['sites'])}
    chargers = {k['id']: k for k in _records(case['charger_types'])}
    arcs = {a['id']: a for a in case['arcs']}
    menus = {m['id']: m for m in case['menus']}
    reqs = {r['id']: r for r in case['requests']}
    by_request = defaultdict(list)
    for a in arcs.values():
        by_request[a['request']].append(a)
    selected = [menus[b['menu']] for b in result['solution'].get('selected_bus', [])]
    nslots = int(case.get('nslots', case.get('slots', 336)))
    dt = float(case.get('dt', 0.5))
    energy = {(e['node'], e['site'], e['h']): e for e in result['solution'].get('energy', [])}
    runs = []
    aggregate_load = {}
    nodes = {n['id']: n for n in _records(case['nodes'])}
    feeders = {f['id']: f for f in _records(case['feeders'])}
    projects = _records(case['grid_projects'])

    def guaranteed(nid, sid, kid, h, guns):
        site = sites[sid]
        failures = site.get('faults', {}).get(nid, {}).get(kid, {}).get(str(h % nslots), 0)
        available = max(0, guns - failures)
        if site['owner'] == 'F':
            available = min(available, site.get('firm', {}).get(nid, {}).get(kid, {}).get(str(h % nslots), guns))
        return available

    def input_estimate(nid, sid, h, ev):
        e = energy.get((nid, sid, h), {})
        return max(0, ev + e.get('c', 0) - e.get('d', 0) - e.get('pv', 0))

    def feeder_capacity(nid, fid):
        cap = feeders[fid]['capacity']
        for p in projects:
            if p['feeder'] == fid:
                for an in ancestry(case, nid):
                    if nodes[an]['year'] <= nodes[nid]['year'] - p['lead']:
                        cap += p['gain_feeder'] * vals.get(('z', p['id'], an), 0)
        return cap
    for replication in range(repetitions):
        rng = np.random.default_rng(seed + replication)
        busy = {}
        reservation = defaultdict(list)
        loads = {(n['id'], sid): np.zeros(nslots) for n in _records(case['nodes']) for sid in sites}
        segments = defaultdict(list)

        def add_piece(node, sid, start, finish, power):
            start, finish = max(0, start), min(nslots * dt, finish)
            for hh in range(int(math.floor(start / dt)), int(math.ceil(finish / dt))):
                left = max(start, hh * dt) - hh * dt
                right = min(finish, (hh + 1) * dt) - hh * dt
                if right > left + 1e-10:
                    segments[(node, sid, hh % nslots)].append((left, right, power))
        # Each bus reservation is a concrete interval on a concrete available gun.
        reservation_conflicts = []
        for m in sorted((m for m in selected if m.get('site') is not None), key=lambda x: (str(x['node']), x['start'])):
            key = (m['node'], m['site'], m['k'])
            capacity = int(asset_state(case, vals, m['node'], m['site'])['guns'].get(m['k'], 0))
            if key not in busy:
                busy[key] = [[] for _ in range(capacity)]
            start, finish = m['start'] * dt, m['end'] * dt
            chosen = None
            for gun, intervals in enumerate(busy[key]):
                available = all(gun < guaranteed(m['node'], m['site'], m['k'], h, capacity) for h in m['occupancy'])
                if available and all(finish <= old_s or start >= old_e for old_s, old_e in intervals):
                    chosen = gun
                    intervals.append((start, finish))
                    intervals.append((start - nslots * dt, finish - nslots * dt))
                    intervals.append((start + nslots * dt, finish + nslots * dt))
                    break
            if chosen is None:
                reservation_conflicts.append(m['id'])
            for h, output in m.get('power_profile', m.get('output_profile', [])):
                loads[(m['node'], m['site'])][h % nslots] += output / chargers[m['k']]['eta']
                segments[(m['node'], m['site'], h % nslots)].append((0, output * dt / chargers[m['k']]['power'], chargers[m['k']]['power'] / chargers[m['k']]['eta']))
        fleet_fixed = []
        fleet_conflicts = []
        for action in result['solution'].get('assignments', []):
            a = arcs[action['arc']]
            r = reqs[a['request']]
            if r['g'] != 'fleet': continue
            sid, kid, nid = a['site'], a['k'], r['node']
            key = (nid, sid, kid)
            guns = int(asset_state(case, vals, nid, sid)['guns'].get(kid, 0))
            if key not in busy: busy[key] = [[] for _ in range(guns)]
            for _ in range(int(round(action['count']))):
                start, release = a['start'] * dt, a['release'] * dt
                chosen = None
                for gun, intervals in enumerate(busy[key]):
                    if all(gun < guaranteed(nid, sid, kid, h, guns) for h in a['occupancy']) and all(release <= left or start >= right for left, right in intervals):
                        chosen = gun
                        intervals.extend(((start, release), (start - nslots * dt, release - nslots * dt), (start + nslots * dt, release + nslots * dt)))
                        break
                if chosen is None:
                    fleet_conflicts.append(r['id']); continue
                fleet_fixed.append((r, sid))
                for h, output in a['power_profile']:
                    loads[(nid, sid)][h] += output / chargers[kid]['eta']
                    segments[(nid, sid, h)].append((0, output * dt / chargers[kid]['power'], chargers[kid]['power'] / chargers[kid]['eta']))
        # For chronological processing each request becomes an indivisible event.
        events = []
        original_count = original_kwh = 0.0
        for r in reqs.values():
            original_count += r['count']
            original_kwh += r['count'] * r['e']
            if r['g'] == 'fleet': continue
            integer = int(math.floor(r['count']))
            count = integer + int(rng.random() < r['count'] - integer)
            for q in range(count):
                jitter = rng.uniform(0, min(dt / 2, max(0, (r['dep'] - r['arr']) * dt / 8)))
                arr = r['arr'] * dt + jitter
                e = r['e'] * rng.uniform(0.95, 1.05)
                heapq.heappush(events, (str(r['node']), arr, r['id'], q, e, False))
                if r['g'] == 'private' and r['dep'] > nslots:
                    # Periodic previous-week parked vehicles occupy Monday guns.
                    heapq.heappush(events, (str(r['node']), arr - nslots * dt, r['id'], q, e, True))
        served = len(fleet_fixed)
        rejected = int(round(sum(r['count'] for r in reqs.values() if r['g'] == 'fleet'))) - served
        kwh = sum(r['e'] for r, _ in fleet_fixed)
        waits = []
        group = defaultdict(lambda: {'arrivals': 0, 'served': 0, 'kwh': 0.0})
        delivered_by_node = defaultdict(float)
        delivered_owned_by_node = defaultdict(float)
        arrival_by_node = defaultdict(int)
        served_by_node = defaultdict(int)
        for r, sid in fleet_fixed:
            label = (r['node'], case['regions'].get(str(r['zone']), case['regions'].get(r['zone'])), r['g'])
            group[label]['arrivals'] += 1; group[label]['served'] += 1; group[label]['kwh'] += r['e']
            delivered_by_node[r['node']] += r['e']
            if sites[sid]['owner'] != 'F': delivered_owned_by_node[r['node']] += r['e']
            arrival_by_node[r['node']] += 1; served_by_node[r['node']] += 1
        while events:
            _, arr, rid, _, e, carry = heapq.heappop(events)
            r = reqs[rid]
            node = r['node']
            label = (node, r.get('region', case['regions'][str(r['zone'])] if str(r['zone']) in case['regions'] else case['regions'][r['zone']]), r['g'])
            if not carry:
                group[label]['arrivals'] += 1
                arrival_by_node[node] += 1
            candidates = []
            seen = set()
            for a in by_request[rid]:
                pair = (a['site'], a['k'])
                if pair in seen:
                    continue
                seen.add(pair)
                sid, kid = pair
                state = asset_state(case, vals, node, sid)
                if not state['active'] or not state['grid_ready']:
                    continue
                key = (node, sid, kid)
                guns = int(state['guns'].get(kid, 0))
                if key not in busy:
                    busy[key] = [[] for _ in range(guns)]
                travel = float(a.get('travel_h', a.get('distance_minutes', 0.0) / 60))
                arrival = arr + travel
                duration = e / chargers[kid]['power']
                departure = r['dep'] * dt - (nslots * dt if carry else 0)
                for gun, intervals in enumerate(busy[key]):
                    start = arrival
                    # Earliest interval avoiding all existing/private/bus occupancy.
                    release = departure if r.get('g') == 'private' else start + duration
                    for _ in range(len(intervals) + 2):
                        conflict = next(((s, f) for s, f in sorted(intervals) if start < f and release > s), None)
                        if conflict is None:
                            break
                        start = conflict[1]
                        release = departure if r.get('g') == 'private' else start + duration
                    finish = start + duration
                    if finish > departure + 1e-9 or start - arrival > float(r.get('max_wait_h', 0.75)):
                        continue
                    occupied = list(range(int(math.floor(start / dt)), int(math.ceil(release / dt))))
                    # Guns unavailable under a known design fault are not assigned.
                    if any(gun >= guaranteed(node, sid, kid, h, guns) for h in occupied):
                        continue
                    power = chargers[kid]['power'] / chargers[kid]['eta']
                    extra = {}
                    for hh in range(max(0, int(math.floor(start / dt))), min(nslots, int(math.ceil(finish / dt)))):
                        h = hh % nslots
                        # Conservative full instantaneous power for a touched slot.
                        extra[h] = power
                    resource_ok = True
                    fid = sites[sid]['feeder']
                    for h, additional in extra.items():
                        boundaries = {0.0, dt}
                        for other, st in sites.items():
                            if st['feeder'] == fid:
                                for aleft, aright, _ in segments[(node, other, h)]: boundaries.update((aleft, aright))
                        intervals = sorted(boundaries)
                        for left, right in zip(intervals, intervals[1:]):
                            mid = (left + right) / 2
                            existing = {other: sum(p for l, rr, p in segments[(node, other, h)] if l <= mid < rr) for other, st in sites.items() if st['feeder'] == fid}
                            after = existing[sid] + additional
                            if after > sites[sid]['cabinet_kw'] + 1e-6 or input_estimate(node, sid, h, after) > state['grid_capacity'] + 1e-6:
                                resource_ok = False; break
                            bg = feeders[fid].get('background', [0] * nslots)[h]
                            total = bg + sum(input_estimate(node, other, h, existing[other] + (additional if other == sid else 0)) for other, st in sites.items() if st['feeder'] == fid)
                            if total > feeder_capacity(node, fid) + 1e-6:
                                resource_ok = False; break
                        if not resource_ok: break
                    if not resource_ok:
                        continue
                    candidates.append((travel + start - arrival, sid, kid, gun, start, finish, release, arrival))
            if not candidates:
                if not carry: rejected += 1
                continue
            _, sid, kid, gun, start, finish, release, arrival = min(candidates)
            busy[(node, sid, kid)][gun].append((start, release))
            if not carry:
                served += 1
                kwh += e
                waits.append(start - arrival)
                group[label]['served'] += 1
                group[label]['kwh'] += e
                delivered_by_node[node] += e
                if sites[sid]['owner'] != 'F': delivered_owned_by_node[node] += e
                served_by_node[node] += 1
            for h in range(max(0, int(math.floor(start / dt))), min(nslots, int(math.ceil(finish / dt)))):
                overlap = max(0, min(finish, (h + 1) * dt) - max(start, h * dt))
                loads[(node, sid)][h % nslots] += chargers[kid]['power'] / chargers[kid]['eta'] * overlap / dt
            add_piece(node, sid, start, finish, chargers[kid]['power'] / chargers[kid]['eta'])
        # Replay admissible ESS dispatch and PV curtailment with real SOC.
        # Lower actual load may reduce discharge; no energy is silently lost.
        imported = {(node, sid): np.zeros(nslots) for node in nodes for sid in sites}
        peak_imported = {(node, sid): np.zeros(nslots) for node in nodes for sid in sites}
        dispatch_checks = []
        ess_terminal = []
        for node in nodes:
            stored = {sid: energy.get((node, sid, 0), {}).get('soc', 0) for sid in sites}
            initial = dict(stored)
            states = {sid: asset_state(case, vals, node, sid) for sid in sites}
            for h in range(nslots):
                boundaries = {0.0, dt}
                for sid in sites:
                    for left, right, _ in segments[(node, sid, h)]: boundaries.update((left, right))
                intervals = sorted(boundaries)
                for left, right in zip(intervals, intervals[1:]):
                    width = right - left
                    if width < 1e-10: continue
                    mid = (left + right) / 2
                    snapshot = {}
                    for sid, site in sites.items():
                        actual_ev = sum(p for l, rr, p in segments[(node, sid, h)] if l <= mid < rr)
                        schedule = energy.get((node, sid, h), {})
                        cap = states[sid]['ess'] * site['ess_unit_kwh']
                        charge = min(schedule.get('c', 0), max(0, cap - stored[sid]) / (site['ess_eta_c'] * width))
                        discharge = min(schedule.get('d', 0), stored[sid] * site['ess_eta_d'] / width, actual_ev + charge)
                        pv = min(schedule.get('pv', 0), max(0, actual_ev + charge - discharge))
                        grid = actual_ev + charge - discharge - pv
                        stored[sid] += charge * site['ess_eta_c'] * width - discharge * width / site['ess_eta_d']
                        imported[(node, sid)][h] += grid * width / dt
                        peak_imported[(node, sid)][h] = max(peak_imported[(node, sid)][h], grid)
                        snapshot[sid] = grid
                        if grid > states[sid]['grid_capacity'] + 1e-6 or actual_ev > site['cabinet_kw'] + 1e-6 or stored[sid] < -1e-6 or stored[sid] > cap + 1e-6 or grid < -1e-6:
                            dispatch_checks.append({'node': node, 'site': sid, 'h': h, 'within_slot': [left, right], 'grid': grid, 'soc': stored[sid]})
                    for fid, f in feeders.items():
                        total = f.get('background', [0] * nslots)[h] + sum(snapshot[sid] for sid, s in sites.items() if s['feeder'] == fid)
                        if total > feeder_capacity(node, fid) + 1e-6:
                            dispatch_checks.append({'node': node, 'feeder': fid, 'h': h, 'within_slot': [left, right], 'load': total})
            for sid, state in states.items():
                if state['ess']:
                    ess_terminal.append({'node': node, 'site': sid, 'initial_kwh': initial[sid], 'terminal_kwh': stored[sid], 'periodic_deviation_kwh': stored[sid] - initial[sid]})
        # Simultaneous per-site slot maxima are a conservative radial-network
        # envelope; they cannot hide a within-slot power peak.
        network = radial_power_flow(case, peak_imported)
        network['load_check'] = 'conservative simultaneous station within-slot peak envelope'
        cashflow = []
        for nid, node in nodes.items():
            owned_grid = sum(float(imported[(nid, sid)].sum()) * dt for sid, s in sites.items() if s['owner'] != 'F')
            annual_output = delivered_owned_by_node[nid] * case.get('days_weight', 52)
            annual_purchase = owned_grid * case.get('days_weight', 52)
            revenue = annual_output * float(case.get('synthetic_service_price', 1.5))
            electricity = annual_purchase * float(case.get('synthetic_purchase_price', 0.6))
            variable_om = annual_output * float(case.get('synthetic_variable_om', .1))
            construction = 0.0
            for sid, site in sites.items():
                construction += site['site_cost'] * vals.get(('y', sid, nid), 0)
                construction += sum(site['gun_cost'][kid] * vals.get(('n', sid, kid, nid), 0) for kid in chargers)
                construction += site['ess_cost'] * vals.get(('ne', sid, nid), 0) + site['pv_cost'] * vals.get(('np', sid, nid), 0)
            construction += sum(p['cost'] * vals.get(('z', p['id'], nid), 0) for p in projects)
            cashflow.append({'node': nid, 'year': node['year'], 'synthetic_tariffs': True,
                             'owned_public_output_kwh_year': annual_output,
                             'owned_grid_kwh_year': annual_purchase, 'revenue': revenue,
                             'electricity': electricity, 'variable_om': variable_om,
                             'capex': construction, 'cashflow': revenue - electricity - variable_om - construction,
                             'bus_revenue_excluded': True})
        runs.append({'replication': replication, 'seed': seed + replication,
                     'original_expected_requests': original_count, 'original_requested_kwh': original_kwh,
                     'sampled_arrivals': served + rejected, 'served': served, 'rejected': rejected,
                     'delivered_kwh': kwh, 'service_rate_sample': served / max(1, served + rejected),
                     'service_rate_original_expected': served / max(1, original_count),
                     'waiting_p50_h': float(np.quantile(waits, .5)) if waits else 0,
                     'waiting_p95_h': float(np.quantile(waits, .95)) if waits else 0,
                     'bus_reservation_conflicts': reservation_conflicts,
                     'fleet_reservation_conflicts': fleet_conflicts,
                     'group_results': [{'node': n, 'region': a, 'g': g, **v} for (n, a, g), v in group.items()],
                     'power_dispatch_violations': dispatch_checks, 'ess_terminal': ess_terminal,
                     'cashflow': cashflow, 'network': network})
        aggregate_load = peak_imported
    rates = [r['service_rate_sample'] for r in runs]
    return {'status': 'completed', 'repetitions': repetitions,
            'synthetic_operations': True, 'selection_rule': 'least travel plus anticipated FIFO wait',
            'mean_service_rate': float(np.mean(rates)), 'std_service_rate': float(np.std(rates, ddof=1)) if len(rates) > 1 else 0,
            'min_service_rate': min(rates), 'max_service_rate': max(rates), 'runs': runs,
            'last_network_check': {**radial_power_flow(case, aggregate_load),
                                   'load_check': 'conservative simultaneous station within-slot peak envelope'},
            'grid': {'synthetic_radial_checks_passed': all(r['network']['passed'] for r in runs),
                     'station_feeder_dispatch_passed': all(not r['power_dispatch_violations'] for r in runs),
                     'bus_reservations_passed': all(not r['bus_reservation_conflicts'] for r in runs),
                     'fleet_reservations_passed': all(not r['fleet_reservation_conflicts'] for r in runs)},
            'cashflow': runs[-1]['cashflow'],
            'ess_dispatch_policy': 'reduce discharge or charge to respect actual load and SOC; terminal deviation is reported, not falsely declared periodic'}
