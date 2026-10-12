"""Independent, deterministic station-level display sessions.

Only the installed guns and grid capacity come from the saved network replay.
These integer vehicles are synthetic display examples, not a disaggregation of
the network's continuous public flows or a new evaluation of an optimal plan.
Times are minutes from the beginning of the representative week. Occupancy is
[enter_min, leave_min); electrical load is [start_min, end_min). Input energy
equals delivered energy in this explicitly lossless display model.
"""
from collections import defaultdict
import hashlib
import math
from pathlib import Path
import random

from .common import OUT, read, save

WEEK_MINUTES = 7 * 24 * 60
PLANS = ('existing', 'joint', 'energy')
NODES = ('root', 'y27', 'y28')
LABEL = '站内合成模拟'
SOURCE = LABEL + '；仅继承方案投运枪数及接入容量，不与全网聚合结果逐辆对应，不改变原优化结论。'
RATED_POWER_KW = {'fast': 30.0, 'slow': 7.0}


def _gun_count(value):
    number = float(value)
    if not math.isfinite(number) or number < 0 or abs(number - round(number)) > 1.e-8:
        raise ValueError('Installed gun counts must be nonnegative integers')
    return int(round(number))


def _peak(intervals):
    """Maximum weighted concurrency, releasing end events before new starts."""
    events = []
    for start, end, weight in intervals:
        if end > start:
            events.extend(((start, weight), (end, -weight)))
    current = maximum = 0.0
    for _, delta in sorted(events):
        current += delta
        maximum = max(maximum, current)
    return maximum


def _statistics(vehicles, bay_count):
    waits = sorted(v['enter_min'] - v['arrival_min'] for v in vehicles)
    charge_minutes = sum(v['end_min'] - v['start_min'] for v in vehicles)
    occupied_minutes = sum(v['leave_min'] - v['enter_min'] for v in vehicles)
    available_minutes = bay_count * WEEK_MINUTES
    return {
        'vehicle_count': len(vehicles),
        'completed_count': len(vehicles),
        'average_wait_min': sum(waits) / len(waits) if waits else 0.0,
        'p95_wait_min': waits[math.ceil(.95 * len(waits)) - 1] if waits else 0.0,
        'max_wait_min': max(waits, default=0.0),
        'peak_queue_count': int(round(_peak(
            (v['arrival_min'], v['enter_min'], 1) for v in vehicles))),
        'delivered_kwh': sum(v['delivered_kwh'] for v in vehicles),
        'peak_power_kw': _peak((v['start_min'], v['end_min'], v['power_kw'])
                               for v in vehicles),
        'charging_minutes': charge_minutes,
        'occupied_minutes': occupied_minutes,
        'available_bay_minutes': available_minutes,
        'idle_bay_minutes': available_minutes - occupied_minutes,
        'charging_utilization': charge_minutes / available_minutes if available_minutes else None,
        'occupancy_utilization': occupied_minutes / available_minutes if available_minutes else None,
        'measurement': '完整合成会话；等待截至入位；P95用最近秩；利用率分母为投运枪数×10080分钟。',
    }


def _arrival_candidates(site_id, node, bay_count):
    # Do not seed by plan: equal installed assets in two plans yield equal
    # display examples rather than artificial performance differences.
    seed = int.from_bytes(hashlib.sha256(f'{site_id}:{node}:station-demo-v1'.encode()).digest()[:8], 'big')
    rng = random.Random(seed)
    candidates = []
    for day in range(7):
        for clock, amount in ((390, bay_count), (540, 4 * bay_count),
                              (750, bay_count), (1050, 4 * bay_count)):
            for index in range(amount):
                candidates.append((day * 1440 + clock + index * 2, rng.randrange(3),
                                   rng.randint(36, 52), rng.randint(8, 18),
                                   rng.randint(12, 28), rng.randint(60, 85)))
        if day < 6:
            # The final day's late block is omitted so all accepted sessions
            # finish in the displayed week. Earlier blocks cross midnight.
            for index in range(2 * bay_count):
                candidates.append((day * 1440 + 1420 + index * 2, rng.randrange(3),
                                   rng.randint(36, 52), rng.randint(8, 18),
                                   rng.randint(12, 28), rng.randint(60, 85)))
    return sorted(candidates)


