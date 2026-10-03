"""Synthetic multi-year regional charging planning kernel.

Units: gun-output kWh, input kW, half-hour absolute slots modulo a 7-day
week.  Investments use scenario-history nodes, not independently optimized
leaves.  This is a reproducible functional test, not a fitted city model.
"""
from __future__ import annotations

import copy
import math
import time
from collections import defaultdict
from typing import Any

import numpy as np
from scipy.optimize import Bounds, LinearConstraint, milp
from scipy.sparse import coo_matrix


HOURS = 168
SLOTS = 336
DT = 0.5


def ancestors(case: dict, node: str) -> list[str]:
    lookup = {n['id']: n for n in case['nodes']}
    result = []
    while node is not None:
        result.append(node)
        node = lookup[node]['parent']
    return result[::-1]


def _profile(start: int, output_kwh: float, power: float) -> tuple[list, int]:
    """Partial last interval conserves output energy exactly."""
    remaining = output_kwh
    profile = []
    h = start
    while remaining > 1e-9:
        amount = min(remaining, power * DT)
        profile.append([h % SLOTS, amount / DT])
        remaining -= amount
        h += 1
    return profile, h


def generate_case(seed: int = 20261001) -> dict:
    rng = np.random.default_rng(seed)
    nodes = [
        {'id': 'root', 'year': 0, 'parent': None, 'prob': 1.0, 'growth': 1.0},
        {'id': 'low', 'year': 1, 'parent': 'root', 'prob': .5, 'growth': 1.25},
        {'id': 'high', 'year': 1, 'parent': 'root', 'prob': .5, 'growth': 1.45},
        {'id': 'LL', 'year': 2, 'parent': 'low', 'prob': .25, 'growth': 1.5},
        {'id': 'LH', 'year': 2, 'parent': 'low', 'prob': .25, 'growth': 1.7},
        {'id': 'HL', 'year': 2, 'parent': 'high', 'prob': .25, 'growth': 1.7},
        {'id': 'HH', 'year': 2, 'parent': 'high', 'prob': .25, 'growth': 1.9},
    ]
    adjacency = [[i, i + 1] for i in range(5)]
    roads = []
    for a, b in adjacency:
        roads += [{'u': a, 'v': b, 'minutes': float(rng.uniform(5, 7))},
                  {'u': b, 'v': a, 'minutes': float(rng.uniform(6, 8))}]
    zones = []
    for i in range(6):
        zpair = i // 2
        shape = [1 + .1 * zpair, 2 - .2 * zpair, .8 + .3 * zpair]
        zones.append({'id': i, 'features': [float(v + rng.uniform(-.03, .03)) for v in shape],
                      'demand_total': 150 + 6 * zpair + float(rng.uniform(-2, 2))})
    charger_types = [
        {'id': 'fast', 'power': 30.0, 'eta': .95, 'space': 1.0, 'cost': 100.0},
        {'id': 'slow', 'power': 7.0, 'eta': .90, 'space': 1.0, 'cost': 40.0},
    ]
    pv_profile = [max(0., math.sin(math.pi * (((h * DT) % 24) - 6) / 12))
                  if 6 <= (h * DT) % 24 <= 18 else 0. for h in range(SLOTS)]
    sites = []
    # Odd zones hold new sites.  All six physical sites remain distinct.
    for sid, zone, owner, m0, g0, f in [
        ('s0', 0, 'E', 2, 70., 'f0'), ('s1', 2, 'E', 2, 70., 'f1'),
        ('s2', 4, 'F', 1, 35., 'f2'), ('s3', 1, 'N', 0, 0., 'f0'),
        ('s4', 3, 'N', 0, 0., 'f1'), ('s5', 5, 'N', 0, 0., 'f2')]:
        site = {'id': sid, 'zone': zone, 'owner': owner, 'feeder': f,
                'm0': {'fast': m0, 'slow': 0}, 'max_guns': 4 if owner == 'E' else 2,
                'space': 4 if owner == 'E' else 2, 'g0': g0,
                'site_lead': 1, 'equip_lead': 1, 'module_lead': 1,
                'site_cost': float(140 + rng.integers(0, 20)),
                'gun_cost': {'fast': float(95 + rng.integers(0, 10)),
                             'slow': float(38 + rng.integers(0, 5))},
                'lease_end': 2, 'eligible': True, 'public_access': True,
                'bus_access': sid in ['s0', 's1', 's3', 's4'],
                'cabinet_kw': 95. if owner == 'E' else 65.,
                'faults': {}, 'firm': {},
                'ess_unit_kwh': 40., 'ess_unit_kw': 20., 'ess_eta_c': .95,
                'ess_eta_d': .95, 'ess_max': int(sid == 's5'), 'ess_cost': 65.,
                'pv_unit_kw': 20., 'pv_max': int(sid == 's5'), 'pv_cost': 45.,
                'pv_profile': pv_profile}
        for node in nodes:
            site['faults'][node['id']] = {'fast': {}, 'slow': {}}
            # A real guaranteed-capacity reduction, not alpha*m.
            if sid == 's0':
                site['faults'][node['id']]['fast'][str(19)] = 1
            site['firm'][node['id']] = {'fast': {}, 'slow': {}}
            if owner == 'F':
                for h in range(SLOTS):
                    site['firm'][node['id']]['fast'][str(h)] = 1
                    site['firm'][node['id']]['slow'][str(h)] = 0
        sites.append(site)
    grid_projects = []
    for sid, feeder in [('s3', 'f0'), ('s4', 'f1'), ('s5', 'f2')]:
        for label, gain, cost in [('basic', 65., 70.), ('large', 95., 125.)]:
            grid_projects.append({'id': sid + '_' + label, 'site': sid,
                                  'feeder': feeder, 'gain_site': gain,
                                  'gain_feeder': 0., 'cost': cost, 'lead': 1,
                                  'exclusive_group': sid + '_connection'})
    # A shared feeder upgrade is a separate decision, not counted once per site.
    for f in ['f0', 'f1', 'f2']:
        grid_projects.append({'id': f + '_upgrade', 'site': None, 'feeder': f,
                              'gain_site': 0., 'gain_feeder': 30., 'cost': 90.,
                              'lead': 1, 'exclusive_group': None})
    feeders = [{'id': f, 'capacity': 150., 'background': [8.] * SLOTS,
                'voltage_kv': .4, 'resistance_ohm': .003, 'reactance_ohm': .001,
                'thermal_kw': 150.} for f in ['f0', 'f1', 'f2']]
    requests = []
    # Draw a consistent per-zone energy value; each year's profile is a growth
    # scenario applied to the same base activity, not fresh arbitrary demand.
    private_e = {z: float(rng.uniform(16, 20)) for z in range(6)}
    taxi_e = {z: float(rng.uniform(10, 14)) for z in [1, 3, 5]}
    for node in nodes:
        for day in range(7):
            for z in range(6):
                arr = day * 48 + (18 if z % 2 == 0 else 42)
                dep = day * 48 + (34 if z % 2 == 0 else 62)
                requests.append({'id': f"{node['id']}_P{z}_{day}", 'node': node['id'],
                                 'zone': z, 'g': 'private', 'day': day, 'arr': arr,
                                 'dep': dep, 'count': node['growth'], 'e': private_e[z],
                                 'peak': day == 4, 'integer': False,
                                 'max_minutes': 40., 'wait_slots': 0})
            for z in [1, 3, 5]:
                requests.append({'id': f"{node['id']}_T{z}_{day}", 'node': node['id'],
                                 'zone': z, 'g': 'taxi', 'day': day, 'arr': day * 48 + 36,
                                 'dep': day * 48 + 40, 'count': node['growth'], 'e': taxi_e[z],
                                 'peak': day == 4, 'integer': False,
                                 'max_minutes': 40., 'wait_slots': 2})
            requests.append({'id': f"{node['id']}_F_{day}", 'node': node['id'],
                             'zone': 0, 'g': 'fleet', 'day': day, 'arr': day * 48 + 11,
                             'dep': day * 48 + 13, 'count': 1., 'e': 8.,
                             'peak': day == 4, 'integer': True,
                             'max_minutes': 18., 'wait_slots': 0})
    route_energy = float(rng.uniform(7.8, 8.2))
    bus_trips = []
    night_e = (4 * route_energy + 4 * .5) / .98
    for node in nodes:
        for day in range(7):
            for p, (start, end) in enumerate([(14, 16), (22, 24), (30, 32), (38, 40)]):
                q = day * 4 + p
                nxt = day * 48 + ([22, 30, 38, 62][p])
                bus_trips.append({'node': node['id'], 'q': q, 'day': day,
                                  'start': day * 48 + start, 'end': day * 48 + end,
                                  'next_start': nxt, 'route_kwh': route_energy,
                                  'dir_kwh': .5, 'out_kwh': .25, 'back_kwh': .25,
                                  'soc_min': 10., 'soc_max': 80., 'eta': .98,
                                  'initial': 65., 'night_e': night_e})
    case = {'schema_version': 1, 'seed': seed, 'synthetic': True, 'dt': DT,
            'slots': SLOTS, 'days_weight': 52, 'days_per_year': 364,
            'rho': .03, 'nodes': nodes, 'zones': zones, 'adjacency': adjacency,
            'roads': roads, 'regions': {str(z): z // 2 for z in range(6)},
            'charger_types': charger_types, 'sites': sites, 'feeders': feeders,
            'grid_projects': grid_projects, 'requests': requests, 'bus_trips': bus_trips,
            'required_modules': {}, 'budget': {}, 'witness': {'construction': []}}
    # A feasible construction policy: investment today, capacity next year.
    for s in sites:
        if s['owner'] == 'N':
            case['witness']['construction'] += [
                {'key': ['y', s['id'], 'root'], 'value': 1},
                {'key': ['n', s['id'], 'fast', 'root'], 'value': 1},
                {'key': ['z', s['id'] + '_basic', 'root'], 'value': 1}]
            for future_node in ['low', 'high']:
                case['witness']['construction'].append(
                    {'key': ['n', s['id'], 'fast', future_node], 'value': 1})
        elif s['owner'] == 'E':
            for future_node in ['low', 'high']:
                case['witness']['construction'].append(
                    {'key': ['n', s['id'], 'fast', future_node], 'value': 1})
    case['witness']['construction'] += [
        {'key': ['ne', 's5', 'root'], 'value': 1},
        {'key': ['np', 's5', 'root'], 'value': 1}]
    for node in nodes:
        node_cost = sum(_investment_cost(case, tuple(v['key'])) * v['value']
                        for v in case['witness']['construction'] if v['key'][-1] == node['id'])
        case['budget'][node['id']] = 1.1 * node_cost
    prepare_case(case)
    for z in case['zones']:
        base = [r for r in requests if r['node'] == 'root' and r['zone'] == z['id']]
        # Features are generated request profiles and vehicle composition,
        # rather than unrelated synthetic clustering numbers.
        profile = [sum(r['count'] * r['e'] for r in base if int((r['arr'] * DT) % 24) // 6 == q)
                   for q in range(4)]
        groups = [sum(r['count'] for r in base if r['g'] == g)
                  for g in ['private', 'taxi', 'fleet']]
        z['features'] = profile + groups
        z['demand_total'] = sum(r['count'] * r['e'] for r in base) * 52
    return case


def _investment_cost(case: dict, key: tuple) -> float:
    sites = {s['id']: s for s in case['sites']}
    projects = {p['id']: p for p in case['grid_projects']}
    kind = key[0]
    if kind == 'y':
        return sites[key[1]]['site_cost']
    if kind == 'n':
        return sites[key[1]]['gun_cost'][key[2]]
    if kind == 'z':
        return projects[key[1]]['cost']
    if kind == 'ne':
        return sites[key[1]]['ess_cost']
    if kind == 'np':
        return sites[key[1]]['pv_cost']
    return 0.


def prepare_case(case: dict) -> dict:
    """Compute directed times and only physically admissible service choices."""
    zones = [z['id'] for z in case['zones']]
    zindex = {z: p for p, z in enumerate(zones)}
    matrix = np.full((len(zones), len(zones)), np.inf)
    np.fill_diagonal(matrix, 0.)
    for edge in case['roads']:
        matrix[zindex[edge['u']], zindex[edge['v']]] = min(
            matrix[zindex[edge['u']], zindex[edge['v']]], edge['minutes'])
    for v in range(len(zones)):
        matrix = np.minimum(matrix, matrix[:, v, None] + matrix[None, v, :])
    case['travel_minutes'] = matrix.tolist()
    chargers = {k['id']: k for k in case['charger_types']}
    arcs = []
    for r in case['requests']:
        for s in case['sites']:
            tau = matrix[zindex[r['zone']], zindex[s['zone']]]
            if not s['eligible'] or not s['public_access'] or tau > r['max_minutes']:
                continue
            # r.arr is the demand-origin departure time. Actual opening of a
            # service choice includes the directed drive to the site entrance.
            site_arrival = r['arr'] + int(math.ceil(tau / (DT * 60) - 1e-10))
            for k in case['charger_types']:
                if r['g'] in ['taxi', 'fleet'] and k['id'] != 'fast':
                    continue
                for start in range(site_arrival, site_arrival + r['wait_slots'] + 1):
                    power, end = _profile(start, r['e'], k['power'])
                    if end > r['dep']:
                        continue
                    release = r['dep'] if r['g'] == 'private' else end
                    arcs.append({'id': 'a' + str(len(arcs)), 'request': r['id'],
                                 'node': r['node'], 'site': s['id'], 'k': k['id'],
                                 'start': start, 'end': end, 'release': release,
                                 'occupancy': [h % SLOTS for h in range(start, release)],
                                 'power_profile': power, 'distance_minutes': float(tau),
                                 'site_arrival': site_arrival,
                                 'actual_charge_end': start * DT + r['e'] / k['power']})
    menus = []
    for trip in case['bus_trips']:
        menus.append({'id': 'b' + str(len(menus)), 'node': trip['node'], 'q': trip['q'],
                      'site': None, 'k': None, 'start': trip['end'], 'end': trip['end'],
                      'e': 0., 'out_kwh': 0., 'back_kwh': 0.,
                      'dir_kwh': trip['dir_kwh'], 'out_minutes': 0., 'back_minutes': 0.,
                      'actual_charge_end': trip['end'] * DT,
                      'occupancy': [], 'power_profile': []})
        for s in case['sites']:
            if not s['eligible'] or not s['bus_access']:
                continue
            out_minutes = max(2., float(matrix[zindex[0], zindex[s['zone']]]))
            back_minutes = max(2., float(matrix[zindex[s['zone']], zindex[0]]))
            out_slots = int(math.ceil(out_minutes / (DT * 60) - 1e-10))
            back_slots = int(math.ceil(back_minutes / (DT * 60) - 1e-10))
            for e in ([trip['night_e'] / 4] if trip['q'] % 4 < 3 else [trip['night_e']]):
                for wait in [1]:
                    start = trip['end'] + out_slots
                    power, end = _profile(start, e, chargers['fast']['power'])
                    # One slot on each empty-driving leg. A distinct continuous
                    # time leg is checked against the departure window.
                    if end + back_slots > trip['next_start']:
                        continue
                    menus.append({'id': 'b' + str(len(menus)), 'node': trip['node'],
                                  'q': trip['q'], 'site': s['id'], 'k': 'fast',
                                  'start': start, 'end': end, 'e': e,
                                  'out_kwh': trip['out_kwh'], 'back_kwh': trip['back_kwh'],
                                  'dir_kwh': 0., 'out_minutes': out_minutes,
                                  'back_minutes': back_minutes,
                                  'occupancy': [h % SLOTS for h in range(start, end)],
                                  'power_profile': power,
                                  'actual_charge_end': start * DT + e / chargers['fast']['power']})
    case['arcs'] = arcs
    case['menus'] = menus
    # Store only the slots requiring a split. Charge starts lie on the base
    # grid, and a last fractional interval has a true full-power prefix.
    boundaries = defaultdict(set)
    for session in arcs + [m for m in menus if m['site'] is not None]:
        for h, average_power in session['power_profile']:
            peak = chargers[session['k']]['power']
            length = average_power * DT / peak
            if 1e-10 < length < DT - 1e-10:
                boundaries[(session['node'], h)].add(float(length))
    case['power_atoms'] = []
    for (nid, h), ends in sorted(boundaries.items()):
        points = [0.] + sorted(ends) + [DT]
        case['power_atoms'] += [{'node': nid, 'h': h, 'lo': a, 'hi': b}
                                for a, b in zip(points[:-1], points[1:]) if b - a > 1e-10]
    return case


class _MILP:
    def __init__(self):
        self.keys, self.index = [], {}
        self.c, self.lo, self.up, self.integer = [], [], [], []
        self.rows, self.lower, self.upper, self.names = [], [], [], []

    def var(self, key, lo=0., up=np.inf, integer=False, cost=0.):
        key = tuple(key)
        if key in self.index:
            return self.index[key]
        idx = len(self.keys)
        self.index[key] = idx
        self.keys.append(key)
        self.c.append(cost)
        self.lo.append(lo)
        self.up.append(up)
        self.integer.append(int(integer))
        return idx

    def row(self, terms: dict, lo=-np.inf, up=np.inf, name=''):
        terms = {i: v for i, v in terms.items() if abs(v) > 1e-12}
        if not terms:
            if lo <= 0 <= up:
                return
        self.rows.append(terms)
        self.lower.append(lo)
        self.upper.append(up)
        self.names.append(name)

    def solve(self, time_limit):
        ri, ci, va = [], [], []
        for r, terms in enumerate(self.rows):
            for c, v in terms.items():
                ri.append(r); ci.append(c); va.append(v)
        A = coo_matrix((np.asarray(va, dtype=float),
                        (np.asarray(ri, dtype=np.int32), np.asarray(ci, dtype=np.int32))),
                       shape=(len(self.rows), len(self.keys))).tocsc()
        return milp(np.asarray(self.c), integrality=np.asarray(self.integer),
                    bounds=Bounds(np.asarray(self.lo), np.asarray(self.up)),
                    constraints=LinearConstraint(A, np.asarray(self.lower), np.asarray(self.upper)),
                    options={'time_limit': time_limit, 'mip_rel_gap': 1e-7})


def _add(target, source, scale=1.):
    for key, value in source.items():
        target[key] = target.get(key, 0.) + scale * value
    return target


def _region(case, zone):
    return int(case['regions'].get(str(zone), case['regions'].get(zone)))


def q_specs(case: dict) -> list[dict]:
    specs = []
    for node in case['nodes']:
        probdisc = node['prob'] / (1 + case['rho']) ** node['year']
        for region in sorted({_region(case, z['id']) for z in case['zones']}):
            sites = [s for s in case['sites'] if _region(case, s['zone']) == region and s['owner'] != 'F']
            new = [s for s in sites if s['owner'] == 'N']
            last = node['year'] >= 2
            specs.append({'key': ('new', region, node['id']), 'upper': 0 if last else len(new),
                          'cost': probdisc * min((s['site_cost'] for s in new), default=0.)})
            for k in case['charger_types']:
                specs.append({'key': ('guns', region, k['id'], node['id']),
                              'upper': 0 if last else sum(s['max_guns'] - sum(s['m0'].values()) for s in sites),
                              'cost': probdisc * min((s['gun_cost'][k['id']] for s in sites), default=0.)})
            for label, bound, cost in [('ess', 'ess_max', 'ess_cost'), ('pv', 'pv_max', 'pv_cost')]:
                eligible = [s for s in sites if s[bound]]
                specs.append({'key': (label, region, node['id']),
                              'upper': 0 if last else sum(s[bound] for s in eligible),
                              'cost': probdisc * min((s[cost] for s in eligible), default=0.)})
    return specs


def q_from_solution(case: dict, result: dict) -> dict:
    out = {tuple(s['key']): 0 for s in q_specs(case)}
    sites = {s['id']: s for s in case['sites']}
    for entry in result.get('solution', {}).get('values', []):
        key, value = tuple(entry['key']), entry['value']
        if key[0] not in ['y', 'n', 'ne', 'np']:
            continue
        region = _region(case, sites[key[1]]['zone'])
        if key[0] == 'n':
            q = ('guns', region, key[2], key[3])
        else:
            q = ({'y': 'new', 'ne': 'ess', 'np': 'pv'}[key[0]], region, key[2])
        out[q] += int(round(value))
    return out


def _build(case: dict, theta: float, fixed_q=None, fixed_build=None, objective='investment', fixed_ops=None):
    model = _MILP()
    nodes = {n['id']: n for n in case['nodes']}
    sites = {s['id']: s for s in case['sites']}
    ks = {k['id']: k for k in case['charger_types']}
    projects = {p['id']: p for p in case['grid_projects']}
    requests = {r['id']: r for r in case['requests']}
    invest = defaultdict(dict)
    for node in case['nodes']:
        nid, year = node['id'], node['year']
        weight = node['prob'] / (1 + case['rho']) ** year
        for s in case['sites']:
            sid = s['id']
            if s['owner'] == 'N':
                key = ('y', sid, nid)
                i = model.var(key, up=int(year + s['site_lead'] <= 2 and s['eligible']), integer=True,
                              cost=weight * _investment_cost(case, key))
                invest[nid][i] = _investment_cost(case, key)
            for k in ks:
                key = ('n', sid, k, nid)
                up = s['max_guns'] if s['owner'] != 'F' and year + s['equip_lead'] <= 2 else 0
                i = model.var(key, up=up, integer=True, cost=weight * _investment_cost(case, key))
                invest[nid][i] = _investment_cost(case, key)
            for label, field in [('ne', 'ess_max'), ('np', 'pv_max')]:
                key = (label, sid, nid)
                up = s[field] if year + s['module_lead'] <= 2 else 0
                i = model.var(key, up=up, integer=True, cost=weight * _investment_cost(case, key))
                invest[nid][i] = _investment_cost(case, key)
        for p in case['grid_projects']:
            key = ('z', p['id'], nid)
            i = model.var(key, up=int(year + p['lead'] <= 2), integer=True,
                          cost=weight * _investment_cost(case, key))
            invest[nid][i] = _investment_cost(case, key)
        model.row(invest[nid], up=case['budget'][nid], name='annual_budget:' + nid)

    def history(nid, lead=0):
        return [n for n in ancestors(case, nid) if nodes[n]['year'] <= nodes[nid]['year'] - lead]

    def capacity(sid, k, nid, complete=True):
        s = sites[sid]
        hist = history(nid, s['equip_lead'] if complete else 0)
        return {model.index[('n', sid, k, a)]: 1. for a in hist}, s['m0'][k]

    def opened(sid, nid):
        s = sites[sid]
        if s['owner'] != 'N':
            return {}, 1.
        return {model.index[('y', sid, a)]: 1. for a in history(nid, s['site_lead'])}, 0.

    def module(sid, label, nid):
        return {model.index[(label, sid, a)]: 1. for a in history(nid, sites[sid]['module_lead'])}

    for node in case['nodes']:
        nid = node['id']
        for s in case['sites']:
            sid = s['id']
            committed = {}
            for k in ks:
                _add(committed, capacity(sid, k, nid, complete=False)[0])
            model.row(committed, up=s['max_guns'] - sum(s['m0'].values()), name='committed_guns')
            model.row(committed, up=s['space'] - sum(s['m0'].values()), name='committed_space')
            if s['owner'] == 'N':
                starts = {model.index[('y', sid, a)]: 1. for a in history(nid)}
                model.row(starts, up=1., name='unique_open')
                for k in ks:
                    row = {model.index[('n', sid, k, nid)]: 1.}
                    _add(row, starts, -s['max_guns'])
                    model.row(row, up=0., name='purchase_after_start')
            for label, maximum in [('ne', s['ess_max']), ('np', s['pv_max'])]:
                row = {model.index[(label, sid, a)]: 1. for a in history(nid)}
                model.row(row, up=maximum, name='module_limit')
                if s['owner'] == 'N':
                    started = {model.index[('y', sid, a)]: 1. for a in history(nid)}
                    row2 = {model.index[(label, sid, nid)]: 1.}
                    _add(row2, started, -maximum)
                    model.row(row2, up=0., name='module_after_start')
        for p in case['grid_projects']:
            row = {model.index[('z', p['id'], a)]: 1. for a in history(nid)}
            model.row(row, up=1., name='unique_grid_project')
            if p['site'] and sites[p['site']]['owner'] == 'N':
                row2 = {model.index[('z', p['id'], nid)]: 1.}
                _add(row2, {model.index[('y', p['site'], a)]: 1. for a in history(nid)}, -1.)
                model.row(row2, up=0., name='connection_after_start')
        groups = {p['exclusive_group'] for p in case['grid_projects'] if p['exclusive_group']}
        for group in groups:
            row = {model.index[('z', p['id'], a)]: 1.
                   for p in case['grid_projects'] if p['exclusive_group'] == group
                   for a in history(nid)}
            model.row(row, up=1., name='exclusive_connection')

    if fixed_q is not None:
        for spec in q_specs(case):
            key = tuple(spec['key'])
            label, region, nid = key[0], key[1], key[-1]
            row = {}
            for s in case['sites']:
                if _region(case, s['zone']) != region:
                    continue
                v = ({'new': ('y', s['id'], nid), 'ess': ('ne', s['id'], nid),
                      'pv': ('np', s['id'], nid)}.get(label) if label != 'guns'
                     else ('n', s['id'], key[2], nid))
                if v in model.index:
                    row[model.index[v]] = 1.
            value = fixed_q.get(key, 0)
            model.row(row, lo=value, up=value, name='fixed_regional_Q')
    if fixed_build is not None:
        desired = {tuple(v['key']): v['value'] for v in fixed_build}
        for key, idx in model.index.items():
            if key[0] in ['y', 'n', 'z', 'ne', 'np']:
                val = desired.get(key, 0.)
                model.lo[idx] = model.up[idx] = val
    for sid, modules in case.get('required_modules', {}).items():
        for label in modules:
            row = {model.index[('ne' if label == 'ess' else 'np', sid, nid)]: 1.
                   for nid in nodes}
            model.row(row, lo=1., name='required_energy_module')

    by_request = defaultdict(list)
    occupancy, ev_power, busocc = defaultdict(dict), defaultdict(dict), defaultdict(dict)
    for arc in case['arcs']:
        r = requests[arc['request']]
        i = model.var(('x', arc['id']), up=r['count'], integer=r['integer'])
        by_request[r['id']].append(i)
        sid, k, nid = arc['site'], arc['k'], arc['node']
        for h in arc['occupancy']:
            occupancy[(sid, k, nid, h)][i] = 1.
        for h, p in arc['power_profile']:
            ev_power[(sid, nid, h)][i] = p / ks[k]['eta']
        # Commissioned site AND a commissioned grid connection, even if PV
        # happens to drive net grid draw to zero.
        op, c = opened(sid, nid)
        row = {i: 1.}; _add(row, op, -r['count'])
        model.row(row, up=r['count'] * c, name='site_ready')
        if sites[sid]['owner'] == 'N':
            gridready = {model.index[('z', p['id'], a)]: 1.
                         for p in case['grid_projects'] if p['site'] == sid
                         for a in history(nid, p['lead'])}
            row = {i: 1.}; _add(row, gridready, -r['count'])
            model.row(row, up=0., name='grid_ready')
        if nodes[nid]['year'] > sites[sid]['lease_end']:
            model.up[i] = 0.
    for r in case['requests']:
        u = model.var(('u', r['id']), up=r['count'], integer=r['integer'])
        row = {i: 1. for i in by_request[r['id']]}; row[u] = 1.
        model.row(row, lo=r['count'], up=r['count'], name='demand_conservation')
    # Preserve origin-region/type/year targets; destination region can differ.
    grouped = defaultdict(list)
    peaks = defaultdict(list)
    for r in case['requests']:
        key = (r['node'], _region(case, r['zone']), r['g'])
        grouped[key].append(r)
        if r['peak']:
            peaks[key].append(r)
    for groups, prefix in [(grouped, 'service'), (peaks, 'peak_service')]:
        for key, rows in groups.items():
            model.row({model.index[('u', r['id'])]: 1. for r in rows},
                      up=(1 - theta) * sum(r['count'] for r in rows), name=prefix)
            model.row({model.index[('u', r['id'])]: r['e'] for r in rows},
                      up=(1 - theta) * sum(r['e'] * r['count'] for r in rows), name=prefix + '_energy')

    by_trip = defaultdict(list)
    menus = {m['id']: m for m in case['menus']}
    for menu in case['menus']:
        nid = menu['node']
        i = model.var(('xi', menu['id']), up=1., integer=True)
        by_trip[(nid, menu['q'])].append(i)
        if menu['site'] is None:
            continue
        sid, k = menu['site'], menu['k']
        op, c = opened(sid, nid)
        row = {i: 1.}; _add(row, op, -1.)
        model.row(row, up=c, name='bus_site_ready')
        if sites[sid]['owner'] == 'N':
            gridready = {model.index[('z', p['id'], a)]: 1.
                         for p in case['grid_projects'] if p['site'] == sid
                         for a in history(nid, p['lead'])}
            row = {i: 1.}; _add(row, gridready, -1.)
            model.row(row, up=0., name='bus_grid_ready')
        for h in menu['occupancy']:
            busocc[(sid, k, nid, h)][i] = 1.
        for h, p in menu['power_profile']:
            ev_power[(sid, nid, h)][i] = p / ks[k]['eta']
        if nodes[nid]['year'] > sites[sid]['lease_end']:
            model.up[i] = 0.
    for trip in case['bus_trips']:
        nid, q = trip['node'], trip['q']
        soc = model.var(('socb', nid, q), lo=trip['soc_min'], up=trip['soc_max'])
        nxt = model.var(('socb', nid, (q + 1) % 28), lo=trip['soc_min'], up=trip['soc_max'])
        ids = by_trip[(nid, q)]
        model.row({i: 1. for i in ids}, lo=1., up=1., name='bus_one_menu')
        model.row({soc: 1.}, lo=trip['soc_min'] + trip['route_kwh'], name='bus_post_route')
        balance = {nxt: 1., soc: -1.}
        arrival, charged = {soc: 1.}, {soc: 1.}
        for mid in ids:
            m = menus[model.keys[mid][1]]
            balance[mid] = m['out_kwh'] + m['back_kwh'] + m['dir_kwh'] - trip['eta'] * m['e']
            arrival[mid] = -m['out_kwh'] - m['dir_kwh']
            charged[mid] = arrival[mid] + trip['eta'] * m['e']
        model.row(balance, lo=-trip['route_kwh'], up=-trip['route_kwh'], name='bus_soc_balance')
        model.row(arrival, lo=trip['soc_min'] + trip['route_kwh'], name='bus_arrival_soc')
        model.row(charged, up=trip['soc_max'] + trip['route_kwh'], name='bus_charged_soc')
        if q == 0:
            model.row({soc: 1.}, lo=trip['initial'], up=trip['initial'], name='bus_initial_and_periodic')

    # Integer guarantees and explicit reservations apply to every strict
    # vehicle, including dedicated fleet demand, not just mixed bus stations.
    installed_lookup = {}
    for s in case['sites']:
        if s['owner'] == 'F':
            continue
        for nid in nodes:
            for k in ks:
                if not any(s['faults'].get(nid, {}).get(k, {}).values()):
                    continue
                cap, base = capacity(s['id'], k, nid)
                selected = {p: model.var(('installed', s['id'], k, nid, p), up=1., integer=True)
                            for p in range(s['max_guns'] + 1)}
                model.row({idx: 1. for idx in selected.values()}, lo=1., up=1., name='installed_lookup_one')
                row = {idx: float(p) for p, idx in selected.items()}; _add(row, cap, -1.)
                model.row(row, lo=base, up=base, name='installed_lookup_count')
                installed_lookup[(s['id'], k, nid)] = selected
    for sid, k, nid, h in set(occupancy) | set(busocc):
        s = sites[sid]
        cap, base = capacity(sid, k, nid)
        failures = s['faults'].get(nid, {}).get(k, {}).get(str(h), 0)
        physical = dict(occupancy.get((sid, k, nid, h), {}))
        _add(physical, busocc.get((sid, k, nid, h), {}))
        if s['owner'] == 'F':
            firm = s['firm'].get(nid, {}).get(k, {}).get(str(h), s['m0'][k])
            guaranteed = max(0, min(s['m0'][k] - failures, firm))
            model.row(physical, up=guaranteed, name='third_party_guarantee')
        else:
            if failures:
                guaranteed_expression = {idx: float(max(0, p - failures))
                                         for p, idx in installed_lookup[(sid, k, nid)].items()}
                guaranteed_constant = 0.
            else:
                guaranteed_expression, guaranteed_constant = cap, base
            _add(physical, guaranteed_expression, -1.)
            model.row(physical, up=guaranteed_constant, name='integer_guarantee')
        if (sid, k, nid, h) in busocc:
            reserved = model.var(('res', sid, k, nid, h), up=s['max_guns'], integer=True)
            row = dict(busocc[(sid, k, nid, h)]); row[reserved] = -1.
            model.row(row, lo=0., up=0., name='bus_reservation_exact_occupancy')
            row = dict(occupancy.get((sid, k, nid, h), {})); row[reserved] = 1.
            if s['owner'] == 'F':
                model.row(row, up=guaranteed, name='public_without_bus_reserve')
            else:
                _add(row, guaranteed_expression, -1.)
                model.row(row, up=guaranteed_constant, name='public_without_bus_reserve')

    grid_expr = {}
    for node in case['nodes']:
        nid = node['id']
        for s in case['sites']:
            sid = s['id']
            ess, pv = module(sid, 'ne', nid), module(sid, 'np', nid)
            energy_enabled = bool(s['ess_max'] or s['pv_max'])
            for h in range(SLOTS):
                load = ev_power.get((sid, nid, h), {})
                model.row(load, up=s['cabinet_kw'], name='shared_power_cabinet')
                if energy_enabled:
                    grid = model.var(('grid', sid, nid, h), up=200.)
                    c = model.var(('c', sid, nid, h), up=s['ess_unit_kw'] * s['ess_max'])
                    d = model.var(('d', sid, nid, h), up=s['ess_unit_kw'] * s['ess_max'])
                    sol = model.var(('pv', sid, nid, h), up=s['pv_unit_kw'] * s['pv_max'])
                    state = model.var(('soc', sid, nid, h), up=s['ess_unit_kwh'] * s['ess_max'])
                    after = model.var(('soc', sid, nid, (h + 1) % SLOTS), up=s['ess_unit_kwh'] * s['ess_max'])
                    mode = model.var(('emode', sid, nid, h), up=int(bool(ess)), integer=True)
                    model.row({c: 1., mode: -s['ess_unit_kw']}, up=0., name='ess_no_simultaneous_charge')
                    model.row({d: 1., mode: s['ess_unit_kw']}, up=s['ess_unit_kw'], name='ess_no_simultaneous_discharge')
                    for idx, scale, mod in [(c, s['ess_unit_kw'], ess), (d, s['ess_unit_kw'], ess),
                                             (state, s['ess_unit_kwh'], ess),
                                             (sol, s['pv_unit_kw'] * s['pv_profile'][h], pv)]:
                        row = {idx: 1.}; _add(row, mod, -scale)
                        model.row(row, up=0., name='commissioned_energy_module')
                    model.row({after: 1., state: -1., c: -s['ess_eta_c'] * DT,
                               d: DT / s['ess_eta_d']}, lo=0., up=0., name='ess_week_continuity')
                    row = {grid: 1., c: -1., d: 1., sol: 1.}; _add(row, load, -1.)
                    model.row(row, lo=0., up=0., name='grid_energy_balance')
                    op, const = opened(sid, nid)
                    for idx, limit in [(c, s['ess_unit_kw']), (d, s['ess_unit_kw']), (sol, s['pv_unit_kw'])]:
                        row = {idx: 1.}; _add(row, op, -limit)
                        model.row(row, up=limit * const, name='energy_site_open')
                        if s['owner']=='N':
                            ready={model.index[('z',p['id'],a)]:1.
                                   for p in case['grid_projects'] if p['site']==sid
                                   for a in history(nid,p['lead'])}
                            row={idx:1.}; _add(row,ready,-limit)
                            model.row(row,up=0.,name='energy_grid_connection_ready')
                    grid_expr[(sid, nid, h)] = {grid: 1.}
                else:
                    grid_expr[(sid, nid, h)] = dict(load)
                row = dict(grid_expr[(sid, nid, h)])
                for p in case['grid_projects']:
                    if p['site'] == sid:
                        for a in history(nid, p['lead']):
                            idx = model.index[('z', p['id'], a)]
                            row[idx] = row.get(idx, 0.) - p['gain_site']
                model.row(row, up=s['g0'], name='station_grid_capacity')
        for f in case['feeders']:
            for h in range(SLOTS):
                row = {}
                for s in case['sites']:
                    if s['feeder'] == f['id']:
                        _add(row, grid_expr[(s['id'], nid, h)])
                for p in case['grid_projects']:
                    if p['feeder'] == f['id'] and p['gain_feeder']:
                        for a in history(nid, p['lead']):
                            row[model.index[('z', p['id'], a)]] = -p['gain_feeder']
                model.row(row, up=f['capacity'] - f['background'][h], name='shared_feeder_capacity')
    # Peak checks on event-aligned subintervals. Storage/PV dispatch is held
    # constant within each half hour; energy accounting still uses its exact
    # half-hour average grid draw. A partially occupied last slot MUST NOT
    # reduce the actual charger peak to its average.
    session_at = defaultdict(list)
    for arc in case['arcs']:
        idx = model.index[('x', arc['id'])]
        peak = ks[arc['k']]['power'] / ks[arc['k']]['eta']
        for h, avg in arc['power_profile']:
            session_at[(arc['site'], arc['node'], h)].append((idx, peak, avg * DT / ks[arc['k']]['power']))
    for menu in case['menus']:
        if menu['site'] is None:
            continue
        idx = model.index[('xi', menu['id'])]
        peak = ks[menu['k']]['power'] / ks[menu['k']]['eta']
        for h, avg in menu['power_profile']:
            session_at[(menu['site'], menu['node'], h)].append((idx, peak, avg * DT / ks[menu['k']]['power']))
    for atom in case.get('power_atoms', []):
        nid, h = atom['node'], atom['h']
        midpoint = (atom['lo'] + atom['hi']) / 2
        atom_grid = {}
        for s in case['sites']:
            sid = s['id']
            actual = {}
            for idx, peak, duration in session_at[(sid, nid, h)]:
                if midpoint < duration - 1e-10:
                    actual[idx] = actual.get(idx, 0.) + peak
            model.row(actual, up=s['cabinet_kw'], name='atomic_shared_cabinet_peak')
            net = dict(actual)
            if s['ess_max'] or s['pv_max']:
                net[model.index[('c', sid, nid, h)]] = 1.
                net[model.index[('d', sid, nid, h)]] = -1.
                net[model.index[('pv', sid, nid, h)]] = -1.
            atom_grid[sid] = dict(net)
            model.row(net, lo=0., name='atomic_no_reverse_flow')
            for p in case['grid_projects']:
                if p['site'] == sid:
                    for a in history(nid, p['lead']):
                        net[model.index[('z', p['id'], a)]] = -p['gain_site']
            model.row(net, up=s['g0'], name='atomic_station_grid_peak')
        for f in case['feeders']:
            row = {}
            for s in case['sites']:
                if s['feeder'] == f['id']:
                    _add(row, atom_grid[s['id']])
            for p in case['grid_projects']:
                if p['feeder'] == f['id'] and p['gain_feeder']:
                    for a in history(nid, p['lead']):
                        row[model.index[('z', p['id'], a)]] = -p['gain_feeder']
            model.row(row, up=f['capacity'] - f['background'][h], name='atomic_feeder_peak')
    if fixed_ops is not None:
        for key, value in fixed_ops.items():
            idx = model.index.get(tuple(key))
            if idx is not None:
                model.lo[idx] = model.up[idx] = value
    if objective == 'service':
        model.c = [0.] * len(model.keys)
        for arc in case['arcs']:
            model.c[model.index[('x', arc['id'])]] = -nodes[arc['node']]['prob'] * case['days_weight']
    if objective == 'energy':
        # Only used with construction and every public/bus action fixed.
        # It cannot change the capital objective or increase service by fiat.
        model.c = [0.] * len(model.keys)
        for key, index in model.index.items():
            if key[0] == 'grid':
                model.c[index] = DT
            elif key[0] in ('c', 'd'):
                model.c[index] = .001 * DT
    return model


def solve_case(case: dict, theta: float = .9, fixed_q=None, time_limit: float = 120,
               _fixed_build=None, _objective='investment', _fixed_ops=None) -> dict:
    started = time.perf_counter()
    try:
        model = _build(case, theta, fixed_q=fixed_q, fixed_build=_fixed_build, objective=_objective,
                       fixed_ops=_fixed_ops)
        res = model.solve(time_limit)
    except Exception as exc:
        return {'status': 'error', 'objective': None, 'bound': None, 'gap': None,
                'seconds': time.perf_counter() - started, 'error': str(exc), 'solution': {}}
    statuses = {0: 'optimal', 1: 'feasible_limit' if res.x is not None else 'limit_no_solution',
                2: 'infeasible', 3: 'unbounded', 4: 'error'}
    result = {'status': statuses.get(res.status, 'error'),
              'objective_kind': {'investment':'investment','service':'negative_expected_sessions','energy':'controlled_energy'}[_objective],
              'objective': float(res.fun) if res.fun is not None else None,
              'bound': float(res.mip_dual_bound) if getattr(res, 'mip_dual_bound', None) is not None else None,
              'gap': float(res.mip_gap) if getattr(res, 'mip_gap', None) is not None else None,
              'seconds': time.perf_counter() - started, 'message': res.message,
              'variables': len(model.keys), 'constraints': len(model.rows), 'solution': {}}
    if res.x is None:
        return result
    values = {key: float(v) for key, v in zip(model.keys, res.x)}
    # Retain sparse nonzeros plus all investment and bus SOC values. Zero values
    # are reconstructed by the independent auditor, not copied constraint rows.
    result['solution']['values'] = [{'key': list(key), 'value': value}
                                    for key, value in values.items()
                                    if abs(value) > 1e-9 or key[0] in ['y', 'n', 'z', 'ne', 'np', 'socb']]
    result['solution']['assignments'] = [{'arc': a['id'], 'count': values.get(('x', a['id']), 0.)}
                                        for a in case['arcs'] if values.get(('x', a['id']), 0.) > 1e-9]
    result['solution']['selected_bus'] = [{'menu': m['id']}
                                        for m in case['menus'] if values.get(('xi', m['id']), 0.) > .5]
    request_lookup = {r['id']: r for r in case['requests']}
    chargers = {k['id']: k for k in case['charger_types']}
    load = defaultdict(float)
    for a in case['arcs']:
        number = values.get(('x', a['id']), 0.)
        for h, p in a['power_profile']:
            load[(a['site'], a['node'], h)] += number * p / chargers[a['k']]['eta']
    for m in case['menus']:
        number = values.get(('xi', m['id']), 0.)
        if m['site'] is not None:
            for h, p in m['power_profile']:
                load[(m['site'], m['node'], h)] += number * p / chargers[m['k']]['eta']
    energy = []
    for node in case['nodes']:
        nid = node['id']
        for s in case['sites']:
            sid = s['id']
            for h in range(SLOTS):
                row = {'node': nid, 'site': sid, 'h': h,
                       'ev': load[(sid, nid, h)],
                       'c': values.get(('c', sid, nid, h), 0.),
                       'd': values.get(('d', sid, nid, h), 0.),
                       'pv': values.get(('pv', sid, nid, h), 0.),
                       'grid': values.get(('grid', sid, nid, h), load[(sid, nid, h)]),
                       'soc': values.get(('soc', sid, nid, h), 0.),
                       'soc_next': values.get(('soc', sid, nid, (h + 1) % SLOTS), 0.)}
                if any(abs(row[k]) > 1e-9 for k in ['ev', 'c', 'd', 'pv', 'grid', 'soc', 'soc_next']):
                    energy.append(row)
    result['solution']['energy'] = energy
    result['solution']['construction'] = [v for v in result['solution']['values']
                                          if v['key'][0] in ['y', 'n', 'z', 'ne', 'np'] and v['value'] > 1e-9]
    result['solution']['unserved'] = [{'request': r['id'], 'count': values[('u', r['id'])]}
                                     for r in case['requests'] if values[('u', r['id'])] > 1e-9]
    return result


def solve_capacity(case: dict, result: dict, theta: float = .9, time_limit: float = 120) -> dict:
    """Same construction, same obligations, maximum expected public sessions.

    Output kWh is measured in the SAME resulting allocation. It is not an
    independently optimized energy maximum combined with a count maximum.
    """
    build = result.get('solution', {}).get('construction', [])
    if not result.get('solution'):
        return {'status': 'error', 'error': 'No fixed layout provided', 'solution': {}}
    answer = solve_case(case, theta, time_limit=time_limit,
                        _fixed_build=build, _objective='service')
    if answer.get('solution'):
        node_lookup = {n['id']: n for n in case['nodes']}
        req = {r['id']: r for r in case['requests']}
        arc_lookup = {a['id']: a for a in case['arcs']}
        count, energy = 0., 0.
        for item in answer['solution']['assignments']:
            a = arc_lookup[item['arc']]
            weight = node_lookup[a['node']]['prob'] * case['days_weight']
            count += weight * item['count']
            energy += weight * item['count'] * req[a['request']]['e']
        answer['maximum_expected_sessions'] = count
        answer['same_assignment_expected_output_kwh'] = energy
        answer['fixed_construction_investment'] = result.get('objective')
        answer['objective_kind'] = 'negative_expected_sessions'
    return answer


def build_model(case: dict, theta: float = .9, fixed_q=None):
    """Inspection interface for mathematical regression tests."""
    return _build(case, theta, fixed_q=fixed_q)


def solve_witness(case: dict, theta: float = 1., time_limit: float = 120) -> dict:
    """Independently solve operations under the declared construction policy.

    The result must pass the independent checker before the policy is called
    a feasible witness. This routine never silently relaxes targets.
    """
    ops = {}
    for menu in case['menus']:
        chosen = ((menu['q'] % 4 < 3 and menu['site'] is None) or
                  (menu['q'] % 4 == 3 and menu['site'] == 's0'))
        ops[('xi', menu['id'])] = int(chosen)
    req = {r['id']: r for r in case['requests']}
    for arc in case['arcs']:
        if req[arc['request']]['g'] == 'fleet':
            ops[('x', arc['id'])] = int(arc['site'] == 's0' and arc['k'] == 'fast')
    # The reference policy actually dispatches its PV and storage: midday
    # solar charges 5 kW for two hours; at 21:00 storage delivers 18.05 kW
    # for half an hour. Stored weekly energy and cross-midnight SOC conserve.
    for node in case['nodes']:
        nid = node['id']
        for h in range(SLOTS):
            hh = h % 48
            active = node['year'] >= 1
            charging = active and 22 <= hh < 26
            discharging = active and hh == 42
            ops[('emode', 's5', nid, h)] = int(charging)
            ops[('c', 's5', nid, h)] = 5. if charging else 0.
            ops[('d', 's5', nid, h)] = 18.05 if discharging else 0.
            ops[('pv', 's5', nid, h)] = 5. if charging else 0.
    return solve_case(case, theta, time_limit=time_limit,
                      _fixed_build=case['witness']['construction'], _fixed_ops=ops)


if __name__ == '__main__':
    import argparse
    import json
    parser = argparse.ArgumentParser()
    parser.add_argument('--seed', type=int, default=20261001)
    parser.add_argument('--theta', type=float, default=.9)
    parser.add_argument('--witness', action='store_true')
    parser.add_argument('--time-limit', type=float, default=120.)
    args = parser.parse_args()
    case = generate_case(args.seed)
    answer = solve_witness(case, args.theta, args.time_limit) if args.witness else solve_case(case, args.theta, time_limit=args.time_limit)
    print(json.dumps({k: v for k, v in answer.items() if k != 'solution'}, ensure_ascii=False, indent=2))
