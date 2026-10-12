import copy
import hashlib

import pytest

from lab.common import OUT, read
from lab.station_detail import (LABEL, NODES, PLANS, WEEK_MINUTES, build_demo,
                                generate_all, validate_demo, vehicle_state)


def fingerprint(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


@pytest.mark.parametrize('plan', PLANS)
@pytest.mark.parametrize('node', NODES)
def test_saved_station_sessions_obey_physical_limits(plan, node):
    replay = read(OUT / f'replay_{plan}_{node}.json')
    demo = read(OUT / f'station_demo_{plan}_{node}.json')
    assert validate_demo(demo)
    assert demo == build_demo(replay)
    assert demo['source'].startswith(LABEL)
    assert demo['plan'] == plan and demo['node'] == node
    for sid, station in demo['stations'].items():
        assets = replay['sites'][sid]['assets']
        assert station['layout']['fast_count'] == assets['guns']['fast']
        assert station['layout']['slow_count'] == assets['guns']['slow']
        assert station['layout']['grid_capacity_kw'] == assets['grid_capacity']
        if not assets['active'] or not assets['grid_ready']:
            assert not station['operational']
            assert station['bays'] == station['vehicles'] == []
            assert station['summary']['charging_utilization'] is None
            continue
        assert station['summary']['peak_queue_count'] >= 3
        assert station['summary']['p95_wait_min'] > 30
        assert 0 < station['summary']['charging_utilization'] < station['summary']['occupancy_utilization'] < 1
        assert any(int(v['start_min'] // 1440) < int(v['leave_min'] // 1440)
                   for v in station['vehicles'])
        # Check all minutes independently of the event-sweep validator.
        power = [0.0] * WEEK_MINUTES
        occupied = {b['id']: [False] * WEEK_MINUTES for b in station['bays']}
        for v in station['vehicles']:
            assert 0 <= v['arrival_min'] <= v['enter_min'] < v['start_min'] < v['end_min'] < v['leave_min'] <= WEEK_MINUTES
            assert v['requested_kwh'] == v['delivered_kwh']
            assert v['initial_kwh'] + v['delivered_kwh'] <= v['battery_kwh']
            for minute in range(int(v['enter_min']), int(v['leave_min'])):
                assert not occupied[v['bay_id']][minute]
                occupied[v['bay_id']][minute] = True
            for minute in range(int(v['start_min']), int(v['end_min'])):
                power[minute] += v['power_kw']
        assert max(power) <= assets['grid_capacity'] + 1.e-8
        assert sum(power) / 60 == pytest.approx(station['summary']['delivered_kwh'])


def test_generation_is_deterministic_and_preserves_original_results(tmp_path):
    originals = []
    for plan in PLANS:
        for node in NODES:
            name = f'replay_{plan}_{node}.json'
            source = OUT / name
            originals.append((source, fingerprint(source)))
            (tmp_path / name).write_bytes(source.read_bytes())
    replays_before = {p.name: fingerprint(p) for p in tmp_path.glob('replay_*.json')}
    files = generate_all(tmp_path)
    assert len(files) == 9
    first = {p.name: p.read_bytes() for p in files}
    generate_all(tmp_path)
    assert {p.name: p.read_bytes() for p in files} == first
    assert {p.name: fingerprint(p) for p in tmp_path.glob('replay_*.json')} == replays_before
    assert all(fingerprint(path) == before for path, before in originals)


def test_equal_assets_do_not_manufacture_plan_differences():
    replay = read(OUT / 'replay_existing_root.json')
    alternate = copy.deepcopy(replay)
    alternate['plan'] = 'joint'
    assert build_demo(replay)['stations'] == build_demo(alternate)['stations']


def test_states_and_half_open_interval_boundaries():
    station = read(OUT / 'station_demo_existing_root.json')['stations']['s0']
    vehicle = next(v for v in station['vehicles'] if v['wait_min'] > 0)
    assert vehicle_state(vehicle, vehicle['arrival_min'] - .1) == 'not_arrived'
    assert vehicle_state(vehicle, vehicle['arrival_min']) == 'waiting'
    assert vehicle_state(vehicle, vehicle['enter_min']) == 'entering'
    assert vehicle_state(vehicle, vehicle['start_min']) == 'charging'
    assert vehicle_state(vehicle, vehicle['end_min']) == 'occupied_after_charge'
    assert vehicle_state(vehicle, vehicle['leave_min']) == 'departed'


@pytest.mark.parametrize('mutation, message', [
    (lambda s: s['vehicles'][0].update(delivered_kwh=999), 'energy'),
    (lambda s: s['vehicles'][0].update(leave_min=20000), 'timeline'),
    (lambda s: s['layout'].update(grid_capacity_kw=1), 'capacity'),
    (lambda s: s['layout'].update(queue_capacity=0), 'Queue'),
    (lambda s: s['summary'].update(average_wait_min=999), 'summary'),
    (lambda s: s.update(operational=False), 'Uncommissioned'),
])
def test_invalid_sessions_are_rejected(mutation, message):
    demo = read(OUT / 'station_demo_existing_root.json')
    mutation(demo['stations']['s0'])
    with pytest.raises(ValueError, match=message):
        validate_demo(demo)


def test_overlapping_bay_occupancy_is_rejected():
    demo = read(OUT / 'station_demo_existing_root.json')
    vehicles = demo['stations']['s0']['vehicles']
    # First two vehicles enter simultaneously on separate guns. Assigning
    # both to the same gun keeps their times/energy valid but overlaps bays.
    vehicles[1]['bay_id'] = vehicles[0]['bay_id']
    with pytest.raises(ValueError, match='overlaps'):
        validate_demo(demo)


def test_fifo_cannot_be_bypassed_by_a_later_arrival():
    demo = read(OUT / 'station_demo_existing_root.json')
    vehicles = demo['stations']['s0']['vehicles']
    index = next(i for i in range(1, len(vehicles))
                 if vehicles[i - 1]['enter_min'] > vehicles[i]['arrival_min'] + 1)
    vehicle = vehicles[index]
    shift = vehicles[index - 1]['enter_min'] - 1 - vehicle['enter_min']
    for field in ('enter_min', 'start_min', 'end_min', 'leave_min'):
        vehicle[field] += shift
    vehicle['wait_min'] = vehicle['enter_min'] - vehicle['arrival_min']
    with pytest.raises(ValueError, match='FIFO'):
        validate_demo(demo)


def test_capacity_limited_mixed_guns_and_no_supply():
    replay = {'plan': 'test', 'node': 'root', 'sites': {
        'mixed': {'assets': {'guns': {'fast': 1, 'slow': 1}, 'grid_capacity': 11,
                             'active': True, 'grid_ready': True}},
        'offline': {'assets': {'guns': {'fast': 2, 'slow': 0}, 'grid_capacity': 70,
                               'active': True, 'grid_ready': False}},
        'zero': {'assets': {'guns': {'fast': 1, 'slow': 0}, 'grid_capacity': 0,
                            'active': True, 'grid_ready': True}},
    }}
    demo = build_demo(replay)
    mixed = demo['stations']['mixed']
    assert sum(b['power_kw'] for b in mixed['bays']) == pytest.approx(11)
    assert {b['kind'] for b in mixed['bays']} == {'fast', 'slow'}
    assert {v['bay_id'] for v in mixed['vehicles']} == {b['id'] for b in mixed['bays']}
    assert mixed['summary']['peak_power_kw'] <= 11 + 1.e-8
    assert validate_demo(demo)
    for sid in ('offline', 'zero'):
        assert not demo['stations'][sid]['operational']
        assert demo['stations'][sid]['bays'] == demo['stations'][sid]['vehicles'] == []


def test_fractional_installed_gun_count_is_rejected():
    replay = read(OUT / 'replay_existing_root.json')
    replay['sites']['s0']['assets']['guns']['fast'] = 1.5
    with pytest.raises(ValueError, match='gun counts'):
        build_demo(replay)
