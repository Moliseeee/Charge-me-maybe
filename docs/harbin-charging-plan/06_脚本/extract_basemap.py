# -*- coding: utf-8 -*-
"""
★ 从真实 OSM 路网构建哈尔滨底图要素
来源：graph.pkl（96,589 节点 / 170,734 有向边，真实 OSM）
可提取：主干道骨架、水系（若有）、松花江走向、路网密度
"""
import sys, io, json, pickle
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8', errors='replace')
import numpy as np

OUT = r'D:\tmp\full'
g = pickle.load(open(OUT + r'\graph.pkl', 'rb'))
G, pos = g['G'], g['pos']
print("路网: %d 节点 / %d 边" % (G.number_of_nodes(), G.number_of_edges()))

xs = np.array([pos[n][0] for n in pos]) / 1000
ys = np.array([pos[n][1] for n in pos]) / 1000
print("范围: X %.1f~%.1f km | Y %.1f~%.1f km" % (xs.min(), xs.max(), ys.min(), ys.max()))

# 按道路等级分层（用于底图：主干道粗、次干道细）
import osmium
PBF = r'D:\tmp\heilongjiang.osm.pbf'
print("\n从 PBF 提取道路等级 + 水系...")

class Ex(osmium.SimpleHandler):
    def __init__(self):
        super().__init__()
        self.roads = []      # (等级, [(lon,lat)...])
        self.water = []      # 河流/湖泊
    def way(self, w):
        t = dict(w.tags)
        hw = t.get('highway')
        if hw in ('motorway', 'trunk', 'primary', 'secondary', 'tertiary',
                  'motorway_link', 'trunk_link', 'primary_link'):
            try:
                ll = [(n.lon, n.lat) for n in w.nodes]
            except Exception:
                return
            self.roads.append((hw, ll, t.get('name', '')))
        if t.get('waterway') in ('river', 'canal') or t.get('natural') == 'water':
            try:
                ll = [(n.lon, n.lat) for n in w.nodes]
            except Exception:
                return
            self.water.append((t.get('waterway') or t.get('natural'), ll,
                               t.get('name', '')))

ex = Ex()
ex.apply_file(PBF, locations=True)
print("  道路 %d 条 | 水系 %d 条" % (len(ex.roads), len(ex.water)))

from collections import Counter
print("  道路等级分布:", dict(Counter(r[0] for r in ex.roads).most_common()))
wnames = Counter(r[2] for r in ex.water if r[2])
print("  水系名称 Top8:", dict(wnames.most_common(8)))

json.dump({"roads": [[r[0], r[1], r[2]] for r in ex.roads],
           "water": [[w[0], w[1], w[2]] for w in ex.water]},
          open(OUT + r'\basemap_raw.json', 'w', encoding='utf-8'),
          ensure_ascii=False)
print("已存:", OUT + r'\basemap_raw.json')