def build_station(site_id, replay_site, node):
    assets = replay_site['assets']
    counts = {kind: _gun_count(assets['guns'].get(kind, 0)) for kind in RATED_POWER_KW}
    capacity = float(assets['grid_capacity'])
    if not math.isfinite(capacity) or capacity < 0:
        raise ValueError('Grid capacity must be finite and nonnegative')
    operational = bool(assets['active'] and assets['grid_ready'] and capacity > 0 and sum(counts.values()))
    bays = []
    if operational:
        rated_total = sum(counts[kind] * power for kind, power in RATED_POWER_KW.items())
        power_factor = min(1.0, capacity / rated_total)
        for kind, count in counts.items():
            for index in range(count):
                bays.append({'id': f'{site_id}_{kind}_{index + 1}', 'kind': kind,
                             'power_kw': RATED_POWER_KW[kind] * power_factor,
                             'rated_power_kw': RATED_POWER_KW[kind], 'role': 'public'})
    layout = {'fast_count': counts['fast'], 'slow_count': counts['slow'],
              # Bus support must not invent another gun or impersonate H01.
              'bus_bay_count': 0, 'queue_capacity': max(6, 4 * len(bays)) if bays else 0,
              'grid_capacity_kw': capacity}
    vehicles = []
    available = {bay['id']: 0.0 for bay in bays}
    last_enter = 0.0
    if bays:
        for index, candidate in enumerate(_arrival_candidates(site_id, node, len(bays))):
            arrival, category, duration, hold, initial, battery = candidate
            bay = min(bays, key=lambda b: (available[b['id']], b['id']))
            enter = max(float(arrival), available[bay['id']], last_enter)
            start = enter + 2.0
            # Slow guns use longer sessions; duration is bounded so the
            # display remains useful even for a capacity-limited station.
            charging_minutes = duration + (30 if bay['kind'] == 'slow' else 0)
            end = start + charging_minutes
            leave = end + hold
            if leave > WEEK_MINUTES:
                break
            energy = bay['power_kw'] * charging_minutes / 60.0
            vehicles.append({'id': f'{site_id}_v{index + 1:04d}',
                             'category': ('private', 'taxi', 'fleet')[category],
                             'bay_id': bay['id'], 'arrival_min': float(arrival),
                             'enter_min': enter, 'start_min': start,
                             'end_min': end, 'leave_min': leave,
                             'initial_kwh': float(initial), 'battery_kwh': float(battery),
                             'requested_kwh': energy, 'delivered_kwh': energy,
                             'power_kw': bay['power_kw'], 'wait_min': enter - arrival})
            available[bay['id']] = leave
            last_enter = enter
    return {'site_id': site_id, 'label': site_id.upper() + ' · ' + LABEL,
            'source': SOURCE, 'operational': operational,
            'layout': layout, 'bays': bays, 'vehicles': vehicles,
            'summary': _statistics(vehicles, len(bays))}


def build_demo(replay):
    demo = {'schema': 1, 'plan': replay['plan'], 'node': replay['node'],
            'source': SOURCE, 'horizon_min': WEEK_MINUTES,
            'time_reference': 'minutes from week start; half-open intervals',
            'states': ['waiting', 'entering', 'charging', 'occupied_after_charge', 'departed'],
            'stations': {sid: build_station(sid, site, replay['node'])
                         for sid, site in sorted(replay['sites'].items())}}
    validate_demo(demo)
    return demo


def vehicle_state(vehicle, minute):
    """Display state; setup is explicit and not counted as charging energy."""
    for boundary, state in ((vehicle['arrival_min'], 'not_arrived'),
                            (vehicle['enter_min'], 'waiting'),
                            (vehicle['start_min'], 'entering'),
                            (vehicle['end_min'], 'charging'),
                            (vehicle['leave_min'], 'occupied_after_charge')):
        if minute < boundary:
            return state
    return 'departed'


