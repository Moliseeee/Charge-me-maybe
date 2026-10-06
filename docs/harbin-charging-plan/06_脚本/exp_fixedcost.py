# -*- coding: utf-8 -*-
"""
★ 验证诊断：对偶间隙是否真由「站点固定费」造成？
做法：跑三组对照，都限时 300s，比较 gap
  A. 完整模型（含固定费）        ← 基准
  B. 去掉站点固定费             ← 若无 gap，证明固定费是元凶
  C. 去掉固定费 + 枪数取连续     ← 纯 LP，应为 0 gap
另：报告每组的 LP 下界与可行上界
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

OUT = r'D:\tmp\full'
P = json.load(open(OUT + r'\params_final.json', encoding='utf-8'))
C = json.load(open(OUT + r'\city_case.json', encoding='utf-8'))
reach = {int(k): [(int(a), b) for a, b in v] for k, v in C['reach'].items()}
used_sites = C['used_sites']; reqs = [tuple(r) for r in C['reqs']]
GMAP = {g['id']: g for g in P['gun_types']}
P_MIN = P['p_min_taxi']; TH = P['service_thresholds']
EC = P['economics']; HP = P['high_power_share_min']
E_KWH = 18.0; HB = C['HOUR_BIN']; KGUN = [g['id'] for g in P['gun_types']]

sd = defaultdict(float); gd = defaultdict(float)
for zi, g, hb, cnt in reqs:
    gd[g] += cnt
    for j, _ in reach.get(zi, []):
        sd[(j, g, hb)] += cnt

def build(no_fixed=False, relax_int=False):
    keys = {}; c = []; lo = []; up = []; integ = []
    def var(key, lb=0., ub=np.inf, integer=False, cost=0.):
        key = tuple(key)
        if key in keys: return keys[key]
        i = len(c); keys[key] = i
        c.append(cost); lo.append(lb); up.append(ub); integ.append(integer); return i
    rows = []; rlo = []; rup = []
    def row(t, lb=-np.inf, ub=np.inf):
        t = {i: v for i, v in t.items() if abs(v) > 1e-12}
        if t: rows.append(t); rlo.append(lb); rup.append(ub)
    sc = 0.0 if no_fixed else EC['site_cost']
    for j in used_sites:
        var(('y', j), 0, 1, True, sc if not relax_int else 0.0)
        var(('z', j), 0, 1, not relax_int, EC['grid_gain_cost'])
        for k in KGUN:
            var(('n', j, k), 0, 20, not relax_int, GMAP[k]['cost'])
        row({keys[('n', j, k)]: 1 for k in KGUN}, -np.inf, 20)
        if not (no_fixed and relax_int):
            for k in KGUN:
                row({keys[('n', j, k)]: 1, keys[('y', j)]: -20}, -np.inf, 0)
    serv = {}
    for (j, g, hb), cd in sd.items():
        for k in KGUN:
            if g in ('taxi', 'corporate') and GMAP[k]['p_eff'] < P_MIN - 1e-9:
                continue
            serv[(j, g, hb, k)] = var(('s', j, g, hb, k), 0, cd)
    byg = defaultdict(dict)
    for (j, g, hb, k), x in serv.items():
        byg[g][x] = byg[g].get(x, 0) + 1.0
    for g, t in byg.items():
        tk = {'taxi': 'theta_taxi', 'corporate': 'theta_corporate',
              'municipal': 'theta_municipal'}.get(g, 'theta_N')
        row(t, TH[tk]*gd[g], np.inf)
    bu = defaultdict(set)
    for (j, g, hb, k) in serv: bu[j].add(hb)
    for j in used_sites:
        for hb in bu[j]:
            t = {}
            for (jj, g, hbb, kk), x in serv.items():
                if jj != j or hbb != hb: continue
                t[x] = E_KWH / GMAP[kk]['p_eff'] / HB
            for k in KGUN:
                t[keys[('n', j, k)]] = -1.0
            if len(t) > 2: row(t, -np.inf, 0)
    for j in used_sites:
        t = {keys[('z', j)]: -400.0}
        for k in KGUN:
            t[keys[('n', j, k)]] = GMAP[k]['p_eff'] / GMAP[k]['eta']
        row(t, -np.inf, 0)
    for f in range(4):
        t = {}
        for j in used_sites:
            if j % 4 != f: continue
            for k in KGUN:
                t[keys[('n', j, k)]] = GMAP[k]['p_eff'] / GMAP[k]['eta']
        if t: row(t, -np.inf, 6000)
    t = {}
    for j in used_sites:
        t[keys[('n', j, 'fast')]] = 60*(1-HP)
        t[keys[('n', j, 'slow')]] = -7*HP
    row(t, 0, np.inf)
    nv = len(c)
    A = coo_matrix(([v for r in rows for v in r.values()],
                    ([i for i, r in enumerate(rows) for _ in r],
                     [j for r in rows for j in r])), shape=(len(rows), nv)).tocsr()
    return c, A, lo, up, integ, rlo, rup, keys

print("=" * 78)
print("★ 对照实验：谁是 35% 对偶间隙的元凶？")
print("=" * 78)
cases = [
    ("A 完整模型（含固定费）", dict(no_fixed=False, relax_int=False)),
    ("B 无站点固定费", dict(no_fixed=True, relax_int=False)),
    ("C 无固定费+枪数连续", dict(no_fixed=True, relax_int=True)),
]
res_summary = []
for name, kw in cases:
    c, A, lo, up, integ, rlo, rup, keys = build(**kw)
    t0 = time.perf_counter()
    r = milp(c=np.array(c), constraints=LinearConstraint(A, rlo, rup),
             integrality=np.array(integ), bounds=Bounds(lo, up),
             options={'time_limit': 300, 'mip_rel_gap': 0.0})
    el = time.perf_counter() - t0
    nint = sum(1 for i in integ if i)
    print("\n[%s]" % name)
    print("   整数变量 %s | 变量 %s | 约束 %d" % (format(nint, ','), format(len(c), ','), len(rlo)))
    print("   status=%s 用时%.0fs 目标=%.0f" % (r.status, el, r.fun or -1))
    res_summary.append((name, r.status, r.fun, nint))

print("\n" + "=" * 78)
print("★ 结论")
print("=" * 78)
print("%-26s %8s %12s %10s" % ("模型", "status", "目标", "整数变量"))
for n, s, f, ni in res_summary:
    print("%-26s %8s %12s %10s" % (n, s, "%.0f" % f if f else "-", format(ni, ',')))
print("""
判读：
 · 若 B（无固定费）快速收敛到 status=0 → 固定费是不可分性主因
 · 若 C（全连续）极快且目标明显更低 → 印证 LP 松弛虚低
 · A 与 B 的目标差 = 固定费在图中的实际占比
""")
