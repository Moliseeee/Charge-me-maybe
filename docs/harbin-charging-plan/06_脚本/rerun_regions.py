# -*- coding: utf-8 -*-
"""
★★ 新分区口径重跑：分区 = EV 热力图 5 区
与旧版差异：
  · 需求按 EV 热力图口径分配（新增分区变量 a）
  · 跨区服务量 F_aa' 记录（论文式17）
  · 回代校验（铁律）
"""
if __name__ == "__main__":
    raise SystemExit(
        "历史入口已停用：旧算例存在混用快慢枪容量、需求分母或道路方向问题。"
        "请运行 recalc_solve.py；道路预处理使用 recalc_prepare.py --pbf <文件>，"
        "检查已保存的新结果使用 verify_recalc.py。旧源码仅保留供审查，不生成新结果。"
    )

import sys, io, json, time
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8', errors='replace')
import numpy as np
from collections import defaultdict
from scipy.optimize import milp, LinearConstraint, Bounds
from scipy.sparse import coo_matrix
sys.path.insert(0, r'D:\tmp')
from solve_audit import audit_solution, print_audit

OUT = r'D:\tmp\full'
P = json.load(open(OUT + r'\params_final.json', encoding='utf-8'))
GMAP = {g['id']: g for g in P['gun_types']}
P_MIN = P['p_min_taxi']; TH = P['service_thresholds']
EC = P['economics']; HP = P['high_power_share_min']
E = 18.0

C = json.load(open(OUT + r'\city_case.json', encoding='utf-8'))
R2 = json.load(open(OUT + r'\ev_regions_v2.json', encoding='utf-8'))
regions = R2['regions']
taz2reg = {}
for i, r in enumerate(regions):
    for t in r: taz2reg[int(t)] = i
print("分区: %d 个区" % len(regions))

reach = {int(k): [(int(a), b) for a, b in v] for k, v in C['reach'].items()}
used_sites = C['used_sites']
reqs = [tuple(r) for r in C['reqs']]
HB = C['HOUR_BIN']; NBIN = 24 // HB
KGUN = [g['id'] for g in P['gun_types']]

# 站点所属大区（按服务的需求来源判定）
site_reg = defaultdict(lambda: defaultdict(float))
gd = defaultdict(float)
for (zi, g, hb, cnt) in reqs:
    gd[g] += cnt
    a = taz2reg.get(zi)
    if a is None: continue
    for (j, mins) in reach.get(zi, []):
        site_reg[j][a] += cnt
site_main_reg = {j: max(d.items(), key=lambda x: x[1])[0] for j, d in site_reg.items()}
print("站点归属大区分布:", dict(sorted(
    defaultdict(int, {r: sum(1 for j in used_sites if site_main_reg.get(j) == r)
                      for r in range(len(regions))}).items())))

keys = {}; c = []; lo = []; up = []; integ = []
def var(key, lb=0., ub=np.inf, integer=False, cost=0.):
    key = tuple(key)
    if key in keys: return keys[key]
    i = len(c); keys[key] = i
    c.append(cost); lo.append(lb); up.append(ub); integ.append(integer); return i
rows = []; rlo = []; rup = []; rname = []
def row(t, lb=-np.inf, ub=np.inf, name=""):
    t = {i: v for i, v in t.items() if abs(v) > 1e-12}
    if t: rows.append(t); rlo.append(lb); rup.append(ub); rname.append(name)

MAXG = 20
for j in used_sites:
    var(('y', j), 0, 1, True, EC['site_cost'])
    var(('z', j), 0, 1, True, EC['grid_gain_cost'])
    for k in KGUN:
        var(('n', j, k), 0, MAXG, True, GMAP[k]['cost'])
    row({keys[('n', j, k)]: 1 for k in KGUN}, -np.inf, MAXG, "站枪上限")
    for k in KGUN:
        row({keys[('n', j, k)]: 1, keys[('y', j)]: -MAXG}, -np.inf, 0, "式22")

xv = {}
for (zi, g, hb, cnt) in reqs:
    for (j, mins) in reach.get(zi, []):
        for k in KGUN:
            if g in ('taxi', 'corporate') and GMAP[k]['p_eff'] < P_MIN - 1e-9:
                continue
            xv[(zi, g, hb, j, k)] = var(('x', zi, g, hb, j, k), 0, cnt)

by_batch = defaultdict(list)
for (zi, g, hb, j, k), x in xv.items():
    by_batch[(zi, g, hb)].append(x)
for (zi, g, hb, cnt) in reqs:
    u = var(('u', zi, g, hb), 0, cnt)
    t = {x: 1.0 for x in by_batch.get((zi, g, hb), [])}; t[u] = 1.0
    if t: row(t, cnt, cnt, "式16守恒")

byg = defaultdict(dict)
for (zi, g, hb, j, k), x in xv.items():
    byg[g][x] = byg[g].get(x, 0) + 1.0
