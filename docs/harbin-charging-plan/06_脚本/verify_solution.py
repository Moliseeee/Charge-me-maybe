# -*- coding: utf-8 -*-
"""
★★★ 回代校验：求解器返回的解真的满足所有约束吗？
这是我从没做过的步骤，也是所有"假结果"的根源。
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
E_KWH = 18.0; HB = C['HOUR_BIN']; NBIN = 24 // HB
KGUN = [g['id'] for g in P['gun_types']]

gd = defaultdict(float)
for zi, g, hb, cnt in reqs:
    gd[g] += cnt

# ── 建模（带约束名，便于定位违例）──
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

MAXG = 40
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
    lst = by_batch.get((zi, g, hb), [])
    u = var(('u', zi, g, hb), 0, cnt)
    t = {x: 1.0 for x in lst}; t[u] = 1.0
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
    occ[(j, hb)][x] = occ[(j, hb)].get(x, 0) + E_KWH/GMAP[k]['p_eff']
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
print("模型: 变量 %s | 约束 %d" % (format(nv, ','), len(rows)))

print("\n求解（限时 300s）...")
t0 = time.perf_counter()
res = milp(c=np.array(c), constraints=LinearConstraint(A, rlo, rup),
           integrality=np.array(integ), bounds=Bounds(lo, up),
           options={'time_limit': 300, 'mip_rel_gap': 0.0})
el = time.perf_counter() - t0
print("status=%s（0=optimal 保证可行；1=达时限，**不保证可行**）用时 %.0fs" % (res.status, el))
print("目标值: %.0f" % (res.fun or -1))

if res.x is None:
    print("无解"); sys.exit()

# ═══════════════════════════════════════════
# ★★★ 回代校验（我从未做过的关键一步）
# ═══════════════════════════════════════════
print("\n" + "=" * 80)
print("★★★ 回代校验：Ax 是否满足 [rlo, rup]")
print("=" * 80)
x = np.array(res.x)
Ax = A @ x
tol = 1e-6
viol_lo = Ax < np.array(rlo) - tol
viol_up = Ax > np.array(rup) + tol
n_viol = int(viol_lo.sum() + viol_up.sum())
print("总约束 %d | ★ 违例 %d 条" % (len(rlo), n_viol))
if n_viol:
    print("\n违例明细（前 15 条，按超出量排序）:")
    over = np.where(viol_up, Ax - np.array(rup), 0)
    under = np.where(viol_lo, np.array(rlo) - Ax, 0)
    mag = over + under
    idx = np.argsort(-mag)[:15]
    for i in idx:
        if mag[i] <= tol: continue
        print("  [%s] %s: Ax=%.4f  bounds=[%.4f, %.4f]  超出 %.4f" % (
            i, rname[i] if i < len(rname) else "?", Ax[i], rlo[i], rup[i], mag[i]))
    # 按约束类型统计
    from collections import Counter
    cnt = Counter()
    for i in range(len(rlo)):
        if mag[i] > tol:
            cnt[rname[i]] += 1
    print("\n违例按类型统计:", dict(cnt))
else:
    print("✅ 全部满足，解可行")

# 具体物理核账
print("\n" + "=" * 80)
print("物理核账")
print("=" * 80)
fa = sum(x[keys[('n', j, 'fast')]] for j in used_sites)
sl = sum(x[keys[('n', j, 'slow')]] for j in used_sites)
print("解: 快充 %.0f | 慢充 %.0f | 总 %.0f 把" % (fa, sl, fa+sl))
need_gh = sum(cnt * (E_KWH/GMAP[k]['p_eff'])
              for (zi, g, hb, j, k), xx in xv.items())  # placeholder
print("解提供枪时能力: %.0f 把 × 24h = %.0f 枪·小时" % (fa+sl, (fa+sl)*24))
tot_gh = 0
for (zi, g, hb, cnt) in reqs:
    tot_gh += cnt * 0.9 * (E_KWH/60)   # 乐观：全快充
print("需求枪时(乐观全快充): %.0f 枪·小时" % tot_gh)
print("→ 能力 %s 需求" % ("≥ ✅" if (fa+sl)*24 >= tot_gh else "＜ ❌ 不可行"))
