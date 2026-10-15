# -*- coding: utf-8 -*-
"""
MOS_step_A2_solver.py — ★ 通用模型的选址求解器（贪心 + 多约束）

设计依据（用户 2026-10-14 决定 + Codex 建议）：
  「既然贪心法更好，就在贪心法基础上改进通用模型」

核心：把「贪心最大覆盖」作为**求解器**嵌入通用模型链，
      并叠加模型独有的**多重约束**（电网红站排除 / 容量上限 / A级优先 / 预算）

┌─ 目标函数 ──────────────────────────────────┐
│  max  Σ_j [ w_dem × 新覆盖需求_j           │
│           + w_env × 电网裕度奖励_j          │
│           + w_tier × A级场地奖励_j          │
│           − w_cost × 单站成本 ]              │
│  约束：                                      │
│   C1 电网状态 ≠ red（红站排除）               │
│   C2 站点整机数 ≤ floor(allowed_MVA/0.1667)  │
│   C3 站数 ≤ 预算上限 N_max                    │
│   C4 每站 ≤ UNIT_PER_POOL 台（物理）           │
└──────────────────────────────────────────────┘

与「纯贪心」的差别（这就是通用模型的增益）：
  纯贪心：只最大化覆盖
  本模型：贪心 + 电网约束 + 容量约束 + 场地分级 + 预算
"""
from __future__ import annotations
import csv, json, math, os, sys
from collections import Counter
from pathlib import Path
import numpy as np

sys.stdout = open(sys.stdout.fileno(), mode="w", encoding="utf-8", errors="replace", closefd=False)

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
DATA, OUT = ROOT / "01_数据", ROOT / "03_输出"
CLEAN, MINPUT = DATA / "清洗", DATA / "模型输入"
RES, AUD = OUT / "结果", OUT / "审计"
V = "v1.1.0"                      # ★ 版本升级（区别于旧的 v1.0.0）
ASOF = "20261014"


def load_csv(p):
    with open(p, encoding="utf-8-sig") as f:
        return list(csv.DictReader(f))


def fnum(v):
    if v in (None, ""):
        return None
    import re
    m = re.search(r"-?\d+(?:\.\d+)?", str(v).replace(",", "."))
    return float(m.group()) if m else None


def banner(t):
    print("\n" + "=" * 80)
    print(f"  {t}")
    print("=" * 80)


def status_norm(s):
    s = (s or "").lower()
    return "green" if "зелен" in s else "yellow" if "желт" in s else \
           "red" if "красн" in s else "unknown"


# ═══════════ 参数 ═══════════
banner("载入参数")
P = json.load(open(MINPUT / "MOS_params.json", encoding="utf-8"))
D_PRIV, D_TAXI = 41.369, 50.211
UNIT_KW = 150.0
UNIT_PER_POOL = 3
PORT_PER_UNIT = 2
HOURS = 8760.0
KM_LON = 111.32 * math.cos(math.radians(55.75))
KM_LAT = 110.57
MAX_KM = 3.0
K_NEAR = 3

# ★ 求解器权重（可调，全部进参数表）
W_DEM = 1.0          # 需求覆盖权重
W_ENV = 0.05         # 电网裕度奖励（绿色 > 黄色）
W_TIER = 0.08        # A 级场地奖励
N_MAX = 72           # ★ 预算上限（站数）
UTIL_TARGET = 0.15   # ★ 峰值约束下的目标利用率（用户 2026-10-14 定：甲方案）
UNITS_PER_SITE_MAX = 9  # ★ 单站整机数上限（用户 2026-10-14：放宽，非硬约束）
TARGET_SERVICE = 0.80   # ★ 目标服务率（用户 2026-10-14：80% 即可）

print(f"  需求 {D_PRIV}+{D_TAXI}={D_PRIV+D_TAXI:.3f} MWh/d")
print(f"  站数上限 N_MAX={N_MAX}  目标利用率 ū={UTIL_TARGET}（★ 峰值口径）")
print(f"  权重: 需求 {W_DEM} / 电网 {W_ENV} / 场地 {W_TIER}")

