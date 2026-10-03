"""Independent checks from original requests and chosen construction/actions.

This module does not import the optimiser's matrix or constraint rows.  Every
physical/financial check is recomputed from raw data.  Successful audits prove
consistency with this synthetic model, not correctness of city forecasts.
"""
from __future__ import annotations

from collections import defaultdict
import math
import numpy as np


def records(value):
    return list(value.values()) if isinstance(value, dict) else list(value)


def values_map(result):
    solution = result.get('solution', result)
    items = solution.get('values', [])
    if isinstance(items, dict):
        return {tuple(k) if not isinstance(k, str) else (k,): float(v) for k, v in items.items()}
    return {tuple(item['key']): float(item['value']) for item in items}


def _at(mapping, key, default=0):
    return mapping.get(key, mapping.get(str(key), default))


def _nodes(case):
    return {n['id']: n for n in records(case['nodes'])}


def ancestry(case, node):
    nodes = _nodes(case)
    entry = nodes[node]
    if 'ancestors' in entry:
        return entry['ancestors']
    if 'ancestors' in case:
        return _at(case['ancestors'], node, [node])
    chain = [node]
    while nodes[chain[-1]].get('parent') is not None:
        chain.append(nodes[chain[-1]]['parent'])
    return list(reversed(chain))


def asset_state(case, values, node, site):
    nodes = _nodes(case)
    sites = {s['id']: s for s in records(case['sites'])}
    s = sites[site]
    year = nodes[node]['year']
    chain = ancestry(case, node)
    done = lambda kind, ident, lead: sum(values.get((kind, ident, n), 0) for n in chain if nodes[n]['year'] <= year - lead)
    active = s['owner'] != 'N' or done('y', site, s.get('site_lead', 1)) > 0.5
    guns = {}
    ordered = {}
    for k in records(case['charger_types']):
        kid = k['id']
        initial = _at(s.get('m0', {}), kid, 0)
        ordered[kid] = initial + sum(values.get(('n', site, kid, n), 0) for n in chain)
        delivered = initial + sum(values.get(('n', site, kid, n), 0) for n in chain if nodes[n]['year'] <= year - s.get('equip_lead', 1))
        guns[kid] = delivered if active else 0.0
    gain = 0.0
    completed_projects = []
    for c in records(case['grid_projects']):
        if c['site'] == site and done('z', c['id'], c.get('lead', 1)) > .5:
            gain += c['gain_site']
            completed_projects.append(c['id'])
    gcap = s.get('g0', 0) + gain
    ess = done('ne', site, s.get('ess_lead', s.get('module_lead', 1))) if active else 0.0
    pv = done('np', site, s.get('pv_lead', s.get('module_lead', 1))) if active else 0.0
    return {'active': bool(active), 'guns': guns, 'ordered': ordered,
            'grid_ready': bool(active and gcap > 1e-8), 'grid_capacity': gcap,
            'ess': ess, 'pv': pv, 'completed_projects': completed_projects}


