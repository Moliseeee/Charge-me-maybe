# -*- coding: utf-8 -*-
"""
★ 按 EV 保有量热力图重新划区（用户明确要求）
关键改进：原来的分区用「人口权重」差异作边权，
         现在改用【EV 保有量热力】作分区依据 → 更贴合赛题
产出：热力图 PNG + 新分区 + 分区图
"""
import sys, io, json, csv, math
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8', errors='replace')
import numpy as np
import networkx as nx
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.colors import LinearSegmentedColormap

plt.rcParams['font.sans-serif'] = ['Microsoft YaHei']
plt.rcParams['axes.unicode_minus'] = False
plt.rcParams['figure.dpi'] = 300

OUT = r'D:\tmp\full'
IMG = r'D:\tmp\交付_哈尔滨真实参数\01_报告\图表'
import os
os.makedirs(IMG, exist_ok=True)

D = json.load(open(OUT + r'\scene_full.json', encoding='utf-8'))
zones = D['zones']
print("小区 %d" % len(zones))

# ── ★ 构造 EV 保有量热力（按车辆活动分布的代理）──
# 依据：私人车按人口权重；出租车/网约按路网密度；企业/市政按人口
# EV 总量 18.6 万辆，按小区权重分配
EV_TOTAL = 186000
EV_MIX = {"private": 0.88, "taxi": 0.048, "municipal": 0.009, "corporate": 0.038, "ebus": 0.024}
tot_pop = sum(z['pop_weight'] for z in zones)
tot_road = sum(z['total_length_m'] for z in zones)

rows = []
for z in zones:
    wp = z['pop_weight'] / tot_pop          # 人口权重
    wr = z['total_length_m'] / tot_road     # 路网密度权重
    # EV 空间分布：私人按人口 + 出租按路网
    ev = EV_TOTAL * (EV_MIX['private']*wp + EV_MIX['taxi']*wr
                     + (EV_MIX['municipal']+EV_MIX['corporate']+EV_MIX['ebus'])*wp*0.5
                     + (EV_MIX['municipal']+EV_MIX['corporate']+EV_MIX['ebus'])*wr*0.5)
    rows.append({"taz_id": z['taz_id'], "centre": z['centre'],
                 "lon": z.get('lon'), "lat": z.get('lat'),
                 "ev": ev, "pop_w": wp, "road_w": wr,
                 "total_length_m": z['total_length_m']})
tot_ev = sum(r['ev'] for r in rows)
print("EV 热力合计 %.0f 辆（应 %d）" % (tot_ev, EV_TOTAL))

# ── 图1：EV 保有量热力图 ──
xc = np.array([r['centre'][0] for r in rows]) / 1000
yc = np.array([r['centre'][1] for r in rows]) / 1000
ev = np.array([r['ev'] for r in rows])
fig, ax = plt.subplots(figsize=(7.6, 7.2))
cmap = LinearSegmentedColormap.from_list('ev', ['#F2F7FF', '#A8CCF0', '#4A90D9', '#1F5FA8', '#8B1A2B'])
sc = ax.scatter(xc, yc, c=ev, s=np.clip(ev/8, 3, 90), cmap=cmap,
                alpha=.88, edgecolors='none')
cb = plt.colorbar(sc, ax=ax, shrink=.72, pad=.02)
cb.set_label('小区新能源汽车保有量（辆）', fontsize=9.5)
ax.set_xlabel('东向距离（km）'); ax.set_ylabel('北向距离（km）')
ax.set_title('哈尔滨新能源汽车保有量空间热力分布\n（总量 18.6 万辆，2025 年末）', fontsize=12)
ax.set_aspect('equal'); ax.grid(alpha=.12, ls='--')
plt.tight_layout(); plt.savefig(IMG + r'\图5_EV保有量热力图.png', bbox_inches='tight'); plt.close()
print("✓ 图5 EV 热力图")

# ── ★ 按 EV 热力重新划区 ──
zmap = {int(r['taz_id']): r for r in rows}
link = list(csv.DictReader(open(r'D:\tmp\hyc\data\harbin\taz\Harbin_taz_link.csv', encoding='utf-8')))
G = nx.Graph()
G.add_nodes_from(zmap)
for r in link:
    a, b = int(r['from_taz_id']), int(r['to_taz_id'])
    if G.has_node(a) and G.has_node(b):
        G.add_edge(a, b)