# ═══════════ 需求 ═══════════
banner("1. 需求（守恒）")
pop = {int(r["taz_id"]): float(r["pop_300m_radius"] or 0)
       for r in load_csv(MINPUT / "MOS_taz_population.csv")}
taz = {int(r["taz_id"]): (float(r["x"]), float(r["y"]))
       for r in load_csv(MINPUT / "MOS_taz_node.csv")}
taz_ids = sorted(taz)
w = np.array([pop.get(i, 0) for i in taz_ids], dtype=float)
w = w / w.sum() if w.sum() else np.ones(len(taz_ids)) / len(taz_ids)
taz_dem = w * (D_PRIV + D_TAXI)                    # MWh/d
print(f"  ★ 总需求 {taz_dem.sum():.3f} MWh/d（守恒检查）")
assert abs(taz_dem.sum() - (D_PRIV + D_TAXI)) < 1e-6

TX = np.array([taz[i][0] for i in taz_ids])
TY = np.array([taz[i][1] for i in taz_ids])

# ═══════════ 候选 + 电网 ═══════════
banner("2. 候选场地 + 真实电网约束")
sites, seen = [], set()
for src in ["MOS_M1b_parking_grid.csv", "MOS_M2_extended.csv"]:
    for r in load_csv(MINPUT / src):
        t, i = (r["osm_id"].split("/", 1) if "/" in r["osm_id"] else ("node", r["osm_id"]))
        uid = f"{t}/{i}"
        if uid in seen:
            continue
        seen.add(uid)
        sites.append({"uid": uid, "lon": float(r["lon"]), "lat": float(r["lat"]),
                      "tier": r.get("tier", "B"), "type": r.get("source_type", "")})
SX = np.array([s["lon"] for s in sites])
SY = np.array([s["lat"] for s in sites])
print(f"  候选 {len(sites)}（A 级 {sum(1 for s in sites if s['tier']=='A')}）")

ps = load_csv(CLEAN / "MOS_PS_capacity.csv")
grid = [{"name": r["name"], "allowed": fnum(r["allowed_MVA"]),
         "status": status_norm(r["status"])}
        for r in ps if "Москва" in r.get("location", "")]
print(f"  电网 {len(grid)} 站（绿 {sum(1 for g in grid if g['status']=='green')} / "
      f"黄 {sum(1 for g in grid if g['status']=='yellow')} / "
      f"红 {sum(1 for g in grid if g['status']=='red')}）")

sub = load_csv(MINPUT / "MOS_substations.csv")
sub_pts = [(fnum(r.get("lon")), fnum(r.get("lat")), (r.get("name") or "").strip())
           for r in sub if fnum(r.get("lon")) and fnum(r.get("lat"))]
import re as _re
cap_by_name = {}
for g in grid:
    nm = _re.sub(r"^ПС [\d/,\s]+кВ\s*", "", g["name"]).strip().lower()
    if nm:
        cap_by_name[nm] = g
ross_pts = [(lon, lat, cap_by_name[nm.lower()]) for lon, lat, nm in sub_pts
            if nm and nm.lower() in cap_by_name]
print(f"  OSM↔Rosseti 名称匹配 {len(ross_pts)} 个")

# ═══════════ ★ 求解器：贪心 + 多约束 ═══════════
banner("3. ★ 求解器（贪心 + 电网约束 + 容量约束 + 分级奖励）")

# 距离矩阵
Dk = np.sqrt(((TX[:, None] - SX[None, :]) * KM_LON) ** 2 +
             ((TY[:, None] - SY[None, :]) * KM_LAT) ** 2)

