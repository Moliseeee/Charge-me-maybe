# -*- coding: utf-8 -*-
"""
MOS_step_A_siting.py — 选址定容（接入真实电网容量约束）

对应赛题产出：
  1) 选址部署（deployment model）
  2) 枪口配置（charging station performance）
  3) 利用率预测（station utilization）

相对 v4/v6 的改进：
  ★ 接入 Rosseti 官方 625 站真实容量（可用接入 MVA + 状态 绿/黄/红）
  ★ 电网约束：红色站排除，容量上限约束枪数
  ★ 输出站点级利用率（不只网络平均）
"""
from __future__ import annotations
import csv, json, math, os, sys
from collections import defaultdict, Counter
from pathlib import Path
import numpy as np

sys.stdout = open(sys.stdout.fileno(), mode="w", encoding="utf-8", errors="replace", closefd=False)

# ═══════════ 路径（配置化，不硬编码）═══════════
HERE = Path(__file__).resolve().parent
ROOT = HERE.parent   # 02_程序 → Moscow_Charging_Sim                      # D:\Moscow_Charging_Sim
DATA = ROOT / "01_数据"
OUT = ROOT / "03_输出"

RAW = DATA / "原始"
CLEAN = DATA / "清洗"
MINPUT = DATA / "模型输入"
RES = OUT / "结果"
AUD = OUT / "审计"

for d in (CLEAN, MINPUT, RES, AUD):
    d.mkdir(parents=True, exist_ok=True)

ASOF = "20261014"
VERSION = "v1.0.0"


def load_csv(p):
    with open(p, encoding="utf-8-sig") as f:
        return list(csv.DictReader(f))


def fnum(v):
    if v is None:
        return None
    s = str(v).strip().replace(",", ".")
    try:
        return float(s)
    except ValueError:
        import re
        m = re.search(r"-?\d+(?:\.\d+)?", s)
        return float(m.group()) if m else None


def banner(t):
    print("\n" + "=" * 78)
    print(f"  {t}")
    print("=" * 78)


# ═══════════ 0. 参数 ═══════════
banner("0. 载入参数")
P = json.load(open(MINPUT / "MOS_params.json", encoding="utf-8"))
D_PRIV, D_TAXI = 41.369, 50.211            # MWh/d
POOL_PRIV, POOL_TAXI = 30, 42              # 论文能力池
PORTS_PER_POOL, UNIT_PER_POOL = 6, 3
UNIT_KW = 150.0
UNIT_NAMEPLATE = 450.0                     # 单池铭牌（3×150）
HOURS = 8760.0
print(f"  需求 {D_PRIV}+{D_TAXI}={D_PRIV+D_TAXI:.3f} MWh/d")
print(f"  能力池 {POOL_PRIV}+{POOL_TAXI}={POOL_PRIV+POOL_TAXI} → 端口 {(POOL_PRIV+POOL_TAXI)*PORTS_PER_POOL}")

# ═══════════ 1. 需求（人口权重）═══════════
banner("1. 需求生成（论文 §7.3 公式 × GHSL 人口权重）")
pop = {int(r["taz_id"]): float(r["pop_300m_radius"] or 0)
       for r in load_csv(MINPUT / "MOS_taz_population.csv")}
taz = {int(r["taz_id"]): {"lon": float(r["x"]), "lat": float(r["y"])}
       for r in load_csv(MINPUT / "MOS_taz_node.csv")}
taz_ids = sorted(taz)
w = np.array([pop.get(i, 0) for i in taz_ids], dtype=float)
w = w / w.sum() if w.sum() else np.ones(len(taz_ids)) / len(taz_ids)
# ★ 单位口径：D_PRIV/D_TAXI 已是 MWh/d；w 归一化后直接相乘即 MWh/d（不再 /1000）
demand = {i: {"private": D_PRIV * w[k], "taxi": D_TAXI * w[k]}
          for k, i in enumerate(taz_ids)}
s_priv = sum(d["private"] for d in demand.values())
s_taxi = sum(d["taxi"] for d in demand.values())
print(f"  私家 {s_priv:.3f}（论文 {D_PRIV}）误差 {abs(s_priv-D_PRIV)/D_PRIV*100:.4f}%")
print(f"  出租 {s_taxi:.3f}（论文 {D_TAXI}）误差 {abs(s_taxi-D_TAXI)/D_TAXI*100:.4f}%")
assert abs(s_priv - D_PRIV) / D_PRIV < 0.01, "私家需求对账失败"
assert abs(s_taxi - D_TAXI) / D_TAXI < 0.01, "出租需求对账失败"

