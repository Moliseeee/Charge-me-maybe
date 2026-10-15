"""Build a frozen operations case from the published 199-site installation.

Only this adapter requires NumPy/SciPy. The simulator and viewer use stdlib.
The missing archived OD allocation is reconstructed, never presented as the
author's original allocation. No source data or paper is overwritten.
"""
from pathlib import Path
import csv
import hashlib
import json
import math

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
INPUT = REPO / 'data/moscow/模型输入'
RESULT = REPO / 'docs/moscow-charging-plan/04_计算结果'
SOURCE_COMMIT = 'f19e05a3ce29b211fe890907957b3d96ef1a8f4a'


def rows(path):
    with path.open(encoding='utf-8-sig', newline='') as stream:
        return list(csv.DictReader(stream))


def build(destination=None):
    import numpy as np
    from scipy.optimize import linprog
    from scipy.sparse import coo_matrix, vstack

    archived = rows(RESULT / 'MOS_milp_v3.0.0.csv')
    selected = [r for r in archived if r['record_type'] == 'station']
    if len(selected) != 199 or sum(int(r['units']) for r in selected) != 347:
        raise ValueError('Adapter requires the frozen 199-site / 347-unit installation')
    taz = rows(INPUT / 'MOS_taz_node.csv')
    population = {}
    for r in rows(INPUT / 'MOS_taz_population.csv'):
        if not r['pop_300m_radius'].strip() or int(r['taz_id']) in population:
            raise ValueError('Missing or duplicate population record')
        population[int(r['taz_id'])] = float(r['pop_300m_radius'])
    if {int(r['taz_id']) for r in taz} != set(population):
        raise ValueError('Population IDs must exactly match planning-grid IDs')
    weights = np.array([population[int(r['taz_id'])] for r in taz])
    if not np.isfinite(weights).all() or weights.min() < 0 or weights.sum() <= 0:
        raise ValueError('Invalid population weights; unknown values are not zero')
    params = json.loads((INPUT / 'MOS_params.json').read_text(encoding='utf-8'))
    total = sum(float(params['demand'][k]) for k in ('private_MWh_d', 'taxi_MWh_d'))
    demand = total * weights / weights.sum()
    candidates, seen = [], set()
    for name in ('MOS_M1b_parking_grid.csv', 'MOS_M2_extended.csv'):
        for r in rows(INPUT / name):
            uid = r['osm_id'] if '/' in r['osm_id'] else 'node/' + r['osm_id']
            if uid not in seen:
                seen.add(uid)
                candidates.append(uid)
    # Access only the numeric member. The legacy object-ID members are not unpickled.
    with np.load(RESULT / 'MOS_travel_matrix.npz', allow_pickle=False) as archive:
        T = np.asarray(archive['T'])
    if T.shape != (len(taz), len(candidates)) or np.any(T < 0):
        raise ValueError('Travel matrix dimensions / numeric range invalid')
    lookup = {uid: j for j, uid in enumerate(candidates)}
    times = T[:, [lookup[r['site_uid']] for r in selected]]
    ii, jj = np.where(times <= 18)
    target = np.array([float(r['allocated_MWh_d']) for r in selected])
    # All 18-minute edges to the fixed selected sites are allowed in this
    # operations adapter; the planning solver's nearest-K screen is not reapplied.
    # Equality per site preserves archived daily station throughput. Remaining
    # grid demand stays in the denominator as explicit unassigned requests.
    columns = np.arange(len(ii))
    A = coo_matrix((np.ones(len(ii)), (ii, columns)), shape=(len(taz), len(ii))).tocsr()
    B = coo_matrix((np.ones(len(ii)), (jj, columns)), shape=(199, len(ii))).tocsr()
    archived_target = target.copy()
    # Rounded archived station totals can exceed a tight origin constraint by
    # micro-MWh. Maximise admitted energy below every archived station target;
    # keep any rounding remainder explicitly unassigned rather than inventing demand.
    fit = linprog(-np.ones(len(ii)), A_ub=vstack([A, B]), b_ub=np.r_[demand, target],
                  bounds=(0, None), method='highs',
                  options={'primal_feasibility_tolerance': 1e-9})
    if not fit.success:
        raise RuntimeError('Cannot reconstruct a feasible OD assignment: ' + fit.message)
    allocated = np.asarray(A @ fit.x)
    residual = np.maximum(0, demand - allocated)
    target = np.asarray(B @ fit.x)
    if np.max(allocated - demand) > 1e-7 or np.max(archived_target-target) > 1e-4:
        raise RuntimeError('OD reconstruction residual too large')
    used_origins = set(int(i) for i in ii[fit.x > 1e-9])
    used_origins.update(int(i) for i in np.flatnonzero(residual > 1e-9))
    origins = {}
    for i in sorted(used_origins):
        # Keep more than the planning K=8 when available, explicitly for dispatch
        # evaluation. These are origin-to-station times, not station-to-station times.
        near = np.flatnonzero(times[i] <= 18)
        origins[str(int(taz[i]['taz_id']))] = {
            'lon': float(taz[i]['x']), 'lat': float(taz[i]['y']),
            'options': [[str(selected[j]['site_uid']), round(float(times[i,j]), 6)]
                        for j in near[np.argsort(times[i, near], kind='stable')[:12]]]}
    sites = []
    for j, r in enumerate(selected):
        positive = np.flatnonzero((jj == j) & (fit.x > 1e-9))
        sites.append({'id': r['site_uid'], 'label': f'MOS {j+1:03}',
            'lon': float(r['lon']), 'lat': float(r['lat']), 'units': int(r['units']),
            'unit_kw': 150., 'ports_per_unit': 2, 'connectors': ['CCS2', 'GB/T'],
            'daily_dc_kwh': float(target[j]*1000),
            'archived_daily_dc_kwh': float(archived_target[j]*1000),
            'grid': r['grid_name'], 'grid_status': r['grid_status'],
            'allowed_mva': float(r['grid_allowed_MVA']),
            'grid_distance_km': float(r['grid_distance_km']),
            'origins': [[str(int(taz[int(ii[e])]['taz_id'])), float(fit.x[e])] for e in positive]})
        # Ensure the original chosen destination is in the sampled origin's menu,
        # even when it lies outside the 12 alternate-dispatch choices.
        for e in positive:
            origin = origins[str(int(taz[int(ii[e])]['taz_id']))]
            if not any(a[0] == r['site_uid'] for a in origin['options']):
                origin['options'].append([r['site_uid'], round(float(times[int(ii[e]),j]),6)])
    sources = [RESULT/'MOS_milp_v3.0.0.csv', RESULT/'MOS_travel_matrix.npz'] + list(INPUT.glob('*.csv')) + [INPUT/'MOS_params.json']
    case = {'schema': 'mos-operations-1', 'source_commit': SOURCE_COMMIT,
        'label': '199站 / 347台 · 条件运行仿真', 'total_daily_dc_kwh': total*1000,
        'private_energy_share': float(params['demand']['private_MWh_d'])/total,
        'planning_unassigned_kwh': float(residual.sum()*1000),
        'sites': sites, 'origins': origins,
        'unassigned': [[str(int(taz[i]['taz_id'])), float(residual[i]*1000)]
                       for i in np.flatnonzero(residual > 1e-9)],
        'grids': {r['grid_name']: {'allowed_mva': float(r['grid_allowed_MVA']),
                                  'power_factor': .90, 'status': r['grid_status']} for r in selected},
        'map_cells': [[float(r['x']), float(r['y']), round(float(weights[i]),1)] for i,r in enumerate(taz)],
        'profile': [.30,.22,.18,.16,.20,.45,.90,1.70,1.95,1.45,1.05,1.,.95,.90,.85,.95,1.30,1.85,2.,1.70,1.25,.95,.65,.45],
        'assumptions': [
            '固定199站347台；设备、坐标及站级日电量来自归档规划结果。',
            '缺原始逐边解：在原18分钟路时矩阵上重构OD分配；不声称等同原规划的分配。',
            '各站日电量与用途份额守恒；请求起点按重构分配抽样，逐格只保证期望分配。',
            '私家30、出租40 kWh/次为分类型基准；SOC、到达曲线、等待耐心、驻留和故障均为模拟。',
            '本站每台150kW总功率；两枪分别CCS2和GB/T，单车受电曲线与接口份额为假设。',
            '邻站引导在车辆出发时选择其他到站路径，未伪造站到站路时；地图连线是示意路径。',
            '电网按名称合并容量预算；接线沿用最近站代理，非真实馈线或接入批复。',
            '局部2503网格承接给定91.58MWh/d情景；不称全莫斯科实测需求。',
            '站内布局为示意；运行指标来自同一事件与能量轨迹。'],
        'input_sha256': {str(p.relative_to(REPO)).replace('\\','/'): hashlib.sha256(p.read_bytes()).hexdigest() for p in sources},
        'assignment_check': {'site_max_rounding_adjustment_kWh': float(np.max(archived_target-target)*1000),
                             'total_rounding_adjustment_kWh': float((archived_target-target).sum()*1000),
                             'grid_max_oversupply_MWh': max(0.,float(np.max(allocated-demand))),
                             'edges': int(np.sum(fit.x>1e-9))}}
    destination = Path(destination or HERE/'data/case.json')
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_text(json.dumps(case, ensure_ascii=False, separators=(',', ':'), allow_nan=False), encoding='utf-8')
    print(f'Prepared {len(sites)} sites, {sum(s["units"] for s in sites)} units; unassigned={case["planning_unassigned_kwh"]:.6f} kWh')
    return case


if __name__ == '__main__':
    build()