for g, t in byg.items():
    tk = {'taxi':'theta_taxi','corporate':'theta_corporate',
          'municipal':'theta_municipal'}.get(g, 'theta_N')
    row(t, TH[tk]*gd[g], np.inf, "式3服务率")

occ = defaultdict(dict)
for (zi, g, hb, j, k), x in xv.items():
    occ[(j, hb)][x] = occ[(j, hb)].get(x, 0) + E/GMAP[k]['p_eff']
for (j, hb), t in occ.items():
    for k in KGUN:
        t[keys[('n', j, k)]] = -HB
    row(t, -np.inf, 0, "式27占枪")

for j in used_sites:
    t = {keys[('z', j)]: -400.0}
    for k in KGUN:
        t[keys[('n', j, k)]] = GMAP[k]['p_eff']/GMAP[k]['eta']
    row(t, -np.inf, 0, "式33容量")
for f in range(4):
    t = {}
    for j in used_sites:
        if j % 4 != f: continue
        for k in KGUN:
            t[keys[('n', j, k)]] = GMAP[k]['p_eff']/GMAP[k]['eta']
    if t: row(t, -np.inf, 6000, "式34馈线")
t = {}
for j in used_sites:
    t[keys[('n', j, 'fast')]] = 60*(1-HP)
    t[keys[('n', j, 'slow')]] = -7*HP
row(t, 0, np.inf, "快充承载")

nv = len(c)
A = coo_matrix(([v for r in rows for v in r.values()],
                ([i for i, r in enumerate(rows) for _ in r],
                 [j for r in rows for j in r])), shape=(len(rows), nv)).tocsr()
print("变量 %s | 约束 %d | 求解中(限时 900s)..." % (format(nv, ','), len(rows)))
t0 = time.perf_counter()
r = milp(c=np.array(c), constraints=LinearConstraint(A, rlo, rup),
         integrality=np.array(integ), bounds=Bounds(lo, up),
         options={'time_limit': 900, 'mip_rel_gap': 0.0})
el = time.perf_counter() - t0
print("status=%s 用时 %.0fs 目标=%.0f" % (r.status, el, r.fun or -1))
if r.x is None:
    print("未取得可行解（≠不可行）"); sys.exit()

params = {"gun_types": P['gun_types'], "_E": E, "_HB": HB, "_NBIN": NBIN}
rep = audit_solution(A, r.x, rlo, rup, rname, lo, up, integ, keys, used_sites, params)
rep['status'] = int(r.status); rep['obj'] = float(r.fun or -1)
print_audit(rep, "新分区版")

if rep['feasible']:
    built = [j for j in used_sites if sum(r.x[keys[('n', j, k)]] for k in KGUN) > .5]
    # 跨区服务量（论文式17）
    cross = defaultdict(float)
    for (zi, g, hb, j, k), xv_i in xv.items():
        a = taz2reg.get(zi)
        a2 = site_main_reg.get(j)
        if a is None or a2 is None: continue
        if a != a2:
            cross[(a, a2)] += r.x[xv_i]
    # 各区建设统计
    per_reg = defaultdict(lambda: {"fast": 0.0, "slow": 0.0, "sites": 0})
    for j in built:
        a2 = site_main_reg.get(j, 0)
        per_reg[a2]["fast"] += r.x[keys[('n', j, 'fast')]]
        per_reg[a2]["slow"] += r.x[keys[('n', j, 'slow')]]
        per_reg[a2]["sites"] += 1
    out = {"status": int(r.status), "objective": float(r.fun or -1),
           "seconds": el, "n_var": nv, "n_row": len(rows),
           "fast_guns": rep['guns']['fast'], "slow_guns": rep['guns']['slow'],
           "n_built": len(built), "capacity": rep['capacity_sessions'],
           "feasible": True, "violations": 0, "phase": "new_regions",
           "per_region": {str(k): v for k, v in per_reg.items()},
           "cross_region": {"%d->%d" % k: v for k, v in cross.items()},
           "regions_meta": R2.get('ev', []),
           "built_sites": [{"osm_id": j, "lon": None, "lat": None,
                            "region": site_main_reg.get(j, -1),
                            "fast": r.x[keys[('n', j, 'fast')]],
                            "slow": r.x[keys[('n', j, 'slow')]]} for j in built]}
    json.dump(out, open(OUT + r'\result_new_regions.json', 'w', encoding='utf-8'),
              ensure_ascii=False, indent=1)
    print("\n★ 分区建设分布:")
    for a in sorted(per_reg):
        v = per_reg[a]
        print("  区%d: 快充 %.0f | 慢充 %.0f | 站 %d" % (a, v['fast'], v['slow'], v['sites']))
    print("\n★ 跨区服务量 Top10:")
    for (a, a2), v in sorted(cross.items(), key=lambda x: -x[1])[:10]:
        print("  区%d → 区%d: %.0f 次/日" % (a, a2, v))
    print("\n已存:", OUT + r'\result_new_regions.json')