# ═══════════ 2. 候选场地 ═══════════
banner("2. 候选场地（M1b 网格降采样 + M2 扩充，按 site_uid 去重）")
sites, seen = [], set()
for src, stype in [("MOS_M1b_parking_grid.csv", "parking"),
                   ("MOS_M2_extended.csv", "extended")]:
    for r in load_csv(MINPUT / src):
        t, i = (r["osm_id"].split("/", 1) + [""])[:2] if "/" in r["osm_id"] else ("node", r["osm_id"])
        uid = f"{t}/{i}"
        if uid in seen:
            continue
        seen.add(uid)
        sites.append({"site_uid": uid, "lon": float(r["lon"]), "lat": float(r["lat"]),
                      "type": r.get("source_type", stype),
                      "tier": r.get("tier", "B"),
                      "cap": fnum(r.get("capacity"))})
print(f"  唯一候选 {len(sites)}（A 级 {sum(1 for s in sites if s['tier']=='A')}）")

# ═══════════ 3. ★ 真实电网容量 ═══════════
banner("3. ★ Rosseti 官方电网容量（真实数据）")
ps = load_csv(CLEAN / "MOS_PS_capacity.csv")


def status_norm(s):
    s = (s or "").lower()
    return "green" if "зелен" in s else "yellow" if "желт" in s else \
           "red" if "красн" in s else "unknown"


grid = []
for r in ps:
    loc = r.get("location", "")
    if "Москва" not in loc:
        continue          # ★ 只取莫斯科市（排除莫斯科州 —— 污染陷阱）
    grid.append({
        "pc_num": r["pc_num"], "name": r["name"], "location": loc,
        "transformers": r["transformers"],
        "load_MVA": fnum(r["load_MVA"]),
        "surplus_MVA": fnum(r["surplus_MVA"]),
        "allowed_MVA": fnum(r["allowed_MVA"]),
        "status": status_norm(r["status"]),
    })
g_avail = sum(g["allowed_MVA"] for g in grid if g["allowed_MVA"])
g_green = sum(g["allowed_MVA"] for g in grid
              if g["status"] == "green" and g["allowed_MVA"])
print(f"  莫斯科市 {len(grid)} 站")
print(f"  状态: {dict(Counter(g['status'] for g in grid))}")
print(f"  ★ 可用接入 {g_avail:,.1f} MVA   绿色站 {g_green:,.1f} MVA")

# ═══════════ 4. 可达性（欧氏代理，D 级）═══════════
banner("4. 可达性（★ 欧氏 3km 代理 — D 级，非真实路时）")
KM_LON = 111.32 * math.cos(math.radians(55.75))
KM_LAT = 110.57
A = np.array([[taz[i]["lon"], taz[i]["lat"]] for i in taz_ids])
B = np.array([[s["lon"], s["lat"]] for s in sites])
Dk = np.sqrt(((A[:, 0:1] - B[None, :, 0]) * KM_LON) ** 2 +
             ((A[:, 1:2] - B[None, :, 1]) * KM_LAT) ** 2)
MAX_KM, K = 3.0, 3
reach = Dk <= MAX_KM
order = np.argsort(Dk, axis=1)[:, :K]
site_dem = np.zeros(len(sites))
for i, ti in enumerate(taz_ids):
    r = order[i]
    n = int(reach[i, r].sum())
    if n == 0:
        continue
    for j in r:
        if reach[i, j]:
            site_dem[int(j)] += sum(demand[ti].values()) / n
print(f"  可达对 {reach.sum():,}  →  涉及站 {int((site_dem>0).sum())}")

# ═══════════ 5. ★ 选址定容（电网约束）═══════════
banner("5. ★ 选址定容（真实电网约束：红站排除 + 容量上限）")
# 变电站空间索引（用 OSM 坐标 + Rosseti 容量按名匹配）
sub = load_csv(MINPUT / "MOS_substations.csv")
sub_xy = [(fnum(r.get("lon")), fnum(r.get("lat")), (r.get("name") or "").strip())
          for r in sub if fnum(r.get("lon")) and fnum(r.get("lat"))]
