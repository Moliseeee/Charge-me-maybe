# -*- coding: utf-8 -*-
"""
★ 全城算例（3,450 小区）—— 论文 §8.3 两级降维
降维1：可达边预筛（每小区只连最近 K_j 个站）
降维2：批次聚合（同小区×类别×时段聚合）
目标：可解 + 出快充枪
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
from scipy.spatial import cKDTree

OUT = r'D:\tmp\full'
D = json.load(open(OUT + r'\scene_full.json', encoding='utf-8'))
DM = json.load(open(OUT + r'\demand_5cat.json', encoding='utf-8'))
TR = json.load(open(OUT + r'\travel_real.json', encoding='utf-8'))
zones, parks = D['zones'], D['parking']

MAX_MIN = 18.0
K_NEAR = 3                     # ★ 降维1：每小区最多连 K_NEAR 个站

# 可达表（真实行车时间）
reach_all = defaultdict(list)
for k, v in TR.items():
    a, b = k.split(':')
    if v['minutes'] <= MAX_MIN:
        reach_all[int(a)].append((int(b), v['minutes']))

# 每小区取最近 K_NEAR
reach = {}
for zi, lst in reach_all.items():
    reach[zi] = sorted(lst, key=lambda x: x[1])[:K_NEAR]

used_sites = sorted({s for v in reach.values() for s, _ in v})
print("★ 全城降维结果:")
print("   可达小区 %d / %d" % (len(reach), len(zones)))
print("   涉及候选站 %d / %d（K_NEAR=%d）" % (len(used_sites), len(parks), K_NEAR))

# 需求（全部小区）
dem = DM['demand']
print("   需求记录 %d 条" % len(dem))

# 批次聚合（降维2）：同 小区×类别×时段 合并（原本已是），
# 再把「同小区×同类别的相邻时段」聚合到 4 小时档 → 降低时段维
HOUR_BIN = 4
agg = defaultdict(float)
for d in dem:
    zi = int(d['taz_id'])
    if zi not in reach:
        continue
    hb = d['hour'] // HOUR_BIN
    agg[(zi, d['g'], hb)] += d['count']
print("   ★ 聚合后批次: %d（原 %d，降 %.0f%%）"
      % (len(agg), len(dem), 100*(1-len(agg)/len(dem))))

reqs = [(zi, g, hb, c) for (zi, g, hb), c in agg.items() if c > 1e-6]
print("   有效批次 %d" % len(reqs))

# 规模估算
NJ = len(used_sites); NK = 2
arcs = sum(len(reach[zi]) * NK for zi, g, hb, c in reqs)
print("\n★ 规模估算:")
print("   x 变量 ≈ %s" % f"{arcs:,}")
print("   站点建设变量 ≈ %s" % f"{NJ*4:,}")

json.dump({"reach": {str(k): v for k, v in reach.items()},
           "used_sites": used_sites,
           "reqs": [[zi, g, hb, c] for zi, g, hb, c in reqs],
           "n_arcs_est": arcs, "K_NEAR": K_NEAR, "HOUR_BIN": HOUR_BIN},
          open(OUT + r'\city_case.json', 'w', encoding='utf-8'),
          ensure_ascii=False)
print("\n已存:", OUT + r'\city_case.json')
