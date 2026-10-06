# -*- coding: utf-8 -*-
"""
★ 全城 MILP 求解（哈尔滨 1471 小区 / 413 站）
实现论文式(1)(3)(4)(5)(16)(25)(27)(33)(34) + 修订：占枪按时间 + 车型准入 + 分类门槛 + 快充承载
"""
if __name__ == "__main__":
    raise SystemExit(
        "历史入口已停用：旧算例存在混用快慢枪容量、需求分母或道路方向问题。"
        "请运行 recalc_solve.py；道路预处理使用 recalc_prepare.py --pbf <文件>，"
        "检查已保存的新结果使用 verify_recalc.py。旧源码仅保留供审查，不生成新结果。"
    )

import sys, io, json, math, time
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8', errors='replace')
import numpy as np
from collections import defaultdict
from scipy.optimize import milp, LinearConstraint, Bounds
from scipy.sparse import coo_matrix

OUT = r'D:\tmp\full'
D = json.load(open(OUT + r'\scene_full.json', encoding='utf-8'))
P = json.load(open(OUT + r'\params_final.json', encoding='utf-8'))
C = json.load(open(OUT + r'\city_case.json', encoding='utf-8'))
parks = D['parking']

reach = {int(k): [(int(a), b) for a, b in v] for k, v in C['reach'].items()}
used_sites = C['used_sites']
reqs = [tuple(r) for r in C['reqs']]
print("小区 %d | 站 %d | 批次 %d" % (len(reach), len(used_sites), len(reqs)))

GUNS = P['gun_types']
GMAP = {g['id']: g for g in GUNS}
P_MIN = P['p_min_taxi']
TH = P['service_thresholds']
EC = P['economics']
HP_MIN = P['high_power_share_min']
E_KWH = 18.0
HOUR_BIN = C['HOUR_BIN']
NBIN = 24 // HOUR_BIN

# 站点参数（按 OSM 停车位规模给容量，情景）
SITE = {}
for j in used_sites:
    SITE[j] = {"max_guns": 20, "g0": 0.0,
               "site_cost": EC['site_cost'],
               "grid_gain": 400.0, "grid_cost": EC['grid_gain_cost'],
               "feeder": "f%d" % (j % 4)}
FEEDERS = {"f%d" % i: 4000.0 for i in range(4)}

keys = {}; c = []; lo = []; up = []; integ = []
def var(key, lb=0., ub=np.inf, integer=False, cost=0.):
    key = tuple(key)
    if key in keys: return keys[key]
    i = len(c); keys[key] = i
    c.append(cost); lo.append(lb); up.append(ub); integ.append(integer)
    return i
rows = []; rlo = []; rup = []; rname = []
def row(terms, lb=-np.inf, ub=np.inf, name=""):
    t = {i: v for i, v in terms.items() if abs(v) > 1e-12}
    if t: rows.append(t); rlo.append(lb); rup.append(ub); rname.append(name)

print("\n建模中...")
t0 = time.perf_counter()
# ── 建设变量 ──
for j in used_sites:
    var(('y', j), 0, 1, True, SITE[j]['site_cost'])
    var(('z', j), 0, 1, True, SITE[j]['grid_cost'])
    for g in GUNS:
        var(('n', j, g['id']), 0, SITE[j]['max_guns'], True, g['cost'])
    row({keys[('n', j, g['id'])]: 1 for g in GUNS}, -np.inf, SITE[j]['max_guns'], "场地枪上限")
    for g in GUNS:
        row({keys[('n', j, g['id'])]: 1, keys[('y', j)]: -SITE[j]['max_guns']}, -np.inf, 0, "式22开工")

# ── 需求守恒 式(16) ──
xs = {}
for idx, (zi, g_, hb, cnt) in enumerate(reqs):
    u = var(('u', idx), 0, cnt)
    terms = {}
    for (j, mins) in reach[zi]:
        for g in GUNS:
            # 车型准入（式18/eq:gunaccess）
            if g_ in ('taxi', 'corporate') and g['p_eff'] < P_MIN - 1e-9:
                continue
            x = var(('x', idx, j, g['id']), 0, cnt)
            xs[(idx, j, g['id'])] = x
            terms[x] = 1.
    terms[u] = 1.
    row(terms, cnt, cnt, "式16守恒")

# ── 服务率 式(3) + 分类门槛 ──
by_g = defaultdict(list)
for idx, (zi, g_, hb, cnt) in enumerate(reqs):
    by_g[g_].append((idx, cnt))
for g_, lst in by_g.items():
    totD = sum(cnt for _, cnt in lst)
    tkey = {'taxi': 'theta_taxi', 'corporate': 'theta_corporate',
            'municipal': 'theta_municipal'}.get(g_, 'theta_N')
    theta = TH[tkey]
    row({keys[('u', idx)]: 1 for idx, _ in lst}, -np.inf, (1-theta)*totD, "式3服务率 %s" % g_)