cap_by_name = {}
for g in grid:
    import re as _re
    nm = _re.sub(r"^ПС [\d/,\s]+кВ\s*", "", g["name"]).strip().lower()
    cap_by_name[nm] = g
ross_pts = []
for lon, lat, nm in sub_xy:
    k = nm.lower()
    if k and k in cap_by_name:
        ross_pts.append((lon, lat, cap_by_name[k]))
print(f"  OSM↔Rosseti 名称匹配 {len(ross_pts)} 个  容量索引 {len(cap_by_name)} 个")

# 每个候选站找最近电网点
ss = np.array([[s["lon"], s["lat"]] for s in sites])
if ross_pts:
    rp = np.array([[p[0], p[1]] for p in ross_pts])
    Dg = np.sqrt(((ss[:, 0:1] - rp[None, :, 0]) * KM_LON) ** 2 +
                 ((ss[:, 1:2] - rp[None, :, 1]) * KM_LAT) ** 2)
    gidx = Dg.argmin(axis=1)
    gdist = Dg.min(axis=1)
else:
    gidx = np.zeros(len(sites), dtype=int)
    gdist = np.zeros(len(sites))

# 按需求密度的得分，排除红站、容量不足的
score = np.zeros(len(sites))
for j in range(len(sites)):
    if not ross_pts:
        score[j] = site_dem[j]
        continue
    g = ross_pts[int(gidx[j])][2]
    if g["status"] == "red":
        continue                                   # ★ 红站排除
    if not g["allowed_MVA"] or g["allowed_MVA"] < 0.5:
        continue                                   # ★ 容量不足排除
    bonus = 1.3 if sites[j]["tier"] == "A" else 1.0
    score[j] = site_dem[j] * bonus

N_STATIONS = (POOL_PRIV + POOL_TAXI) * PORTS_PER_POOL // PORTS_PER_POOL   # = 72

# ★ 修正：贪心最大覆盖（而非简单打分排序）
#   —— 之前的 score=site_dem×bonus 被传统贪心法打败（见审计报告）
#   —— 改为：每步选「边际覆盖最多需求」的站，同时施加电网约束
feasible = np.zeros(len(sites), dtype=bool)
for j in range(len(sites)):
    if not ross_pts:
        feasible[j] = True
        continue
    g = ross_pts[int(gidx[j])][2]
    if g["status"] == "red":
        continue                                    # ★ 红站排除
    if not g["allowed_MVA"] or g["allowed_MVA"] < 0.5:
        continue                                    # ★ 容量不足排除
    feasible[j] = True
print(f"  电网可行候选 {int(feasible.sum())}/{len(sites)}（排除红站+容量不足）")

covered = np.zeros(len(taz_ids), dtype=bool)
taz_dem = np.array([sum(demand[i].values()) for i in taz_ids])
sel = []
for k in range(N_STATIONS):
    d_covered = taz_dem * (~covered)
    gain = np.zeros(len(sites))
    for j in range(len(sites)):
        if not feasible[j] or j in sel:
            continue
        gain[j] = d_covered[Dk[:, j] <= MAX_KM].sum()
    if gain.max() <= 0:
        break
    jb = int(gain.argmax())
    sel.append(jb)
    covered |= (Dk[:, jb] <= MAX_KM)
print(f"  ★ 建成站 {len(sel)}（贪心最大覆盖 + 电网约束）")

# ═══════════ 5b. ★★ 需求守恒分配（P0 修复）═══════════
# 修复 Codex 指出的根本问题：
#   旧版把需求均分给「最近 3 个候选」，选出 72 站后**不回流**
#   → 72 站只承接 9.798% 需求（伪影）
# 新版：把**全部需求**按「最近已选站」重分配（需求守恒）
sel_set = set(sel)
Dk_sel = Dk[:, sel]                      # (n_taz, n_sel)
near_sel = Dk_sel.argmin(axis=1)
near_dist = Dk_sel.min(axis=1)
served_mask = near_dist <= MAX_KM        # 3km 内可达已选站
assign = np.zeros(len(sites))
unserved = 0.0
for i in range(len(taz_ids)):
    if served_mask[i]:
        assign[sel[int(near_sel[i])]] += taz_dem[i]
    else:
        unserved += taz_dem[i]
