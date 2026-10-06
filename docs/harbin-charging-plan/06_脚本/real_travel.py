# -*- coding: utf-8 -*-
"""
用真实路网重算「小区 → 候选站」行车时间，替换代理速度假设
输入：graph.pkl（96,589 节点真实有向图）+ scene_full.json（3450 小区 + 478 站）
输出：travel_real.json（每小区 → K 近邻站 的真实 Dijkstra 分钟）
策略：多源 Dijkstra。对每个候选站跑一次单源，取全部小区的到达时间。
     478 次 Dijkstra，用 early-exit（只保留 3000m 内小区的目标节点）
"""
if __name__ == "__main__":
    raise SystemExit(
        "历史入口已停用：旧算例存在混用快慢枪容量、需求分母或道路方向问题。"
        "请运行 recalc_solve.py；道路预处理使用 recalc_prepare.py --pbf <文件>，"
        "检查已保存的新结果使用 verify_recalc.py。旧源码仅保留供审查，不生成新结果。"
    )

import sys, io, json, math, time, pickle, os
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8', errors='replace')
import networkx as nx
from scipy.spatial import cKDTree
import numpy as np

OUT = r'D:\tmp\full'
print("载入真实路网 ...")
g = pickle.load(open(OUT + r'\graph.pkl', 'rb'))
G, pos = g['G'], g['pos']
print("图: %d 节点 %d 边" % (G.number_of_nodes(), G.number_of_edges()))

D = json.load(open(OUT + r'\scene_full.json', encoding='utf-8'))
zones, parks = D['zones'], D['parking']
print("小区 %d | 站 %d" % (len(zones), len(parks)))

# 小区/站的路网接入节点（scene_full 已存 road_node）
znode = {z['taz_id']: z['road_node'] for z in zones}
zc = np.array([z['centre'] for z in zones])
pc = np.array([p['centre'] for p in parks])
zt, pt = cKDTree(zc), cKDTree(pc)
K = 5
pairs = zt.query_ball_tree(pt, r=3000.)     # 3km 内候选
targets = {}
for zi, js in enumerate(pairs):
    if not js:
        continue
    dd = sorted(((math.dist(zc[zi], pc[j]), j) for j in js))[:K]
    targets[zi] = [j for _, j in dd]
print("待算 (小区,站) 对:", sum(len(v) for v in targets.values()))

# ── 对每个站做一次 Dijkstra（多源反向：从站出发到所有小区）──
# 历史代码修正：反向图从站出发，才等于原图“小区到站”。
incoming_graph = G.reverse(copy=False) if G.is_directed() else G
t0 = time.perf_counter()
result = {}          # (taz_id, park_index) -> minutes
done = 0
# 只对「被至少一个小区需要」的站算
needed_sites = sorted({j for v in targets.values() for j in v})
print("需计算的站:", len(needed_sites))
# 反查：每个站被哪些小区需要
site_users = {}
for zi, js in targets.items():
    for j in js:
        site_users.setdefault(j, []).append(zi)

for j in needed_sites:
    snode = parks[j]['road_node']
    try:
        dist = nx.single_source_dijkstra_path_length(incoming_graph, snode, weight='minutes')
    except Exception:
        continue
    for zi in site_users[j]:
        z = zones[zi]
        t = dist.get(z['road_node'])
        if t is None:
            # 不可达不能用直线时间冒充道路可达；需求本身须在求解端保留。
            continue
        else:
            t = t + z['connector_m'] / 1000 / 10 * 60 + parks[j]['connector_m'] / 1000 / 10 * 60
            src = 'real_network'
        result["%s:%d" % (z['taz_id'], j)] = {'minutes': t, 'source': src}
    done += 1
    if done % 50 == 0:
        print("  %d/%d 站 ... %.0fs" % (done, len(needed_sites), time.perf_counter() - t0))

json.dump(result, open(OUT + r'\travel_real.json', 'w', encoding='utf-8'),
          ensure_ascii=False, indent=1)
print("完成 %d 对，用时 %.0f 秒" % (len(result), time.perf_counter() - t0))

# ── 统计对比：真实路网 vs 代理 ──
real, prox = [], []
for k, v in result.items():
    zi_s, j_s = k.split(':')
    zi = next(i for i, z in enumerate(zones) if z['taz_id'] == int(zi_s))
    pj = int(j_s)
    real.append(v['minutes'])
    prox.append(math.dist(zc[zi], pc[pj]) / 1000 / 25.0 * 60)
real = np.array(real); prox = np.array(prox)
print("\n=== 真实路网 vs 代理速度 ===")
print("  平均 %.2f 分 vs %.2f 分" % (real.mean(), prox.mean()))
print("  中位 %.2f 分 vs %.2f 分" % (np.median(real), np.median(prox)))
print("  P90  %.2f 分 vs %.2f 分" % (np.percentile(real, 90), np.percentile(prox, 90)))
print("  真实/代理 比值 = %.2f（>1 说明代理低估了时间）" % (real.mean() / prox.mean()))
print("  超 18 分钟上限的比例: 真实 %.1f%% | 代理 %.1f%%"
      % (100 * (real > 18).mean(), 100 * (prox > 18).mean()))
