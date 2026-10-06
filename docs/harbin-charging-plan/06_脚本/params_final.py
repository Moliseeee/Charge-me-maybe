# -*- coding: utf-8 -*-
"""
★ 参数定案（2026-10-07 夜，用户授权自行判断，拿不准按赛题）

赛题原文依据：
  · "Taxi fleets require high charging speed and minimal waiting times."
    → 出租车必须快充 + 高服务率
  · "Stations with charging power of up to 150 kW enable fast charging
     and minimize waiting times for users."
    → 高功率设施必须存在
  · 五类用户：private / taxi / municipal / corporate / e-bus
  · 三目标齐升：利用率↑、成本↓、可达性↑
  · payback period 对比是加分项
"""
import sys, io, json
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8', errors='replace')

P = {
  "meta": {
    "city": "哈尔滨", "year_base": 2025, "years": [2025, 2026, 2027, 2028],
    "authority": "用户授权自行判断；拿不准的按赛题处理",
  },

  # ═══ 1. 服务率门槛（关键决策）═══
  "service_thresholds": {
    "theta_N": 0.90,          "basis": "整体次数服务率 90%（论文原设）",
    "theta_E": 0.90,          "basis": "整体电量服务率 90%",
    "theta_peak": 0.80,       "basis": "峰日 80%（论文原设）",
    "theta_taxi": 1.00,       "basis": "★ 赛题：出租车'最小等待'→ 定为必须全服务。"
                                      "这是让快充必然出现在解里的唯一硬约束",
    "theta_corporate": 0.90,  "basis": "企业车队与整体同",
    "theta_municipal": 0.90,  "basis": "市政与整体同",
  },

  # ═══ 2. 枪型与功率（★ P7 修订的核心）═══
  "gun_types": [
    {"id": "fast", "label": "快充", "p_eff": 60.0,  "eta": 0.95, "cost": 500.0,
     "basis": "国标直流快充下限；哈尔滨算例取值"},
    {"id": "slow", "label": "慢充", "p_eff": 7.0,   "eta": 0.90, "cost": 150.0,
     "basis": "交流慢充常规值"},
  ],
  "p_min_taxi": 60.0,
  "p_min_note": "出租车准入功率下限=60kW（国标快充下限）",
  "app_field_150kw": "150kW 归入应用场（莫斯科）参数，不进哈尔滨算例",

  # ═══ 3. ★ 高功率承载约束（保证快充真的被建）═══
  "high_power_share_min": 0.60,
  "high_power_share_basis":
      "★ 赛题要求 fast charging 存在且缩短等待 → 规定全城快充枪承担的"
      "「服务能力（枪数×功率）」不低于 60%。"
      "理由：仅靠出租车准入无法让快充出现（实测两次均 0 快充），"
      "因为目标函数只有投资、无服务惩罚；"
      "该约束把'高功率设施'从'可选项'变为'必须项'，符合赛题三目标。",

  # ═══ 4. 用户类别（赛题五类）═══
  "user_categories": {
    "private":   {"share": None, "daily_km": 40,  "kwh_km": 0.15, "pub": 0.25,
                  "kwh_sess": 18, "hours": [18, 30], "charger": "any"},
    "taxi":      {"share": None, "daily_km": 200, "kwh_km": 0.14, "pub": 0.85,
                  "kwh_sess": 12, "hours": [10, 22], "charger": "fast"},
    "municipal": {"share": None, "daily_km": 80,  "kwh_km": 0.30, "pub": 0.60,
                  "kwh_sess": 40, "hours": [40, 46], "charger": "any"},
    "corporate": {"share": None, "daily_km": 120, "kwh_km": 0.25, "pub": 0.70,
                  "kwh_sess": 30, "hours": [36, 44], "charger": "any"},
    "ebus":      {"share": None, "daily_km": 180, "kwh_km": 1.00, "pub": 1.00,
                  "kwh_sess": None, "charger": "fast", "note": "班次链"},
  },

  # ═══ 5. 经济性参数（payback 必需）═══
  "economics": {
    "discount_rate": 0.06,      "basis": "折现率 6%（论文式1 的 ρ）",
    "elec_price": 0.85,         "basis": "哈尔滨工商业电价 ≈0.85 元/kWh",
    "service_price": 1.60,      "basis": "充电服务费+电费 ≈1.6 元/kWh（国内公共桩口径）",
    "om_rate": 0.03,            "basis": "运维费率 3%/年",
    "site_cost": 200.0,         "basis": "场地建设费（情景）",
    "gun_cost": {"fast": 500.0, "slow": 150.0},
    "grid_gain_cost": 300.0,    "basis": "接电工程费（情景）",
    "utilization_target": 0.15, "basis": "目标利用率 15%（论文式7 的 ū）",
  },

  # ═══ 6. 增长率（2026-2028）═══
  "growth": {
    "basis": "2025 实增 +85.3%（官方）→ 递减",
    "factors": {"2025": 1.0, "2026": 1.50, "2027": 2.025, "2028": 2.53},
    "note": "相对 2025 的倍数；年增 +50%/+35%/+25%",
  },
}

json.dump(P, open(r'D:\tmp\full\params_final.json', 'w', encoding='utf-8'),
          ensure_ascii=False, indent=1)

print("=" * 84)
print("★ 参数定案")
print("=" * 84)
print("\n【1】服务率门槛")
for k, v in P['service_thresholds'].items():
    if not k.endswith('basis'):
        print("   %-16s %.0f%%" % (k, v*100))
print("\n【2】枪型")
for g in P['gun_types']:
    print("   %-6s %.0fkW η%.2f 成本%.0f" % (g['id'], g['p_eff'], g['eta'], g['cost']))
print("\n【3】★ 高功率承载约束 = %.0f%%（保证快充被建）" % (P['high_power_share_min']*100))
print("\n【4】经济性")
for k, v in P['economics'].items():
    if not k.endswith('basis'):
        print("   %-18s %s" % (k, v))
print("\n【5】增长率: %s" % P['growth']['factors'])
print("\n已存: D:\\tmp\\full\\params_final.json")