site_dem = assign
tot_served = site_dem.sum()
print(f"  ★★ 需求守恒分配：")
print(f"     总需求 {taz_dem.sum():.3f} MWh/d")
print(f"     已服务 {tot_served:.3f} MWh/d（{tot_served/taz_dem.sum()*100:.2f}%）")
print(f"     未服务 {unserved:.3f} MWh/d（{unserved/taz_dem.sum()*100:.2f}%）"
      f" ← ★ 诚实暴露")
assert abs(tot_served + unserved - taz_dem.sum()) < 1e-6, "需求不守恒！"

built = []
grid_unmet = 0.0          # ★ 因电网截断而无法满足的需求（MWh/d）
for j in sel:
    g = ross_pts[int(gidx[j])][2] if ross_pts else None
    d = float(site_dem[j])
    # ★★ 定容（闭环修正版）
    #   ① 需求侧：按峰值功率求所需整机数（先不截断，保留 raw）
    #   ② 电网上限：真实可接入容量能撑的整机数（不截 3，保留原值）
    #   ③ 最终：取 min；若被电网截断，超出需求计入「未满足」
    PEAK_SHARE = 0.25                                 # 峰时占日需求比（论文口径，D 级）
    UTIL_TARGET = 0.15                                # 目标利用率 ū（论文口径）
    peak_kw = d * 1000 / 12.0                         # = d×1000×0.25/(24×0.25/2)
    units_demand_raw = max(1, int(math.ceil(peak_kw / (UNIT_KW * UTIL_TARGET))))
    # ★ 同时给出 10% 目标下的台数（与论文能力池 216 同口径，便于对账）
    units_at_10pct = max(1, int(math.ceil(peak_kw / (UNIT_KW * 0.10))))
    # ★ 真实电网上限（不截 3）：每台整机 150kW，pf=0.9 → 0.16667 MVA/台
    need_per_unit_mva = UNIT_KW / 1000 / 0.9          # 0.16667 MVA/台
    grid_units_cap_raw = int(math.floor((g["allowed_MVA"] or 0) / need_per_unit_mva)) if g else 999
    units_final = max(1, min(units_demand_raw, grid_units_cap_raw))
    truncated = units_demand_raw > grid_units_cap_raw
    if truncated:
        # 被电网截断的整机数 × 单机可服务电量 → 未满足需求（近似）
        unmet_units = units_demand_raw - grid_units_cap_raw
        unmet_MWh_d = max(0.0, d * (unmet_units / units_demand_raw))
        grid_unmet += unmet_MWh_d
    built.append({
        "site_uid": sites[j]["site_uid"], "lon": sites[j]["lon"], "lat": sites[j]["lat"],
        "type": sites[j]["type"], "tier": sites[j]["tier"],
        "demand_MWh_d": round(d, 6),
        "units_demand_raw": units_demand_raw,          # ★ 需求侧原始（15% 目标）
        "units_at_10pct": units_at_10pct,              # ★ 10% 目标（对齐论文能力池）
        "grid_units_cap_raw": grid_units_cap_raw,      # ★ 真实电网上限（可审计）
        "units_cap_limited": truncated,                # ★ 是否被电网截断
        "units_150kW": units_final, "dc_ports": units_final * 2,
        "nameplate_kW": units_final * UNIT_KW,
        "grid_ps": g["name"] if g else "",
        "grid_allowed_MVA": g["allowed_MVA"] if g else None,
        "grid_status": g["status"] if g else "",
        "grid_dist_km": round(float(gdist[j]), 4),
    })
tot_units = sum(b["units_150kW"] for b in built)
tot_ports = sum(b["dc_ports"] for b in built)
tot_np = sum(b["nameplate_kW"] for b in built)
print(f"  ★ 内生定容（非硬凑）: 整机 {tot_units}  端口 {tot_ports}  铭牌 {tot_np:,.0f} kW")
print(f"    需求侧原始台数合计: {sum(b['units_demand_raw'] for b in built)}（{UTIL_TARGET*100:.0f}% 目标）")
print(f"    ★ 同口径 10% 目标: {sum(b['units_at_10pct'] for b in built)} 台"
      f"（论文能力池参考 {(POOL_PRIV + POOL_TAXI) * UNIT_PER_POOL} 台）")
