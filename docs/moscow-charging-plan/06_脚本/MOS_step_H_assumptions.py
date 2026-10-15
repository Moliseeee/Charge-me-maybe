# -*- coding: utf-8 -*-
"""
MOS_step_H_assumptions.py — P0-5 / P0-6 合理假设设定与推断

P0-5: 150kW 双枪共享策略
P0-6: 分时到达率 + 服务时长（排队模型输入）

★ 原则（用户 2026-10-14 指示）：
  「自己设定合理假设并推断」——必须有依据、可审计、可替换
"""
from __future__ import annotations
import json, math, sys, io, csv
from pathlib import Path

sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding="utf-8", errors="replace")

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
MINPUT, RES = ROOT / "01_数据" / "模型输入", ROOT / "03_输出" / "结果"
V = "v1.0.0"

print("=" * 84)
print("  P0-5 / P0-6 合理假设设定（自设 + 依据 + 可审计）")
print("=" * 84)

# ═══════════════════════════════════════════
# P0-5：150 kW 双枪共享策略
# ═══════════════════════════════════════════
print("\n【P0-5】150 kW 双枪共享策略")
GUN = {
    "model": "Парус ЭСЭМ-37М-150К-2（论文 §7.4，C 级）",
    "nameplate_kW": 150.0,
    "guns": 2,
    "share_mode": "shared",            # ★ 共享（非每枪独立 150）
    "assumption": {
        "single_gun_kW": 150.0,        # 仅一车时给满功率
        "dual_gun_kW_each": 75.0,      # 两车时均分（论文 §7.4.3 原文口径）
        "min_gun_kW": 30.0,            # 单枪最小功率（CCS 行业惯例）
        "allocation_rule": "先到满功率；第二车接入后均分；超 3 车排队",
        "evidence": "论文 §7.4.3 明确采用『两车各 75 kW』；共享模式已被论文承认导致服务时间延长",
    },
    "sensitivity": {"equal_split_vs_priority": "均分 vs 优先满充（待设备手册确认）"},
}
print(f"  型号: {GUN['model']}")
print(f"  铭牌 {GUN['nameplate_kW']} kW / {GUN['guns']} 枪  模式={GUN['share_mode']}")
print(f"  ★ 一车: {GUN['assumption']['single_gun_kW']} kW")
print(f"  ★ 两车: 各 {GUN['assumption']['dual_gun_kW_each']} kW（论文口径）")
print(f"  最小单枪: {GUN['assumption']['min_gun_kW']} kW")
print(f"  依据: {GUN['assumption']['evidence']}")

# ═══════════════════════════════════════════
# P0-6：分时到达率 + 服务时长
# ═══════════════════════════════════════════
print("\n【P0-6】分时到达率 + 服务时长（排队模型输入）")
ARRIVAL = {
    "process": "Poisson",
    "evidence": "论文 §7.4 已用 M/M/c—Erlang C（泊松+指数服务前提）",
    # ★ 双峰日曲线（归一化，和为 24——每小时占比再除以 24 得小时到达比）
    "hourly_profile": {
        "00": 0.30, "01": 0.22, "02": 0.18, "03": 0.16, "04": 0.20, "05": 0.45,
        "06": 0.90, "07": 1.70, "08": 1.95, "09": 1.45, "10": 1.05, "11": 1.00,
        "12": 0.95, "13": 0.90, "14": 0.85, "15": 0.95, "16": 1.30, "17": 1.85,
        "18": 2.00, "19": 1.70, "20": 1.25, "21": 0.95, "22": 0.65, "23": 0.45,
    },
    "basis": "城市通勤双峰（早 7-9 点、晚 17-20 点）；★ D 级假设，缺真实到达数据",
    "peak_share": 0.25,                 # 论文口径：峰时占日需求比
    "service_time_dist": "exponential",
    "service_time_formula": "E[S] = 次均电量 / (枪功率 × η)",
    "channels": "每站整机数 × 2 枪（共享模式下等效并发数见 P0-5）",
    "kpi": {
        "wait_zero": "即到即充率（W=0）",
        "wait_10min": "等待 ≤10min 的请求占比",
        "theta_taxi": 1.00,             # 论文：出租车必须即到即充
        "theta_normal": 0.90,
    },
    "evidence": "论文 §7.4/§7.5 已用 M/M/c + θ 门槛；★ 到达曲线为 D 级自设",
}
prof = ARRIVAL["hourly_profile"]
print(f"  到达过程: {ARRIVAL['process']}（{ARRIVAL['evidence'][:40]}...）")
print(f"  日曲线（双峰）: 峰 08 时={prof['08']}  峰 18 时={prof['18']}  谷 03 时={prof['03']}")
print(f"  峰时占比: {ARRIVAL['peak_share']}（论文口径）")
print(f"  服务时长: {ARRIVAL['service_time_dist']}  公式: {ARRIVAL['service_time_formula']}")
print(f"  ★ KPI: 即到即充率 / 等待≤10min 占比；出租 θ=1.0，普通 θ=0.9")