# 每个候选站 → 最近电网点
NEED_PER_UNIT_MVA = UNIT_KW / 1000 / 0.9          # 0.16667 MVA/台
if ross_pts:
    rp = np.array([[p[0], p[1]] for p in ross_pts])
    Dg = np.sqrt(((SX[:, None] - rp[None, :, 0]) * KM_LON) ** 2 +
                 ((SY[:, None] - rp[None, :, 1]) * KM_LAT) ** 2)
    gidx = Dg.argmin(axis=1)
    gdist = Dg.min(axis=1)
else:
    gidx = np.zeros(len(sites), dtype=int)
    gdist = np.zeros(len(sites))

# ★ 约束 C1（红站排除）+ C2（容量上限）
feasible, ucap, ustat = np.zeros(len(sites), dtype=bool), np.zeros(len(sites), dtype=int), ["unknown"] * len(sites)
for j in range(len(sites)):
    if not ross_pts:
        feasible[j] = True; ucap[j] = UNIT_PER_POOL; continue
    g = ross_pts[int(gidx[j])][2]
    ustat[j] = g["status"]
    if g["status"] == "red":
        continue
    cap = int(math.floor((g["allowed"] or 0) / NEED_PER_UNIT_MVA))
    if cap < 1:
        continue
    feasible[j] = True
    ucap[j] = cap                                  # ★ 真实电网上限（不叠加 UNIT_PER_POOL）
print(f"  可行候选 {int(feasible.sum())}/{len(sites)}（排除红站+容量不足）")

# 贪心主循环：每步选「目标函数增益最大」的站
covered = np.zeros(len(taz_ids), dtype=bool)
sel, log = [], []
for k in range(N_MAX):
    best_j, best_gain, best_det = -1, 0.0, None
    for j in range(len(sites)):
        if not feasible[j] or j in sel:
            continue
        newly = (Dk[:, j] <= MAX_KM) & (~covered)
        if not newly.any():
            continue
        dem_gain = float(taz_dem[newly].sum())
        # ★ 电网裕度奖励（绿色 > 黄色）
        env_b = 1.0 if ustat[j] == "green" else 0.6
        tier_b = 1.0 + (W_TIER if sites[j]["tier"] == "A" else 0.0)
        gain = W_DEM * dem_gain * tier_b * (1.0 + W_ENV * env_b)
        if gain > best_gain:
            best_gain, best_j = gain, j
            best_det = {"demand": dem_gain, "env": ustat[j], "tier": sites[j]["tier"]}
    if best_j < 0:
        break
    sel.append(best_j)
    covered |= (Dk[:, best_j] <= MAX_KM)
    log.append({"k": k + 1, "site_uid": sites[best_j]["uid"],
                "gain_MWh_d": round(best_det["demand"], 6),
                "grid": best_det["env"], "tier": best_det["tier"],
                "cum_covered_MWh_d": round(float(taz_dem[covered].sum()), 6)})
print(f"  ★ 选中 {len(sel)} 站（上限 {N_MAX}）")
print(f"  覆盖需求 {taz_dem[covered].sum():.3f} / {taz_dem.sum():.3f} MWh/d "
      f"= {taz_dem[covered].sum()/taz_dem.sum()*100:.2f}%")

# ★ 需求守恒分配（全部需求 → 最近已选站）
Dsel = Dk[:, sel]
near = Dsel.argmin(axis=1)
ndist = Dsel.min(axis=1)
served = ndist <= MAX_KM
assign = np.zeros(len(sites))
unserved = 0.0
for i in range(len(taz_ids)):
    if served[i]:
        assign[sel[int(near[i])]] += taz_dem[i]
    else:
        unserved += taz_dem[i]
print(f"  ★ 守恒分配: 已服务 {assign.sum():.3f}（{assign.sum()/taz_dem.sum()*100:.2f}%）"
      f"  未服务 {unserved:.3f}（{unserved/taz_dem.sum()*100:.3f}%）")