# ── 占枪 式(25)(27)：按时间 e/p ──
for j in used_sites:
    cap = var(('cap', j), 0, SITE[j]['max_guns'])
    row({cap: 1, **{keys[('n', j, g['id'])]: -1 for g in GUNS}}, 0, 0, "cap")
    for hb in range(NBIN):
        terms = {cap: -1.0}
        for (idx, jj, gid), x in xs.items():
            if jj != j: continue
            zi, g_, hhb, cnt = reqs[idx]
            if hhb != hb: continue
            p = GMAP[gid]['p_eff']
            terms[x] = E_KWH / p / HOUR_BIN      # 占枪时长（折算到该时段的比例）
        row(terms, -np.inf, 0, "式27占枪")

# ── ★ 高功率承载约束（保证快充被建）──
# 快充服务能力 Σ n_fast*p_fast ≥ HP_MIN * Σ n_k*p_k
terms = {}
for j in used_sites:
    terms[keys[('n', j, 'fast')]] = GMAP['fast']['p_eff'] * (1 - HP_MIN)
    terms[keys[('n', j, 'slow')]] = -GMAP['slow']['p_eff'] * HP_MIN
row(terms, 0, np.inf, "★快充承载≥%.0f%%" % (HP_MIN*100))

# ── 电网 式(33)(34) ──
for j in used_sites:
    terms = {keys[('z', j)]: -SITE[j]['grid_gain']}
    for g in GUNS:
        terms[keys[('n', j, g['id'])]] = g['p_eff'] / g['eta']
    row(terms, -np.inf, SITE[j]['g0'], "式33站点容量")
for f, fcap in FEEDERS.items():
    terms = {}
    for j in used_sites:
        if SITE[j]['feeder'] != f: continue
        for g in GUNS:
            terms[keys[('n', j, g['id'])]] = g['p_eff'] / g['eta']
    if terms: row(terms, -np.inf, fcap, "式34馈线")

nv = len(c)
print("  变量 %s | 约束 %d | 建模 %.0fs" % (f"{nv:,}", len(rows), time.perf_counter()-t0))

A = coo_matrix(([v for r in rows for v in r.values()],
                ([i for i, r in enumerate(rows) for _ in r],
                 [j for r in rows for j in r])), shape=(len(rows), nv)).tocsr()
print("  稀疏矩阵 nz=%s" % f"{A.nnz:,}")

print("\n求解中（限时 1800s）...")
t0 = time.perf_counter()
res = milp(c=np.array(c), constraints=LinearConstraint(A, rlo, rup),
           integrality=np.array(integ), bounds=Bounds(lo, up),
           options={'time_limit': 1800, 'mip_rel_gap': 0.01})
el = time.perf_counter() - t0
print("★ status=%s 用时%.0fs" % (res.status, el))

out = {"status": int(res.status), "seconds": el, "n_var": nv, "n_row": len(rows),
       "n_sites": len(used_sites), "n_req": len(reqs)}
if res.x is not None:
    fast = sum(res.x[keys[('n', j, 'fast')]] for j in used_sites)
    slow = sum(res.x[keys[('n', j, 'slow')]] for j in used_sites)
    built = [j for j in used_sites
             if sum(res.x[keys[('n', j, g['id'])]] for g in GUNS) > .5]
    svc = {}
    for g_, lst in by_g.items():
        Dg = sum(cnt for _, cnt in lst)
        Ug = sum(res.x[keys[('u', idx)]] for idx, _ in lst)
        svc[g_] = (Dg-Ug)/Dg if Dg else 1.0
    obj = res.fun
    print("\n★ 全城结果:")
    print("   投资目标 = %.0f" % obj)
    print("   快充枪 %.0f 把 | 慢充枪 %.0f 把" % (fast, slow))
    print("   建设站 %d / %d" % (len(built), len(used_sites)))
    print("   快充承载占比 = %.1f%%" % (100*fast*GMAP['fast']['p_eff'] /
          (fast*GMAP['fast']['p_eff']+slow*GMAP['slow']['p_eff']+1e-9)))
    for g_, v in sorted(svc.items()):
        print("      %-10s 服务率 %.1f%%" % (g_, v*100))
    out.update({"objective": float(obj), "fast_guns": fast, "slow_guns": slow,
                "n_built": len(built), "service": svc,
                "built_sites": [{"osm_id": parks[j]['osm_id'], "name": parks[j]['name'],
                                 "lon": parks[j]['lon'], "lat": parks[j]['lat'],
                                 "fast": res.x[keys[('n', j, 'fast')]],
                                 "slow": res.x[keys[('n', j, 'slow')]]} for j in built]})
json.dump(out, open(OUT + r'\city_result.json', 'w', encoding='utf-8'),
          ensure_ascii=False, indent=1)
print("\n已存:", OUT + r'\city_result.json')
