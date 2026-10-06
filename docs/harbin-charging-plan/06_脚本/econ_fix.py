# -*- coding: utf-8 -*-
"""
经济性修正：投资成本改为真实货币（元），与收益同口径
依据：国内公共快充站实际造价口径
  · 直流快充桩（60-120kW）：约 3~6 万元/把
  · 场地建设+配电：约 20~50 万元/站
  · 接电工程：约 10~30 万元/站（视容量）
"""
import sys, io, json
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8', errors='replace')

OUT = r'D:\tmp\full'

# ── 真实货币口径（元）──
COST = {
    "gun_fast": 45000,      # 60kW 直流快充桩 4.5 万元/把
    "gun_slow": 6000,       # 7kW 交流桩 0.6 万元/把
    "site_fixed": 300000,   # 单站场地+土建+雨棚 30 万元（按站摊）
    "grid_per_kw": 400,     # 接电工程 400 元/kW
    "om_rate": 0.03,        # 运维 3%/年
    "elec_price": 0.65,     # 工商业电价 元/kWh
    "service_price": 1.30,  # 充电服务费+电费综合 元/kWh
    "discount": 0.06,
}
print("=" * 80)
print("★ 经济性（真实货币口径）")
print("=" * 80)
for k, v in COST.items():
    print("   %-16s %s" % (k, v))

# 单站（按 10 把快充枪/站）
GUNS_PER_SITE = 10
site_kw = GUNS_PER_SITE * 60 / 0.95
site_capex = (COST['gun_fast']*GUNS_PER_SITE + COST['site_fixed']
              + COST['grid_per_kw']*site_kw)
print("\n单站（%.0f 把 60kW 快充）:" % GUNS_PER_SITE)
print("   枪投资   %.0f 万元" % (COST['gun_fast']*GUNS_PER_SITE/10000))
print("   场地固定 %.0f 万元" % (COST['site_fixed']/10000))
print("   接电工程 %.0f 万元（%.0f kW × %.0f 元/kW）"
      % (COST['grid_per_kw']*site_kw/10000, site_kw, COST['grid_per_kw']))
print("   合计     %.0f 万元" % (site_capex/10000))

margin = COST['service_price'] - COST['elec_price']
GUN_DAY = 60*12
print("\n单位毛利 = %.2f - %.2f = %.2f 元/kWh" % (
    COST['service_price'], COST['elec_price'], margin))

print("\n%-10s %14s %14s %14s %12s" % ("利用率", "站年收入", "站年毛利", "扣运维", "payback(年)"))
rows = []
for u in [0.05, 0.08, 0.10, 0.15, 0.20, 0.25]:
    kwh = GUNS_PER_SITE*GUN_DAY*365*u
    rev = kwh * COST['service_price']
    gross = kwh * margin
    net = gross - site_capex*COST['om_rate']
    pb = site_capex/net if net > 0 else float('inf')
    rows.append({"util": u, "kwh": kwh, "revenue": rev, "gross": gross,
                 "net": net, "payback": pb})
    print("%-10s %14.0f %14.0f %14.0f %12.1f" % (
        "%.0f%%" % (u*100), rev/10000, gross/10000, net/10000, pb))
print("（金额单位：万元）")

# 盈亏平衡利用率
be_u = site_capex*COST['om_rate'] / (GUNS_PER_SITE*GUN_DAY*365*margin)
print("\n★ 盈亏平衡利用率 = %.2f%%（低于此值运维都覆盖不了）" % (be_u*100))

# 全城 payback（用基年需求折算）
C = json.load(open(OUT + r'\city_case.json', encoding='utf-8'))
base_sess = sum(r[3] for r in [tuple(x) for x in C['reqs']])
base_kwh = base_sess * 18
need_guns = base_kwh / GUN_DAY
city_capex = need_guns*COST['gun_fast'] + (need_guns/GUNS_PER_SITE)*(
    COST['site_fixed'] + COST['grid_per_kw']*site_kw/GUNS_PER_SITE*GUNS_PER_SITE)
# 简化：按枪摊
city_capex = need_guns * (COST['gun_fast'] +
                          (COST['site_fixed']+COST['grid_per_kw']*site_kw)/GUNS_PER_SITE)
print("\n" + "=" * 80)
print("★ 全城（基年 2025）")
print("=" * 80)
print("   需求 %.0f kWh/日 → 需快充枪 %.0f 把" % (base_kwh, need_guns))
print("   估算总投资 %.0f 万元" % (city_capex/10000))
print("   每把枪等效投资 %.0f 万元" % (city_capex/need_guns/10000))

out = {"cost_params": COST, "site": {"guns_per_site": GUNS_PER_SITE,
        "kw": site_kw, "capex": site_capex},
       "margin": margin, "breakeven_util": be_u, "util_table": rows,
       "city": {"base_kwh": base_kwh, "need_guns": need_guns, "capex": city_capex}}
json.dump(out, open(OUT + r'\economics_v2.json', 'w', encoding='utf-8'),
          ensure_ascii=False, indent=1)
print("\n已存:", OUT + r'\economics_v2.json')