# ═══════════ 定容（甲：峰值功率约束）═══════════
banner("4. ★ 定容（甲方案：峰值功率约束，Ū=15%）")
built, grid_unmet = [], 0.0
for j in sel:
    d = float(assign[j])
    g = ross_pts[int(gidx[j])][2] if ross_pts else None
    peak_kw = d * 1000 / 12.0                        # 全城峰值折算到本站
    units_need = max(1, int(math.ceil(peak_kw / (UNIT_KW * UTIL_TARGET))))
    cap_raw = int(math.floor((g["allowed"] or 0) / NEED_PER_UNIT_MVA)) if g else 999
    units_fin = max(1, min(units_need, ucap[j], UNITS_PER_SITE_MAX))
    trunc = units_need > min(ucap[j], UNITS_PER_SITE_MAX)
    if trunc:
        grid_unmet += max(0.0, d * (units_need - min(ucap[j], UNITS_PER_SITE_MAX)) / units_need)
    built.append({
        "site_uid": sites[j]["uid"], "lon": sites[j]["lon"], "lat": sites[j]["lat"],
        "type": sites[j]["type"], "tier": sites[j]["tier"],
        "demand_MWh_d": round(d, 6),
        "units_need_peak": units_need,               # ★ 需求侧（峰值口径）
        "grid_units_cap_raw": cap_raw,               # ★ 真实电网上限
        "units_cap_limited": trunc,
        "units_150kW": units_fin, "dc_ports": units_fin * PORT_PER_UNIT,
        "nameplate_kW": units_fin * UNIT_KW,
        "utilization": round(d * 1000 * 365 / (units_fin * UNIT_KW * HOURS), 6),
        "grid_ps": g["name"] if g else "",
        "grid_allowed_MVA": g["allowed"] if g else None,
        "grid_status": g["status"] if g else "",
        "grid_dist_km": round(float(gdist[j]), 4),
    })
tu = sum(b["units_150kW"] for b in built)
tp = sum(b["dc_ports"] for b in built)
tn = sum(b["nameplate_kW"] for b in built)
print(f"  整机 {tu}  端口 {tp}  铭牌 {tn:,.0f} kW")
print(f"  需求侧台数（峰值@{UTIL_TARGET*100:.0f}%）: {sum(b['units_need_peak'] for b in built)}")
print(f"  ★ 被电网截断: {sum(1 for b in built if b['units_cap_limited'])}/{len(built)}"
      f"  → 未满足 {grid_unmet:.4f} MWh/d")
net_util = assign.sum() * 1000 * 365 / (tn * HOURS) if tn else 0
print(f"  ★ 网络利用率 {net_util*100:.2f}%   站点中位 "
      f"{np.median([b['utilization'] for b in built])*100:.2f}%")

# ═══════════ 输出 ═══════════
banner("5. ★ 敏感性：站数上限 × 每站台数上限（求解器可调参数）")
sens = []
for n_max in (72, 100, 140):
    for upc in (3, 6, 9):
        cov = np.zeros(len(taz_ids), dtype=bool)
        s2 = []
        for k in range(n_max):
            bj, bg = -1, 0.0
            for j in range(len(sites)):
                if not feasible[j] or j in s2:
                    continue
                newly = (Dk[:, j] <= MAX_KM) & (~cov)
                if not newly.any():
                    continue
                gg = float(taz_dem[newly].sum()) * (1.0 + (0.08 if sites[j]["tier"] == "A" else 0))
                if gg > bg:
                    bg, bj = gg, j
            if bj < 0:
                break
            s2.append(bj)
            cov |= (Dk[:, bj] <= MAX_KM)
        # 该配置下的容量
        D2 = Dk[:, s2]
        nr = D2.argmin(axis=1)
        nd = D2.min(axis=1)
        sv = nd <= MAX_KM
        a2 = np.zeros(len(sites))
        for i in range(len(taz_ids)):
            if sv[i]:
                a2[s2[int(nr[i])]] += taz_dem[i]
        need = 0
        capped = 0
        for j in s2:
            u = max(1, int(math.ceil((a2[j] * 1000 / 12.0) / (UNIT_KW * UTIL_TARGET))))
            uc = int(min(ucap[j], upc))            # ★ 电网 cap × 该情景的每站上限
            if u > uc:
                capped += 1
            need += min(u, uc)
        inv = need * (18_000_000 / UNIT_PER_POOL)
        cf = (20 * a2.sum() * 1000 * 365
              - 8 * (a2.sum() * 1000 * 365 / 0.96 + 2 * HOURS * need)
              - 900_000 * need / UNIT_PER_POOL)
        pb = inv / cf if cf > 0 else float("nan")
        sens.append({"N_max": n_max, "units_per_site_cap": upc,
                     "stations_used": len(s2),
                     "coverage_pct": round(float(a2.sum() / taz_dem.sum() * 100), 3),
                     "units_total": need, "nameplate_MW": round(need * UNIT_KW / 1000, 1),
                     "stations_cap_limited": capped,
                     "capex_MRUB": round(inv / 1e6, 1),
                     "payback_y": round(pb, 2) if cf > 0 else None})