def audit(case, result, theta=0.9):
    """Return all material violations, maximum residuals and service summaries."""
    if not result.get('solution'):
        return {'passed': False, 'status': 'not_checked', 'reason': 'no feasible solution', 'solver_status': result.get('status')}
    vals = values_map(result)
    sites = {s['id']: s for s in records(case['sites'])}
    nodes = _nodes(case)
    chargers = {k['id']: k for k in records(case['charger_types'])}
    feeders = {f['id']: f for f in records(case['feeders'])}
    arcs = {a['id']: a for a in case['arcs']}
    reqs = {r['id']: r for r in case['requests']}
    menus = {m['id']: m for m in case['menus']}
    projects = {p['id']: p for p in records(case['grid_projects'])}
    dt = float(case.get('dt', .5))
    H = int(case.get('nslots', case.get('slots', 336)))
    violations = []
    residuals = defaultdict(float)
    checks = defaultdict(int)

    def check(name, residual, scale=1.0, context=None):
        residual = float(residual)
        checks[name] += 1
        residuals[name] = max(residuals[name], residual)
        if not math.isfinite(residual) or residual > max(1e-6, 1e-7 * abs(scale)):
            violations.append({'check': name, 'residual': residual, 'context': context})

    for key, value in vals.items():
        if key and key[0] in ('y', 'n', 'z', 'ne', 'np', 'xi', 'res', 'emode'):
            check('integrality', abs(value - round(value)), context=list(key))
        check('nonnegative_variables', -value, context=list(key))
        if key and key[0] in ('y', 'n', 'z', 'ne', 'np'):
            check('construction_history_node_exists', 0 if key[-1] in nodes else 1, context=list(key))
    raw_keys = [tuple(item['key']) for item in result['solution'].get('values', [])]
    check('one_construction_decision_per_history_node', len(raw_keys) - len(set(raw_keys)))
    for nid, node in nodes.items():
        chain = ancestry(case, nid)
        check('scenario_history_ends_at_node', 0 if chain[-1] == nid else 1, context=nid)
        for previous, current in zip(chain, chain[1:]):
            check('scenario_history_increases_year', 0 if nodes[previous]['year'] < nodes[current]['year'] else 1, context=nid)
    assignments = result['solution'].get('assignments', [])
    bus_actions = result['solution'].get('selected_bus', [])
    served = defaultdict(float)
    occ = defaultdict(lambda: np.zeros(H))
    bus_occ = defaultdict(lambda: np.zeros(H))
    ev = {(node, sid): np.zeros(H) for node in nodes for sid in sites}
    physical_sessions = defaultdict(list)
    cross = defaultdict(float)
    for action in assignments:
        aid, amount = action['arc'], action['count']
        if aid not in arcs:
            check('arc_exists', 1, context=aid)
            continue
        a = arcs[aid]
        r = reqs[a['request']]
        sid, kid, nid = a['site'], a['k'], r['node']
        s, k = sites[sid], chargers[kid]
        state = asset_state(case, vals, nid, sid)
        check('opened_before_service', amount if not state['active'] else 0, context=aid)
        check('grid_ready_before_service', amount if not state['grid_ready'] else 0, context=aid)
        check('public_site_access', amount if not s.get('public_access', True) else 0, context=aid)
        check('site_eligible_before_service', amount if not s.get('eligible', True) else 0, context=aid)
        check('lease_before_service', amount if nodes[nid]['year'] > s.get('lease_end', 999) else 0, context=aid)
        travel_slots = a.get('distance_minutes', 0) / (dt * 60)
        # The generator explicitly declares whether arr is source departure or
        # site-arrival time.  Do not silently change that input definition.
        earliest = r['arr'] + travel_slots
        check('arrival_time', (earliest - a['start']) * amount, context=aid)
        check('directed_travel_limit', (a.get('distance_minutes', 0) - r.get('max_minutes', math.inf)) * amount, max(1, r.get('max_minutes', 1)), aid)
        check('departure_time', (a['end'] - r['dep']) * amount, context=aid)
        if r.get('integer', r['g'] == 'fleet'):
            check('fleet_integrality', abs(amount - round(amount)), context=aid)
        served[r['id']] += amount
        # Occupancy is recomputed from release, not taken from a matrix row.
        release = max(a['end'], r['dep']) if r['g'] == 'private' else a.get('release', a['end'])
        for h in range(int(a['start']), int(math.ceil(release))):
            occ[(nid, sid, kid)][h % H] += amount
        output = 0.0
        for h, p in a.get('power_profile', a.get('output_profile', [])):
            ev[(nid, sid)][h % H] += p * amount / k['eta']
            output += p * dt
            physical_sessions[(nid, sid, h % H)].append((p * dt / k['power'], k['power'] * amount / k['eta']))
        check('session_energy', abs(output - r['e']) * amount, r['e'] * amount, aid)
        origin_region = _at(case['regions'], r['zone'], r.get('region'))
        destination_region = _at(case['regions'], s['zone'], s.get('region'))
        cross[(nid, origin_region, destination_region)] += amount

    groups = defaultdict(lambda: [0.0, 0.0, 0.0, 0.0])
    for rid, r in reqs.items():
        u = vals.get(('u', rid), r['count'] - served[rid])
        check('demand_conservation', abs(served[rid] + u - r['count']), r['count'], rid)
        check('request_not_overserved', served[rid] - r['count'], r['count'], rid)
        if r.get('integer', r['g'] == 'fleet'):
            check('fleet_unserved_integrality', abs(u - round(u)), context=rid)
        region = _at(case['regions'], r['zone'], r.get('region'))
        g = groups[(r['node'], region, r['g'], 'annual')]
        g[0] += r['count']; g[1] += served[rid]
        g[2] += r['count'] * r['e']; g[3] += served[rid] * r['e']
        if r.get('peak', r.get('day') == 4):
            g = groups[(r['node'], region, r['g'], 'peak')]
            g[0] += r['count']; g[1] += served[rid]
            g[2] += r['count'] * r['e']; g[3] += served[rid] * r['e']
    for key, g in groups.items():
        check('count_service_target', theta * g[0] - g[1], g[0], key)
        check('energy_service_target', theta * g[2] - g[3], g[2], key)
    by_bus = defaultdict(list)
    chosen_by_q = defaultdict(list)
    for action in bus_actions:
        mid = action['menu']
        if mid not in menus:
            check('menu_exists', 1, context=mid)
            continue
        m = menus[mid]
        chosen_by_q[(m['node'], m['q'])].append(m)
        if m.get('site') is None:
            continue
        nid, sid, kid = m['node'], m['site'], m['k']
        state = asset_state(case, vals, nid, sid)
        check('bus_site_access', 0 if sites[sid].get('bus_access', False) else 1, context=mid)
        check('bus_grid_ready', 0 if state['grid_ready'] else 1, context=mid)
        check('bus_lease_before_service', 1 if nodes[nid]['year'] > sites[sid].get('lease_end', 999) else 0, context=mid)
        check('bus_site_eligible', 0 if sites[sid].get('eligible', True) else 1, context=mid)
        for h in range(m['start'], m['end']):
            bus_occ[(nid, sid, kid)][h % H] += 1
        output = 0.0
        for h, p in m.get('power_profile', m.get('output_profile', [])):
            ev[(nid, sid)][h % H] += p / chargers[kid]['eta']
            output += p * dt
            physical_sessions[(nid, sid, h % H)].append((p * dt / chargers[kid]['power'], chargers[kid]['power'] / chargers[kid]['eta']))
        check('bus_menu_energy', abs(output - m['e']), max(1, m['e']), mid)
    for trip in case['bus_trips']:
        by_bus[trip['node']].append(trip)
    bus_summary = []
    for nid, trips in by_bus.items():
        trips = sorted(trips, key=lambda t: t['q'])
        first = vals.get(('socb', nid, trips[0]['q']), trips[0].get('initial', trips[0].get('battery', 100)))
        battery = first
        charge_total = 0.0
        for t in trips:
            q = t['q']
            options = chosen_by_q[(nid, q)]
            check('one_bus_menu_per_interval', abs(len(options) - 1), context=(nid, q))
            if len(options) != 1:
                continue
            m = options[0]
            check('bus_soc_consistency', abs(vals.get(('socb', nid, q), battery) - battery), max(1, battery), (nid, q))
            battery -= t['route_kwh']
            stages = [battery]
            if m.get('site') is None:
                battery -= t.get('dir_kwh', 0)
                stages.append(battery)
            else:
                battery -= m.get('out_kwh', 0); stages.append(battery)
                vehicle_eta = float(t.get('vehicle_eta', t.get('eta', case.get('bus_vehicle_eta', 1.0))))
                battery += m['e'] * vehicle_eta; stages.append(battery)
                battery -= m.get('back_kwh', 0); stages.append(battery)
                charge_total += m['e']
                back_slots = m.get('back_slots', math.ceil(m.get('back_minutes', dt * 60) / (dt * 60)))
                out_slots = m.get('out_slots', math.ceil(m.get('out_minutes', dt * 60) / (dt * 60)))
                check('bus_window_finish', m['end'] + back_slots - t['next_start'], context=(nid, q))
                check('bus_window_start', t['end'] + out_slots - m['start'], context=(nid, q))
            lo, hi = t.get('soc_min', 0), t.get('soc_max', t.get('battery', 100))
            check('bus_soc_min', lo - min(stages), hi, (nid, q))
            check('bus_soc_max', max(stages) - hi, hi, (nid, q))
        check('bus_week_cycle', abs(battery - first), max(1, first), nid)
        bus_summary.append({'node': nid, 'selected_charging_kwh': charge_total, 'initial_soc': first, 'terminal_soc': battery})

    grid_loads = {}
    investment_pv = 0.0
    investment_by_node = {}
    for nid in nodes:
        year = nodes[nid]['year']
        chain = ancestry(case, nid)
        budget_spend = 0.0
        for sid, s in sites.items():
            state = asset_state(case, vals, nid, sid)
            for kid in chargers:
                check('installed_guns_integrality', abs(state['guns'][kid] - round(state['guns'][kid])), context=(nid, sid, kid))
                check('ordered_guns_integrality', abs(state['ordered'][kid] - round(state['ordered'][kid])), context=(nid, sid, kid))
            budget_spend += s.get('site_cost', s.get('fixed_cost', s.get('fixed', 0))) * vals.get(('y', sid, nid), 0)
            budget_spend += s.get('ess_cost', 0) * vals.get(('ne', sid, nid), 0)
            budget_spend += s.get('pv_cost', 0) * vals.get(('np', sid, nid), 0)
            for kid, k in chargers.items():
                budget_spend += s.get('gun_cost', {}).get(kid, k['cost']) * vals.get(('n', sid, kid, nid), 0)
                check('third_party_not_expanded', vals.get(('n', sid, kid, nid), 0) if s['owner'] == 'F' else 0, context=(nid, sid, kid))
            total_guns = sum(state['ordered'].values())
            total_space = sum(state['ordered'][k] * chargers[k].get('space', 1) for k in chargers)
            check('ordered_gun_limit', total_guns - s['max_guns'], s['max_guns'], (nid, sid))
            check('ordered_space_limit', total_space - s['space'], s['space'], (nid, sid))
            check('site_started_at_most_once', sum(vals.get(('y', sid, n), 0) for n in chain) - 1, context=(nid, sid))
            for kind, maximum in [('ne', s.get('ess_max', 0)), ('np', s.get('pv_max', 0))]:
                check('energy_module_limit', sum(vals.get((kind, sid, n), 0) for n in chain) - maximum, max(1, maximum), (nid, sid, kind))
                check('third_party_energy_not_expanded', vals.get((kind, sid, nid), 0) if s['owner'] == 'F' else 0, context=(nid, sid, kind))
                check('module_commissions_within_horizon', vals.get((kind, sid, nid), 0) if year + s.get('module_lead', 1) > max(n['year'] for n in nodes.values()) else 0, context=(nid, sid, kind))
            if s['owner'] == 'N':
                started = sum(vals.get(('y', sid, n), 0) for n in chain)
                check('guns_require_started_site', total_guns if started < .5 else 0, context=(nid, sid))
            cap = state['ess'] * s.get('ess_unit_kwh', 0)
            pcap = state['ess'] * s.get('ess_unit_kw', 0)
            eta_c = s.get('ess_eta_c', .95); eta_d = s.get('ess_eta_d', .95)
            grid_loads[(nid, sid)] = np.zeros(H)
            for kid in chargers:
                faults = _at(s.get('faults', {}), nid, {}).get(kid, {})
                firm = _at(s.get('firm', {}), nid, {}).get(kid, {})
                for h in range(H):
                    usable = max(0, state['guns'][kid] - _at(faults, h, 0))
                    if s['owner'] == 'F':
                        usable = min(usable, _at(firm, h, state['guns'][kid]))
                    public, bus = occ[(nid, sid, kid)][h], bus_occ[(nid, sid, kid)][h]
                    reserve = vals.get(('res', sid, kid, nid, h), bus)
                    check('guaranteed_guns', public + bus - usable, usable, (nid, sid, kid, h))
                    if s.get('bus_access') and s.get('public_access'):
                        check('bus_reservation', bus - reserve, usable, (nid, sid, kid, h))
                        check('public_respects_reservation', public - (usable - reserve), usable, (nid, sid, kid, h))
            for h in range(H):
                charge = vals.get(('c', sid, nid, h), 0)
                discharge = vals.get(('d', sid, nid, h), 0)
                local = vals.get(('pv', sid, nid, h), 0)
                # Independently reject off-grid energy activity at uncommissioned sites.
                check('energy_site_open', charge + discharge + local if not state['active'] else 0,
                      max(1, charge + discharge + local), (nid, sid, h))
                check('energy_grid_ready', charge + discharge + local if not state['grid_ready'] else 0,
                      max(1, charge + discharge + local), (nid, sid, h))
                default_grid = 0 if s.get('ess_max', 0) or s.get('pv_max', 0) else ev[(nid, sid)][h]
                grid = vals.get(('grid', sid, nid, h), default_grid)
                soc = vals.get(('soc', sid, nid, h), 0)
                nxt = vals.get(('soc', sid, nid, (h + 1) % H), 0)
                check('ess_transition', abs(nxt - (soc + eta_c * charge * dt - discharge * dt / eta_d)), max(1, cap), (nid, sid, h))
                check('ess_capacity', max(-soc, soc - cap), max(1, cap), (nid, sid, h))
                check('ess_charge_power', charge - pcap, max(1, pcap), (nid, sid, h))
                check('ess_discharge_power', discharge - pcap, max(1, pcap), (nid, sid, h))
                check('ess_no_simultaneous', min(charge, discharge), max(1, pcap), (nid, sid, h))
                pvmax = state['pv'] * s.get('pv_unit_kw', 0) * s.get('pv_profile', [0] * H)[h]
                check('pv_available_power', local - pvmax, max(1, pvmax), (nid, sid, h))
                check('station_balance', abs(grid - ev[(nid, sid)][h] - charge + discharge + local), max(1, ev[(nid, sid)][h]), (nid, sid, h))
                check('station_grid_capacity', grid - state['grid_capacity'], max(1, state['grid_capacity']), (nid, sid, h))
                check('nonexport', -grid, max(1, grid), (nid, sid, h))
                check('cabinet_power', ev[(nid, sid)][h] - s.get('cabinet_kw', math.inf), max(1, s.get('cabinet_kw', 1)), (nid, sid, h))
                grid_loads[(nid, sid)][h] = grid
        for pid, p in projects.items():
            budget_spend += p['cost'] * vals.get(('z', pid, nid), 0)
            check('grid_project_once', sum(vals.get(('z', pid, n), 0) for n in chain) - 1, context=(nid, pid))
            if p.get('site') is not None and sites[p['site']]['owner'] == 'N':
                check('grid_requires_started_site', vals.get(('z', pid, nid), 0) - sum(vals.get(('y', p['site'], n), 0) for n in chain), context=(nid, pid))
        exclusive = defaultdict(float)
        for pid, p in projects.items():
            if p.get('exclusive_group') is not None:
                exclusive[p['exclusive_group']] += sum(vals.get(('z', pid, n), 0) for n in chain)
        for group, chosen in exclusive.items():
            check('exclusive_grid_projects', chosen - 1, context=(nid, group))
        budget = nodes[nid].get('budget', _at(case.get('budget', case.get('budgets', {})), nid, math.inf))
        check('annual_budget', budget_spend - budget, max(1, budget), nid)
        investment_by_node[nid] = budget_spend
        investment_pv += nodes[nid].get('prob', 1) * budget_spend / (1 + case.get('rho', 0)) ** year
        for fid, f in feeders.items():
            upgrade = sum(p['gain_feeder'] * vals.get(('z', pid, an), 0) for pid, p in projects.items() if p['feeder'] == fid for an in chain if nodes[an]['year'] <= year - p.get('lead', 1))
            cap = f.get('capacity', f.get('g0', 0)) + upgrade
            for h in range(H):
                background = f.get('background', f.get('other', f.get('background_kw', 0)))
                if isinstance(background, dict):
                    background = _at(background, nid, 0)
                if isinstance(background, (list, tuple, np.ndarray)):
                    background = background[h]
                load = float(background) + sum(grid_loads[(nid, sid)][h] for sid, s in sites.items() if s['feeder'] == fid)
                check('shared_feeder_capacity', load - cap, max(1, cap), (nid, fid, h))
        # Physical charging power is constant at its actual peak until the
        # energy is delivered.  Reconstruct event-aligned subintervals without
        # reading either the optimiser's matrix or its atom list.
        for h in range(H):
            breaks = {0.0, dt}
            for sid in sites:
                breaks.update(duration for duration, _ in physical_sessions[(nid, sid, h)] if 0 < duration < dt)
            times = sorted(breaks)
            for begin, end in zip(times, times[1:]):
                mid = (begin + end) / 2
                atomic_grid = {}
                for sid, s in sites.items():
                    power = sum(p for duration, p in physical_sessions[(nid, sid, h)] if mid < duration)
                    charge = vals.get(('c', sid, nid, h), 0)
                    discharge = vals.get(('d', sid, nid, h), 0)
                    local = vals.get(('pv', sid, nid, h), 0)
                    net = power + charge - discharge - local
                    state = asset_state(case, vals, nid, sid)
                    check('atomic_cabinet_peak', power - s['cabinet_kw'], max(1, s['cabinet_kw']), (nid, sid, h, begin, end))
                    check('atomic_station_grid_peak', net - state['grid_capacity'], max(1, state['grid_capacity']), (nid, sid, h, begin, end))
                    check('atomic_nonexport', -net, max(1, abs(net)), (nid, sid, h, begin, end))
                    atomic_grid[sid] = net
                for fid, f in feeders.items():
                    background = f.get('background', f.get('other', f.get('background_kw', 0)))
                    if isinstance(background, dict): background = _at(background, nid, 0)
                    if isinstance(background, (list, tuple, np.ndarray)): background = background[h]
                    upgrade = sum(p['gain_feeder'] * vals.get(('z', pid, an), 0) for pid, p in projects.items() if p['feeder'] == fid for an in chain if nodes[an]['year'] <= year - p['lead'])
                    cap = f.get('capacity', f.get('g0', 0)) + upgrade
                    load = float(background) + sum(atomic_grid[sid] for sid, s in sites.items() if s['feeder'] == fid)
                    check('atomic_shared_feeder_peak', load - cap, max(1, cap), (nid, fid, h, begin, end))
    expected_served = sum(nodes[r['node']].get('prob', 1) * served[rid] * case.get('days_weight', 52) for rid, r in reqs.items())
    if result.get('objective') is not None:
        if result.get('objective_kind') in ('maximum_service', 'negative_expected_sessions'):
            check('service_objective_recomputation', abs(-expected_served - result['objective']), max(1, expected_served))
        elif result.get('objective_kind') == 'controlled_energy':
            operating = sum(value * dt * (1 if key[0]=='grid' else .001)
                            for key,value in vals.items() if key[0] in ('grid','c','d'))
            check('energy_objective_recomputation', abs(operating-result['objective']), max(1,operating))
        else:
            check('investment_objective_recomputation', abs(investment_pv - result['objective']), max(1, investment_pv))
    return {'passed': not violations, 'status': 'completed', 'independent_recomputation': True,
            'checks': [{'family': name, 'count': count, 'max_residual': residuals[name]} for name, count in checks.items()],
            'failures': violations,
            'total_checks': sum(checks.values()), 'checks_by_family': dict(checks),
            'max_residual_by_family': dict(residuals), 'violations': violations,
            'service': [{'node': n, 'region': a, 'g': g, 'period': p, 'requests': v[0], 'served': v[1], 'requested_kwh': v[2], 'delivered_kwh': v[3], 'count_rate': v[1] / v[0] if v[0] else None, 'energy_rate': v[3] / v[2] if v[2] else None} for (n, a, g, p), v in groups.items()],
            'cross_region': [{'node': n, 'origin_region': a, 'station_region': b, 'requests': v} for (n, a, b), v in cross.items()],
            'bus': bus_summary, 'recomputed_investment_pv': investment_pv,
            'recomputed_expected_served_sessions': expected_served,
            'investment_by_node': investment_by_node,
            'nonanticipativity_representation': 'one construction variable per shared history node; inherited along parent chain'}