n_trunc = sum(1 for b in built if b["units_cap_limited"])
print(f"    ★ 被电网截断的站: {n_trunc}/{len(built)}  "
      f"→ 未满足需求 {grid_unmet:.4f} MWh/d（{grid_unmet/taz_dem.sum()*100:.3f}%）")
print(f"    论文能力池参考值: {(POOL_PRIV + POOL_TAXI) * UNIT_PER_POOL} 台整机")
print(f"  电网状态: {dict(Counter(b['grid_status'] for b in built))}")

# ═══════════ 6. ★ 站点级利用率（需求守恒口径）═══════════
banner("6. ★ 站点级利用率（需求守恒口径）")
for b in built:
    ann = b["demand_MWh_d"] * 1000 * 365
    b["utilization"] = round(ann / (b["nameplate_kW"] * HOURS), 6) if b["nameplate_kW"] else 0.0
utils = [b["utilization"] for b in built]
# ★ 网络利用率：只按**已服务**需求 / 已建铭牌（同口径）
served_kwh = tot_served * 1000 * 365
net_util = served_kwh / (tot_np * HOURS) if tot_np else 0.0
print(f"  ★ 网络利用率（已服务 {tot_served:.2f} MWh/d）：{net_util*100:.2f}%")
print(f"  ★ 若按全部需求 {taz_dem.sum():.2f} MWh/d：{taz_dem.sum()*1000*365/(tot_np*HOURS)*100:.2f}%"
      f"（含 {unserved:.2f} 未服务）")
print(f"  站点利用率: 中位 {np.median(utils)*100:.2f}%  "
      f"最低 {min(utils)*100:.2f}%  最高 {max(utils)*100:.2f}%")
low = sum(1 for u in utils if u < 0.05)
print(f"  低利用站（<5%）: {low}/{len(built)}")

# ═══════════ 7. 输出 ═══════════
banner("7. 输出")
p = RES / f"MOS_deployment_{VERSION}.csv"
with open(p, "w", encoding="utf-8-sig", newline="") as f:
    w = csv.DictWriter(f, fieldnames=list(built[0].keys()))
    w.writeheader(); w.writerows(built)
print(f"  ✅ {p}")

summ = {
    "asof": ASOF, "version": VERSION,
    "input_check": {"private_MWh_d": round(s_priv, 3), "taxi_MWh_d": round(s_taxi, 3),
                    "paper": {"private": D_PRIV, "taxi": D_TAXI}},
    "stations": len(built), "units": tot_units, "ports": tot_ports,
    "nameplate_kW": tot_np, "network_utilization": round(net_util, 6),
    "station_util_median": round(float(np.median(utils)), 6),
    "low_util_stations": low,
    "demand_conservation": {
        "total_MWh_d": round(float(taz_dem.sum()), 6),
        "served_MWh_d": round(float(tot_served), 6),
        "unserved_access_MWh_d": round(float(unserved), 6),   # 3km 内无站
        "unmet_grid_MWh_d": round(float(grid_unmet), 6),      # 电网容量截断
        "served_pct": round(float(tot_served / taz_dem.sum()), 6),
    },
    "capacity": {
        "units_demand_raw": int(sum(b["units_demand_raw"] for b in built)),
        "units_final": int(tot_units),
        "stations_cap_limited": int(sum(1 for b in built if b["units_cap_limited"])),
    },
    "grid": {"ps_count": len(grid), "available_MVA": round(g_avail, 1),
             "green_MVA": round(g_green, 1),
             "status_built": dict(Counter(b["grid_status"] for b in built))},
    "caveats": ["欧氏3km可达性代理（D级，非真实路时）",
                "出租按人口分配（应为公共建筑楼面，D级）",
                "慢充未单独优化",
                "PEAK_SHARE=0.25 与 UTIL_TARGET=0.15 为论文口径引用（需原文核对）"],
}
json.dump(summ, open(RES / f"MOS_run_summary_{VERSION}.json", "w", encoding="utf-8"),
          ensure_ascii=False, indent=2)
print(f"  ✅ {RES / f'MOS_run_summary_{VERSION}.json'}")
