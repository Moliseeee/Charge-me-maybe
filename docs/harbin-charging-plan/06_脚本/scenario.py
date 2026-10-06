# -*- coding: utf-8 -*-
"""
多年情景（2025-2028）+ 分期建设（论文式1 的情景树 + 式(ex:cashflow)-(ex:NPV) 经济性）
用全城解作为基年方案，按增长倍数逐年推需求，形成分期方案
"""
import sys, io, json
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8', errors='replace')

OUT = r'D:\tmp\full'
P = json.load(open(OUT + r'\params_final.json', encoding='utf-8'))
C = json.load(open(OUT + r'\city_case.json', encoding='utf-8'))
GR = P['growth']['factors']
EC = P['economics']

reqs = [tuple(r) for r in C['reqs']]
base_sess = sum(r[3] for r in reqs)
print("基年(2025) 公共请求 %.0f 次/日" % base_sess)

print("\n" + "=" * 78)
print("一、需求增长情景（论文式(ex:growth)）")
print("=" * 78)
print("%-8s %10s %14s %14s %14s" % ("年份", "倍数", "EV保有量", "公共请求/日", "公共电量/日"))
EV0 = 186000
rows = []
for y in [2025, 2026, 2027, 2028]:
    f = GR[str(y)]
    ev = EV0 * f
    sess = base_sess * f
    kwh = sess * 18.0
    rows.append((y, f, ev, sess, kwh))
    print("%-8d %9.2fx %14s %14.0f %14.0f" % (y, f, f"{ev:,.0f}", sess, kwh))

print("\n" + "=" * 78)
print("二、能力需求推算（论文式(ex:gunhours)-(ex:cityScale)）")
print("=" * 78)
GUN_DAY_OUT = 60.0 * 12          # 快充枪日输出能力 kWh（12h 可用）
print("单把快充枪日输出能力 = %.0f kW × 12h = %.0f kWh" % (60.0, GUN_DAY_OUT))
print()
print("%-8s %14s %14s %16s" % ("年份", "日电量kWh", "需枪数(理论)", "相对基年新增"))
need = {}
for y, f, ev, sess, kwh in rows:
    guns = kwh / GUN_DAY_OUT
    need[y] = guns
    print("%-8d %14.0f %14.0f %16s" % (y, kwh, guns,
          f"+{guns-need[2025]:,.0f}" if y > 2025 else "—"))

print("\n" + "=" * 78)
print("三、分期建设节奏（★ 每年建多少）")
print("=" * 78)
print("思路：能力按年需求配置；考虑工期领先（论文式 ex:inventory），提前一年开工")
prev = need[2025]
plan = []
for y in [2026, 2027, 2028]:
    inc = need[y] - prev
    plan.append({"year": y, "new_guns": inc,
                 "open_year": y-1,
                 "basis": "为满足 %d 年需求，%d 年开工" % (y, y-1)})
    print("  %d 年：新增 %.0f 把（须于 %d 年开工）" % (y, inc, y-1))
    prev = need[y]

print("\n" + "=" * 78)
print("四、经济性评价（论文式 ex:cashflow - ex:NPV）：payback 计算")
print("=" * 78)
# 单站经济性
CAPEX_PER_GUN = EC['gun_cost']['fast'] + EC['grid_gain_cost']/20 + EC['site_cost']/20
print("单把快充枪等效投资 ≈ %.0f（含枪%.0f + 分摊接电%.0f + 分摊场地%.0f）"
      % (CAPEX_PER_GUN, EC['gun_cost']['fast'], EC['grid_gain_cost']/20, EC['site_cost']/20))

margin = EC['service_price'] - EC['elec_price']
print("单位毛利 = 服务价 %.2f - 电价 %.2f = %.2f 元/kWh" % (
    EC['service_price'], EC['elec_price'], margin))
print()
print("%-8s %10s %14s %14s %12s" % ("利用率", "年输出kWh", "年毛利元", "运维后净额", "payback年"))
for u in [0.05, 0.10, 0.15, 0.20, 0.30]:
    yr_kwh = GUN_DAY_OUT * 365 * u
    gross = yr_kwh * margin
    net = gross - CAPEX_PER_GUN * EC['om_rate']
    pb = CAPEX_PER_GUN / net if net > 0 else float('inf')
    print("%-8s %10.0f%% %14.0f %14.0f %12.0f %10.1f" % (
        "", u*100, yr_kwh, gross, net, pb))

print("\n★ 目标利用率 %.0f%% 时 payback ≈ %.1f 年"
      % (EC['utilization_target']*100,
         CAPEX_PER_GUN / (GUN_DAY_OUT*365*EC['utilization_target']*margin
                          - CAPEX_PER_GUN*EC['om_rate'])))

out = {"demand_scenario": [{"year": y, "factor": f, "ev": ev, "sessions": s, "kwh": k}
                           for y, f, ev, s, k in rows],
       "gun_need": {str(y): v for y, v in need.items()},
       "staging_plan": plan,
       "economics": {"capex_per_gun": CAPEX_PER_GUN, "margin": margin,
                     "payback_at_target": CAPEX_PER_GUN /
                     (GUN_DAY_OUT*365*EC['utilization_target']*margin - CAPEX_PER_GUN*EC['om_rate'])}}
json.dump(out, open(OUT + r'\scenario_economics.json', 'w', encoding='utf-8'),
          ensure_ascii=False, indent=1)
print("\n已存:", OUT + r'\scenario_economics.json')