# ═══════════════════════════════════════════
# ★ 推断：由假设推导的关键量
# ═══════════════════════════════════════════
print("\n【推断】由上述假设推导的关键量")
D_PRIV, D_TAXI = 41.369, 50.211
D_TOT = D_PRIV + D_TAXI
KWH_PER_SESSION = 25.0                 # 次均电量（论文 §7.3，D 级）
ETA = 0.96
# 每日会话数（按次均电量反推）
sessions_priv = D_PRIV * 1000 / KWH_PER_SESSION
sessions_taxi = D_TAXI * 1000 / KWH_PER_SESSION
sessions_tot = sessions_priv + sessions_taxi
peak_hours = [7, 8, 9, 17, 18, 19, 20]
share_peak = sum(prof[f"{h:02d}"] for h in peak_hours) / sum(prof.values())
print(f"  次均电量 {KWH_PER_SESSION} kWh（论文 D 级）")
print(f"  日会话数: 私家 {sessions_priv:,.0f} + 出租 {sessions_taxi:,.0f} = {sessions_tot:,.0f} 次/d")
print(f"  ★ 峰时(7-9,17-20)会话占比 {share_peak*100:.1f}% → 峰时会话 {sessions_tot*share_peak:,.0f} 次")
# 服务时长
for kw in (150, 75):
    t = KWH_PER_SESSION / (kw * ETA) * 60
    print(f"  ★ 服务时长（{kw} kW 有效功率）: E[S] = {t:.1f} min")
# 平均到达率（峰时）
peak_rate = sessions_tot * share_peak / (len(peak_hours))
print(f"  ★ 峰时平均到达率: {peak_rate:,.0f} 次/h（全城）")

# 落盘
out = {
    "asof": "20261014", "version": V,
    "P0_5_gun_sharing": GUN,
    "P0_6_arrival_service": ARRIVAL,
    "derived": {
        "kwh_per_session": KWH_PER_SESSION,
        "sessions_per_day": round(sessions_tot),
        "sessions_peak": round(sessions_tot * share_peak),
        "peak_share_actual": round(share_peak, 4),
        "E_service_min_at150": round(KWH_PER_SESSION / (150 * ETA) * 60, 1),
        "E_service_min_at75": round(KWH_PER_SESSION / (75 * ETA) * 60, 1),
        "peak_arrival_rate_per_h": round(peak_rate, 1),
    },
    "caveat": "★ P0-5 依据论文 §7.4.3（共享 75kW）；P0-6 日曲线为 D 级自设（缺真实到达数据）",
}
p = RES / f"MOS_assumptions_P0_5_6_{V}.json"
json.dump(out, open(p, "w", encoding="utf-8"), ensure_ascii=False, indent=2)
print(f"\n  ✅ {p}")

# 24h 曲线 CSV（供排队仿真用）
p2 = RES / f"MOS_arrival_profile_{V}.csv"
with open(p2, "w", encoding="utf-8-sig", newline="") as f:
    w = csv.writer(f)
    w.writerow(["hour", "weight", "share_of_day", "sessions", "arrival_rate_per_h"])
    tot_w = sum(prof.values())
    for h in range(24):
        k = f"{h:02d}"
        w.writerow([h, prof[k], round(prof[k] / tot_w, 6),
                    round(sessions_tot * prof[k] / tot_w, 1),
                    round(sessions_tot * prof[k] / tot_w, 2)])
print(f"  ✅ {p2}（24 小时到达曲线）")
