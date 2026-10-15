# -*- coding: utf-8 -*-
"""
MOS_step_D_scenario.py — 多年情景分析（赛题第 5 项）
scenario analysis of network development over several years

输出：2025–2030 三情景（低/基准/高增长）的容量投放、利用率、现金流、回收期
"""
from __future__ import annotations
import csv, json, math, sys
from pathlib import Path
import numpy as np

sys.stdout = open(sys.stdout.fileno(), mode="w", encoding="utf-8", errors="replace", closefd=False)

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
DATA, OUT = ROOT / "01_数据", ROOT / "03_输出"
MINPUT, RES = DATA / "模型输入", OUT / "结果"
V = "v1.0.0"

P = json.load(open(MINPUT / "MOS_params.json", encoding="utf-8"))
E = P["economics"]
D_PRIV, D_TAXI = P["demand"]["private_MWh_d"], P["demand"]["taxi_MWh_d"]
UNIT_NAMEPLATE = P["gun"]["nameplate_per_pool_kW"]        # 450
I_POOL = E["capex_per_pool_RUB"]                          # 18,000,000
F_POOL = E["fixed_per_pool_RUB_y"]                        # 900,000
SELL, BUY, ETA, AUX = E["sell_RUB_kWh"], E["buy_RUB_kWh"], P["gun"]["eta"], E["aux_kW"]
H = E["hours_y"]
POOL_MAX = P["pools"]["total"]                            # 72
YEARS = [2025, 2026, 2027, 2028, 2029, 2030]

print("=" * 80)
print("  D. 多年情景分析（赛题第 5 项）")
print("=" * 80)
print(f"  终极容量 {POOL_MAX} 池 = {POOL_MAX*6} 端口 = {POOL_MAX*3} 台整机 = "
      f"{POOL_MAX*UNIT_NAMEPLATE/1000:.1f} MW")
print(f"  2025 需求 私家 {D_PRIV} + 出租 {D_TAXI} = {D_PRIV+D_TAXI:.3f} MWh/d")


def demand_at(y, g):
    return D_PRIV * (1 + g) ** (y - 2025) + D_TAXI


def pools_needed(dm, target_util=0.10):
    """按目标利用率反推池数；★ 上限为论文能力池 72"""
    ann = dm * 1000 * 365
    per_pool = UNIT_NAMEPLATE * H * target_util
    return max(1, min(int(math.ceil(ann / per_pool)), POOL_MAX))


# ★ 分期策略：按「目标利用率 15%」投放（而非 10%），留出增长余量
PHASED_UTIL = 0.15


def pools_phased(dm, target_util=PHASED_UTIL):
    ann = dm * 1000 * 365
    per_pool = UNIT_NAMEPLATE * H * target_util
    return max(1, min(int(math.ceil(ann / per_pool)), POOL_MAX))


def cashflow(dm, n_pool):
    ann = dm * 1000 * 365
    rev = SELL * ann
    cost = BUY * (ann / ETA + AUX * H * n_pool)
    return rev - cost - F_POOL * n_pool


rows = []
for gname, g in [("低增长", P["growth"]["low"]),
                 ("基准", P["growth"]["base"]),
                 ("高增长", P["growth"]["high"])]:
    print(f"\n  ── 情景：{gname}（{g*100:.0f}%/年）──")
    print(f"  {'年':>5s} {'需求MWh/d':>10s} {'池':>4s} {'端口':>5s} {'整机':>5s} "
          f"{'利用率':>8s} {'投资(MRUB)':>11s} {'年CF(MRUB)':>11s} {'回收期':>7s}")
    cum_inv_cap = 0
    for y in YEARS:
        dm = demand_at(y, g)
        n = pools_needed(dm, 0.10)
        # ★ 分期：容量只增不减（monotone）
        n = max(n, cum_inv_cap)
        cum_inv_cap = n
        inv = n * I_POOL
        cf = cashflow(dm, n)
        util = dm * 1000 * 365 / (n * UNIT_NAMEPLATE * H)
        pb = inv / cf if cf > 0 else float("nan")
        print(f"  {y:>5d} {dm:>10.2f} {n:>4d} {n*6:>5d} {n*3:>5d} {util*100:>7.2f}% "
              f"{inv/1e6:>11.1f} {cf/1e6:>11.1f} {pb:>6.2f}y")
        rows.append({"scenario": gname, "growth": g, "year": y,
                     "demand_MWh_d": round(dm, 3), "pools": n, "ports": n*6,
                     "units": n*3, "utilization": round(util, 6),
                     "capex_MRUB": round(inv/1e6, 2), "cf_MRUB_y": round(cf/1e6, 3),
                     "payback_y": round(pb, 3) if cf > 0 else None})

# ★ 与「一次建满」对比
print()
print("=" * 80)
print("  ★ 关键对比：一次建满 72 池 vs 按需分期")
print("=" * 80)
dm25 = D_PRIV + D_TAXI
cf72 = cashflow(dm25, POOL_MAX)
inv72 = POOL_MAX * I_POOL
# ★ 分期：首期按 15% 目标利用率投放（留增长余量）
n25 = pools_phased(dm25)
cf_ph = cashflow(dm25, n25)
inv_ph = n25 * I_POOL
print(f"  一次建满 72 池（利用 10% 口径）:  投资 {inv72/1e6:.0f} MRUB  "
      f"利用率 {dm25*1000*365/(POOL_MAX*UNIT_NAMEPLATE*H)*100:.2f}%  "
      f"回收 {inv72/cf72:.2f}y")
print(f"  ★ 分期首期 {n25} 池（目标利用 {PHASED_UTIL*100:.0f}%）: 投资 {inv_ph/1e6:.0f} MRUB  "
      f"利用率 {dm25*1000*365/(n25*UNIT_NAMEPLATE*H)*100:.2f}%  "
      f"回收 {inv_ph/cf_ph:.2f}y")
print(f"  ★ 分期首期投资只有建满的 {inv_ph/inv72*100:.1f}%，"
      f"回收期 {inv_ph/cf_ph:.2f}y vs {inv72/cf72:.2f}y")

p = RES / f"MOS_multiyear_scenario_{V}.csv"
with open(p, "w", encoding="utf-8-sig", newline="") as f:
    w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
    w.writeheader(); w.writerows(rows)
print(f"\n  ✅ {p}（{len(rows)} 行）")
json.dump({"asof": "20261014", "version": V,
           "full_build": {"pools": POOL_MAX, "capex_MRUB": round(inv72/1e6, 1),
                          "payback_y": round(inv72/cf72, 3),
                          "util": round(dm25*1000*365/(POOL_MAX*UNIT_NAMEPLATE*H), 4)},
           "phased_2025": {"pools": n25, "capex_MRUB": round(inv_ph/1e6, 1),
                           "payback_y": round(inv_ph/cf_ph, 3),
                           "util": round(dm25*1000*365/(n25*UNIT_NAMEPLATE*H), 4)}},
          open(RES / f"MOS_multiyear_summary_{V}.json", "w", encoding="utf-8"),
          ensure_ascii=False, indent=2)
print(f"  ✅ {RES / f'MOS_multiyear_summary_{V}.json'}")