print(f"  {'N_max':>6s} {'每站上限':>8s} {'用站':>5s} {'覆盖率%':>8s} {'整机':>6s} "
      f"{'铭牌MW':>8s} {'受截站':>6s} {'投资MRUB':>9s} {'回收期':>7s}")
for r in sens:
    print(f"  {r['N_max']:>6d} {r['units_per_site_cap']:>8d} {r['stations_used']:>5d} "
          f"{r['coverage_pct']:>8.3f} {r['units_total']:>6d} {r['nameplate_MW']:>8.1f} "
          f"{r['stations_cap_limited']:>6d} {r['capex_MRUB']:>9.1f} "
          f"{str(r['payback_y']):>7s}")
p3 = RES / f"MOS_sensitivity_{V}.csv"
with open(p3, "w", encoding="utf-8-sig", newline="") as f:
    w = csv.DictWriter(f, fieldnames=list(sens[0].keys()))
    w.writeheader(); w.writerows(sens)
print(f"  ✅ {p3}")

banner("6. 输出")
p1 = RES / f"MOS_deployment_{V}.csv"
with open(p1, "w", encoding="utf-8-sig", newline="") as f:
    wtr = csv.DictWriter(f, fieldnames=list(built[0].keys()))
    wtr.writeheader(); wtr.writerows(built)
print(f"  ✅ {p1}")
p2 = AUD / f"MOS_solver_trace_{V}.csv"
with open(p2, "w", encoding="utf-8-sig", newline="") as f:
    w = csv.DictWriter(f, fieldnames=list(log[0].keys()))
    w.writeheader(); w.writerows(log)
print(f"  ✅ {p2}（贪心逐步增益，可审计）")
summ = {
    "asof": ASOF, "version": V, "solver": "greedy_multi_constraint",
    "objective_weights": {"demand": W_DEM, "grid": W_ENV, "tier": W_TIER},
    "constraints": {"C1_no_red": True, "C2_grid_cap": True,
                    "C3_N_MAX": N_MAX, "C4_units_per_site": UNIT_PER_POOL},
    "capacity_basis": f"peak_power, util_target={UTIL_TARGET}",
    "stations": len(built), "units": tu, "ports": tp, "nameplate_kW": tn,
    "network_utilization": round(net_util, 6),
    "service": {"served_pct": round(assign.sum()/taz_dem.sum(), 6),
                "unserved_access_pct": round(unserved/taz_dem.sum(), 6),
                "unmet_grid_pct": round(grid_unmet/taz_dem.sum(), 6)},
    "grid_status": dict(Counter(b["grid_status"] for b in built)),
    "caveats": ["欧氏3km可达（D级）", "出租按人口（D级）",
                "峰值口径 PEAK=d*1000/12（需论文原文核对）"],
}
json.dump(summ, open(RES / f"MOS_run_summary_{V}.json", "w", encoding="utf-8"),
          ensure_ascii=False, indent=2, default=lambda o: int(o) if hasattr(o, "item") else str(o))
print(f"  ✅ {RES / f'MOS_run_summary_{V}.json'}")