comp = max(nx.connected_components(G), key=len)
G = G.subgraph(comp).copy()
print("图 %d 小区 %d 边" % (G.number_of_nodes(), G.number_of_edges()))

# ★ 边权：EV 热力差异 + 路网联系（论文式 eq:edgeweight）
for u, v in G.edges:
    wu, wv = zmap[u]['ev'], zmap[v]['ev']
    G[u][v]['weight'] = abs(np.log1p(wu) - np.log1p(wv)) + 1e-9

mst = nx.minimum_spanning_tree(G, weight='weight')
K, q_min = 5, 150
mst2 = mst.copy()
cuts = 0
while cuts < K - 1:
    cand = []
    for u, v, d in list(mst2.edges(data=True)):
        mst2.remove_edge(u, v)
        c1 = next(iter(nx.connected_components(mst2)))
        s1 = len(c1); s2 = mst2.number_of_nodes() - s1
        mst2.add_edge(u, v, **d)
        if s1 >= q_min and s2 >= q_min:
            cand.append((d['weight'], u, v))
    if not cand: break
    cand.sort(key=lambda x: -x[0])
    _, u, v = cand[0]
    mst2.remove_edge(u, v); cuts += 1

regions = [set(r) for r in nx.connected_components(mst2)]
# 叶子/小区域并入
fixed = 0
while True:
    small = [i for i, r in enumerate(regions) if len(r) < q_min]
    if not small: break
    i = small[0]; ra = regions[i]
    best, bc = None, -1
    for j, rb in enumerate(regions):
        if j == i: continue
        c = sum(1 for a in ra for b in rb if G.has_edge(a, b))
        if c > bc: bc, best = c, j
    if best is None: break
    regions[best] |= ra; regions.pop(i); fixed += 1
    if fixed > 50: break
regions = sorted(regions, key=lambda r: -sum(zmap[t]['ev'] for t in r))

print("\n★ 按 EV 热力重新划区: %d 个区" % len(regions))
reg_info = []
for i, r in enumerate(regions):
    evsum = sum(zmap[t]['ev'] for t in r)
    reg_info.append({"id": i, "n": len(r), "ev": evsum})
    print("  区%d: %4d 小区 | EV %8.0f 辆 (%.1f%%)" % (
        i, len(r), evsum, 100*evsum/tot_ev))

# ── 图2：分区图 ──
fig, ax = plt.subplots(figsize=(7.6, 7.2))
COLORS = ['#C62828', '#1565C0', '#2E7D32', '#F9A825', '#6A1B9A', '#00838F']
for i, r in enumerate(regions):
    xs = [zmap[t]['centre'][0]/1000 for t in r]
    ys = [zmap[t]['centre'][1]/1000 for t in r]
    ax.scatter(xs, ys, s=4, color=COLORS[i % len(COLORS)],
               label='区%d（EV %.1f万辆）' % (i, reg_info[i]['ev']/10000), alpha=.75)
# 大区质心标注
for i, r in enumerate(regions):
    mx = np.mean([zmap[t]['centre'][0] for t in r])/1000
    my = np.mean([zmap[t]['centre'][1] for t in r])/1000
    ax.text(mx, my, '区%d' % i, fontsize=13, fontweight='bold',
            color=COLORS[i % len(COLORS)], ha='center', va='center',
            bbox=dict(boxstyle='round,pad=0.3', fc='white', ec=COLORS[i % len(COLORS)], alpha=.85))
ax.set_xlabel('东向距离（km）'); ax.set_ylabel('北向距离（km）')
ax.set_title('基于新能源汽车保有量热力的功能大区划分\n（区域内 EV 差异最小准则，MST 切分）', fontsize=12)
ax.legend(fontsize=9, loc='upper right', framealpha=.92)
ax.set_aspect('equal'); ax.grid(alpha=.12, ls='--')
plt.tight_layout(); plt.savefig(IMG + r'\图6_功能分区图.png', bbox_inches='tight'); plt.close()
print("✓ 图6 分区图")

json.dump({"regions": [sorted(r) for r in regions], "reg_info": reg_info,
           "ev_by_taz": {str(r['taz_id']): r['ev'] for r in rows},
           "K": K, "q_min": q_min, "cuts": cuts, "fixed": fixed},
          open(OUT + r'\ev_regions.json', 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
print("已存:", OUT + r'\ev_regions.json')
