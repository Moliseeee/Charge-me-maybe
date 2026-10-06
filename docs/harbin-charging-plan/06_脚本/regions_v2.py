# -*- coding: utf-8 -*-
"""
★ 修复分区失衡：MST 删边 → 递归二分（带均衡目标）
问题：MST 删最重边 → 98.4% : 1.3%（严重失衡），且 K=5 实际只得 2 区
原因：路网存在"叶子/稀疏边缘"，切它必然产生畸变
修法：递归二分 + 均衡目标（每次切最接近"规模/EV 均衡"的边）
"""
import sys, io, json, csv
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8', errors='replace')
import numpy as np
import networkx as nx
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
plt.rcParams['font.sans-serif'] = ['Microsoft YaHei']
plt.rcParams['axes.unicode_minus'] = False
plt.rcParams['figure.dpi'] = 300

OUT = r'D:\tmp\full'
IMG = r'D:\tmp\交付_哈尔滨真实参数\01_报告\图表'

D = json.load(open(OUT + r'\scene_full.json', encoding='utf-8'))
EV = json.load(open(OUT + r'\ev_regions.json', encoding='utf-8'))
evmap = {int(k): v for k, v in EV['ev_by_taz'].items()}
zones = D['zones']
zcentre = {int(z['taz_id']): z['centre'] for z in zones}

link = list(csv.DictReader(open(r'D:\tmp\hyc\data\harbin\taz\Harbin_taz_link.csv', encoding='utf-8')))
G = nx.Graph()
G.add_nodes_from(evmap)
for r in link:
    a, b = int(r['from_taz_id']), int(r['to_taz_id'])
    if G.has_node(a) and G.has_node(b):
        G.add_edge(a, b)
G = G.subgraph(max(nx.connected_components(G), key=len)).copy()
tot_ev = sum(evmap.values())
print("图 %d 小区 | EV %.0f 辆" % (G.number_of_nodes(), tot_ev))

# ★ 递归二分：目标是每个分区「EV 总量均衡 + 几何紧凑」
def bisect(graph, target_parts):
    """递归二分直到得到 target_parts 个连通块"""
    parts = [set(graph.nodes())]
    while len(parts) < target_parts:
        # 选 EV 最大的块来切
        parts.sort(key=lambda p: -sum(evmap[t] for t in p))
        big = parts[0]
        if len(big) < 2 * 150:
            break
        sub = graph.subgraph(big)
        # 在该块上建 MST（边权 = EV 差异 + 距离）
        H = nx.Graph()
        for u, v in sub.edges():
            du = np.hypot(*(np.array(zcentre[u]) - np.array(zcentre[v])))
            w = abs(np.log1p(evmap[u]) - np.log1p(evmap[v])) + du/1000*0.3
            H.add_edge(u, v, weight=w)
        if H.number_of_edges() == 0:
            break
        mst = nx.minimum_spanning_tree(H, weight='weight')
        # ★ 遍历所有边，选「切后 EV 最接近 50:50 且两侧都够大」的
        target_ev = sum(evmap[t] for t in big) / 2
        best, bestscore = None, 1e18
        for u, v in list(mst.edges()):
            mst.remove_edge(u, v)
            comps = list(nx.connected_components(mst))
            mst.add_edge(u, v, **{'weight': mst[u][v]['weight'] if mst.has_edge(u,v) else 0})
            mst.add_edge(u, v, weight=0)
            if len(comps) != 2:
                mst.remove_edge(u, v)
                continue
            mst.remove_edge(u, v)
            mst.add_edge(u, v, weight=H[u][v]['weight'])
            c1, c2 = comps
            if len(c1) < 150 or len(c2) < 150:
                continue
            e1 = sum(evmap[t] for t in c1)
            score = abs(e1 - target_ev)
            if score < bestscore:
                bestscore, best = score, (u, v)
        if best is None:
            break
        u, v = best
        mst.remove_edge(u, v)
        comps = list(nx.connected_components(mst))
        if len(comps) != 2:
            break
        parts = [comps[0], comps[1]] + parts[1:]
    return parts

regions = bisect(G, 5)
regions.sort(key=lambda r: -sum(evmap[t] for t in r))
print("\n★ 递归二分结果: %d 个区" % len(regions))
tot = 0
for i, r in enumerate(regions):
    e = sum(evmap[t] for t in r)
    tot += e
    conn = nx.is_connected(G.subgraph(r))
    print("  区%d: %4d 小区 | EV %8.0f 辆 (%5.1f%%) | 连通=%s" % (
        i, len(r), e, 100*e/tot_ev, conn))

# 均衡度指标
evs = [sum(evmap[t] for t in r) for r in regions]
print("\n  均衡度: 最大/最小 = %.2f（越小越均衡）" % (max(evs)/min(evs)))
print("  标准差/均值 = %.3f" % (np.std(evs)/np.mean(evs)))
print("  覆盖完整: %s | 唯一归属: %s" % (
    set(t for r in regions for t in r) == set(G.nodes()),
    len([t for r in regions for t in r]) == len(set(t for r in regions for t in r))))

# ── 画图 ──
COLORS = ['#C62828', '#1565C0', '#2E7D32', '#F9A825', '#6A1B9A', '#00838F']
fig, ax = plt.subplots(figsize=(7.6, 7.2))
for i, r in enumerate(regions):
    xs = [zcentre[t][0]/1000 for t in r]
    ys = [zcentre[t][1]/1000 for t in r]
    ax.scatter(xs, ys, s=np.clip([evmap[t]/9 for t in r], 2.5, 70),
               color=COLORS[i % len(COLORS)],
               label='区%d（%.1f万辆，%.0f%%）' % (i, evs[i]/10000, 100*evs[i]/tot_ev),
               alpha=.72, edgecolors='none')
for i, r in enumerate(regions):
    mx = np.mean([zcentre[t][0] for t in r])/1000
    my = np.mean([zcentre[t][1] for t in r])/1000
    ax.text(mx, my, '区%d' % i, fontsize=14, fontweight='bold',
            color=COLORS[i % len(COLORS)], ha='center', va='center',
            bbox=dict(boxstyle='round,pad=0.35', fc='white',
                      ec=COLORS[i % len(COLORS)], lw=1.6, alpha=.9))
ax.set_xlabel('东向距离（km）'); ax.set_ylabel('北向距离（km）')
ax.set_title('基于新能源汽车保有量热力的功能大区划分\n'
             '（区域内 EV 差异最小 + 规模均衡，递归二分）', fontsize=12)
ax.legend(fontsize=8.5, loc='upper right', framealpha=.93)
ax.set_aspect('equal'); ax.grid(alpha=.12, ls='--')
plt.tight_layout(); plt.savefig(IMG + r'\图6_功能分区图.png', bbox_inches='tight'); plt.close()
print("\n✓ 图6 已更新")

json.dump({"regions": [sorted(r) for r in regions],
           "ev": evs, "method": "recursive_bisection",
           "balance_ratio": float(max(evs)/min(evs))},
          open(OUT + r'\ev_regions_v2.json', 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
print("已存:", OUT + r'\ev_regions_v2.json')