def validate_demo(demo):
    """Reject impossible display data before writing or binding it to a UI."""
    if demo.get('schema') != 1 or not demo.get('source', '').startswith(LABEL):
        raise ValueError('Station demo schema/source is missing')
    horizon = demo['horizon_min']
    for sid, station in demo['stations'].items():
        if station['site_id'] != sid or not station['source'].startswith(LABEL):
            raise ValueError('Station identity/source mismatch')
        bays = {b['id']: b for b in station['bays']}
        vehicles = station['vehicles']
        layout = station['layout']
        if len(bays) != len(station['bays']):
            raise ValueError('Duplicate bay identity')
        if not station['operational'] and (bays or vehicles):
            raise ValueError('Uncommissioned station cannot host display sessions')
        if station['operational'] and len(bays) != layout['fast_count'] + layout['slow_count']:
            raise ValueError('Bay count differs from installed gun count')
        if any(not math.isfinite(b['power_kw']) or b['power_kw'] <= 0 for b in bays.values()):
            raise ValueError('Invalid bay power')
        occupied = defaultdict(list)
        previous_arrival = previous_enter = previous_start = -1.0
        ids = set()
        for vehicle in vehicles:
            if vehicle['id'] in ids:
                raise ValueError('Duplicate vehicle identity')
            ids.add(vehicle['id'])
            bay = bays.get(vehicle['bay_id'])
            if bay is None:
                raise ValueError('Session refers to an absent bay')
            times = [vehicle[key] for key in ('arrival_min', 'enter_min', 'start_min', 'end_min', 'leave_min')]
            if not all(math.isfinite(t) for t in times) or not (0 <= times[0] <= times[1] < times[2] < times[3] <= times[4] <= horizon):
                raise ValueError('Invalid session timeline')
            arrival, enter, start, end, leave = times
            if arrival < previous_arrival or enter < previous_enter or start < previous_start:
                raise ValueError('Station queue violates FIFO')
            previous_arrival, previous_enter, previous_start = arrival, enter, start
            power = vehicle['power_kw']
            energies = [vehicle[key] for key in ('initial_kwh', 'battery_kwh', 'requested_kwh', 'delivered_kwh')]
            if not all(math.isfinite(e) for e in energies) or not math.isfinite(power):
                raise ValueError('Nonfinite vehicle energy or power')
            initial, battery, requested, delivered = energies
            if not (0 <= initial < battery and 0 < delivered <= requested and initial + delivered <= battery + 1.e-8 and 0 < power <= bay['power_kw'] + 1.e-8):
                raise ValueError('Invalid battery/charging energy')
            if not math.isclose(delivered, power * (end - start) / 60, abs_tol=1.e-8):
                raise ValueError('Charging power does not conserve energy')
            if not math.isclose(vehicle['wait_min'], enter - arrival, abs_tol=1.e-8):
                raise ValueError('Waiting duration is inconsistent')
            occupied[bay['id']].append((enter, leave))
        for intervals in occupied.values():
            intervals.sort()
            if any(right[0] < left[1] - 1.e-8 for left, right in zip(intervals, intervals[1:])):
                raise ValueError('Bay occupancy overlaps')
        peak_power = _peak((v['start_min'], v['end_min'], v['power_kw']) for v in vehicles)
        if peak_power > layout['grid_capacity_kw'] + 1.e-8:
            raise ValueError('Station power exceeds grid capacity')
        if _peak((v['arrival_min'], v['enter_min'], 1) for v in vehicles) > layout['queue_capacity']:
            raise ValueError('Queue exceeds its display capacity')
        expected = _statistics(vehicles, len(bays))
        for key, value in expected.items():
            actual = station['summary'].get(key)
            if isinstance(value, (int, float)):
                if actual is None or not math.isclose(actual, value, abs_tol=1.e-8):
                    raise ValueError('Station summary does not match sessions: ' + key)
            elif actual != value:
                raise ValueError('Station summary does not match sessions: ' + key)
    return True


def generate_all(output_dir=OUT):
    """Read nine immutable replays and write only station_demo_*.json."""
    output_dir = Path(output_dir)
    generated = []
    for plan in PLANS:
        for node in NODES:
            replay = read(output_dir / f'replay_{plan}_{node}.json')
            if replay['plan'] != plan or replay['node'] != node:
                raise ValueError('Replay identity does not match its filename')
            demo = build_demo(replay)
            target = output_dir / f'station_demo_{plan}_{node}.json'
            save(target, demo)
            generated.append(target)
    return generated


if __name__ == '__main__':
    for path in generate_all():
        print(path.name)
