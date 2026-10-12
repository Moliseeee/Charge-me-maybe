"""Compare packaged UE station evidence with the independent session data."""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from lab.common import OUT, read
from lab.station_detail import validate_demo, vehicle_state

VIEWS = ('station-dark-map', 'station-overview', 'station-charger',
         'station-queue', 'station-vehicle', 'station-charging',
         'station-year-change', 'station-energy', 'station-return')
STATES = {'waiting': '排队等待', 'entering': '驶入车位',
          'charging': '正在充电', 'occupied_after_charge': '充毕占位',
          'departed': '正在离场'}


def evidence(path):
    raw = path.read_bytes()
    encoding = 'utf-16' if raw[:2] in (b'\xff\xfe', b'\xfe\xff') else 'utf-8-sig'
    return json.loads(raw.decode(encoding))


def expected(station, minute):
    metrics = dict(waiting=0, parking=0, charging=0, postcharge=0,
                   active=0, power_kw=0, completed=0)
    bays = {bay['id']: '空闲' for bay in station['bays']}
    visible = {}
    completed_waits = []
    current_waits = []
    counts = {'waiting': 'waiting', 'entering': 'parking',
              'charging': 'charging', 'occupied_after_charge': 'postcharge'}
    for vehicle in station['vehicles']:
        if vehicle['end_min'] <= minute:
            metrics['completed'] += 1
            completed_waits.append(vehicle['wait_min'])
        if not vehicle['arrival_min'] <= minute < vehicle['leave_min'] + 1:
            continue
        state = vehicle_state(vehicle, minute)
        visible[vehicle['id']] = STATES[state]
        metrics['active'] += 1
        if state in counts:
            metrics[counts[state]] += 1
        if state == 'waiting':
            current_waits.append(minute - vehicle['arrival_min'])
        if state == 'charging':
            metrics['power_kw'] += vehicle['power_kw']
        if vehicle['enter_min'] <= minute < vehicle['leave_min']:
            bays[vehicle['bay_id']] = STATES[state]
    metrics['idle'] = len(bays) - metrics['parking'] - metrics['charging'] - metrics['postcharge']
    completed_waits.sort()
    metrics['avg_wait_min'] = sum(completed_waits) / len(completed_waits) if completed_waits else 0
    metrics['p95_wait_min'] = completed_waits[math.ceil(.95 * len(completed_waits)) - 1] if completed_waits else 0
    metrics['current_wait_avg_min'] = sum(current_waits) / len(current_waits) if current_waits else 0
    metrics['current_wait_max_min'] = max(current_waits, default=0)
    return metrics, bays, visible


def verify(folder, data_dir):
    results = []
    for index, name in enumerate(VIEWS):
        path = folder / (name + '.json')
        view = evidence(path)
        assert path.with_suffix('.png').exists(), (name, 'rendered screenshot missing')
        assert view['view'] == name
        interior = index not in (0, 8)
        assert view['station_interior'] == interior, (name, 'wrong scene mode')
        if not interior:
            results.append({'view': name, 'checks': 'passed', 'scene': 'map'})
            continue
        demo = read(data_dir / f"station_demo_{view['plan']}_{view['node']}.json")
        assert validate_demo(demo)
        station = demo['stations'][view['selected_site']]
        assert view['station_source'] == station['source']
        assert view['station_source'].startswith('站内合成模拟')
        metrics, bays, visible = expected(station, view['minute'])
        for field, value in metrics.items():
            assert math.isclose(view['interior_metrics'].get(field, 0), value, abs_tol=1.e-4), (name, field, value)
        assert {b['id']: b['state'] for b in view['interior_bays']} == bays
        assert {v['id']: v['state'] for v in view['interior_visible_vehicles']} == visible
        assert metrics['power_kw'] <= station['layout']['grid_capacity_kw'] + 1.e-4
        assert metrics['idle'] >= 0
        assert view['interior_component_count'] > 20, (name, 'station components absent')
        assert view['interior_static_instances'] > 30, (name, 'station geometry absent')
        results.append({'view': name, 'checks': 'passed', 'station': view['selected_site'],
                        'minute': view['minute'], 'metrics': metrics,
                        'components': view['interior_component_count'],
                        'instances': view['interior_static_instances']})
    assert results[1]['metrics']['charging'] == 1 and results[1]['metrics']['postcharge'] == 1
    assert results[1]['metrics']['waiting'] == 6
    assert results[5]['metrics']['charging'] == 2 and results[5]['metrics']['waiting'] == 6
    assert evidence(folder / 'station-year-change.json')['node'] == 'y27'
    energy = evidence(folder / 'station-energy.json')
    assert energy['plan'] == 'energy' and energy['selected_site'] == 's5'
    return {'checks': 'passed', 'views': results,
            'limit': 'Data and geometry checks require separate visual review of the actual PNGs.'}


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('folder', type=Path)
    parser.add_argument('--data-dir', type=Path, default=OUT)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    result = verify(args.folder, args.data_dir)
    text = json.dumps(result, ensure_ascii=False, indent=2)
    if args.output:
        args.output.write_text(text, encoding='utf-8')
    print(text)
