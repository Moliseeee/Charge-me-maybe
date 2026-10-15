# -*- coding: utf-8 -*-
"""
★ MOS_step_P0_1d_build_graph.py — 用已抓的路网块建图（不联网）

输出：
  1. MOS_roadnet_nodes.csv / edges.csv（清洗后的图）
  2. ★ MOS_travel_matrix.npz（TAZ × 候选场地 的拟真实路时）
"""
from __future__ import annotations
import json, csv, math, sys, io, os, heapq
from pathlib import Path
from collections import defaultdict
import numpy as np

sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding="utf-8", errors="replace")

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
RAW, CLEAN, MINPUT = ROOT / "01_数据" / "原始", ROOT / "01_数据" / "清洗", ROOT / "01_数据" / "模型输入"
RES = ROOT / "03_输出" / "结果"
CACHE = RAW / "roadnet_tiles"

print("=" * 84)
print("  用已抓路网块建图")
print("=" * 84)

# ① 合并
nodes, ways = {}, {}
nfile = 0
for f in CACHE.glob("tile_*.json"):
    try:
        j = json.load(open(f, encoding="utf-8"))
        nfile += 1
    except Exception:
        continue
    for el in j["elements"]:
        if el["type"] == "node":
            nodes[el["id"]] = (el["lat"], el["lon"])
        elif el["type"] == "way":
            ways[el["id"]] = {"nodes": el.get("nodes", []), "tags": el.get("tags", {})}
print(f"  读取 {nfile} 块: node {len(nodes):,}  way {len(ways):,}")

# ② 建图（机动车道）
SPEED = {
    "motorway": 100, "trunk": 80, "primary": 60, "secondary": 50, "tertiary": 40,
    "motorway_link": 60, "trunk_link": 50, "primary_link": 40, "secondary_link": 35,
    "tertiary_link": 30, "unclassified": 30, "residential": 25, "living_street": 15,
    "service": 15,
}
KM_LAT = 110.574
adj = defaultdict(list)
n_edge = 0
for wid, w in ways.items():
    ns = w["nodes"]
    if len(ns) < 2:
        continue
    hw = (w["tags"].get("highway") or "").strip()
    spd = SPEED.get(hw, 25)
    oneway = (w["tags"].get("oneway") or "").strip().lower()
    # ★ 修正（2026-10-14，Codex 抓出方向写反）：
    #   oneway=yes/1/true  → 只允许 a→b
    #   oneway=-1/reverse  → 只允许 b→a
    #   其它/缺省          → 双向
    if oneway in ("yes", "1", "true"):
        fwd, bwd = True, False
    elif oneway in ("-1", "reverse"):
        fwd, bwd = False, True
    else:
        fwd, bwd = True, True
    for a, b in zip(ns[:-1], ns[1:]):
        if a not in nodes or b not in nodes:
            continue
        la, lo = nodes[a]
        lb, lob = nodes[b]
        dlat = (lb - la) * KM_LAT
        dlon = (lob - lo) * KM_LAT * math.cos(math.radians((la + lb) / 2))
        km = math.hypot(dlat, dlon)
        if km <= 0:
            continue
        h = km / spd * 60.0                       # 分钟
        if fwd:
            adj[a].append((b, h)); n_edge += 1
        if bwd:
            adj[b].append((a, h)); n_edge += 1
print(f"  ★ 图: 节点 {len(adj):,}  有向边 {n_edge:,}")

# ③ 落盘图
with open(CLEAN / "MOS_roadnet_nodes.csv", "w", encoding="utf-8-sig", newline="") as f:
    w = csv.writer(f); w.writerow(["osm_id", "lat", "lon"])
    for nid in adj:
        w.writerow([nid, nodes[nid][0], nodes[nid][1]])
print(f"  ✅ {CLEAN / 'MOS_roadnet_nodes.csv'}")

# ④ 读 TAZ + 候选
def load(p):
    with open(p, encoding="utf-8-sig") as f:
        return list(csv.DictReader(f))


taz = load(MINPUT / "MOS_taz_node.csv")
pop = {int(r["taz_id"]): float(r["pop_300m_radius"] or 0)
       for r in load(MINPUT / "MOS_taz_population.csv")}
sites, seen = [], set()
for src in ["MOS_M1b_parking_grid.csv", "MOS_M2_extended.csv"]:
    for r in load(MINPUT / src):
        t, i = (r["osm_id"].split("/", 1) if "/" in r["osm_id"] else ("node", r["osm_id"]))
        uid = f"{t}/{i}"
        if uid in seen:
            continue
        seen.add(uid)
        sites.append({"uid": uid, "lon": float(r["lon"]), "lat": float(r["lat"])})
print(f"  TAZ {len(taz)}  候选 {len(sites)}")

# ⑤ 最近路网节点（KD 树）
from scipy.spatial import cKDTree
gn = list(adj.keys())
gxy = np.array([[nodes[n][1], nodes[n][0]] for n in gn])   # lon,lat
tree = cKDTree(gxy)


def nearest_road(lon, lat):
    d, i = tree.query([lon, lat])
    return gn[int(i)], float(d) * 111.0        # 近似 km


taz_n = []
for r in taz:
    nid, _ = nearest_road(float(r["x"]), float(r["y"]))
    taz_n.append(nid)
site_n = []
for s in sites:
    nid, _ = nearest_road(s["lon"], s["lat"])
    site_n.append(nid)
print(f"  ✅ TAZ→路网 映射完成")

# ⑥ Dijkstra（只从 TAZ 出发，限时 30 分钟）
MAX_MIN = 30.0
print(f"\n  计算路时矩阵（上限 {MAX_MIN} min）...")


def dijkstra(src, targets, max_min):
    dist = {src: 0.0}
    pq = [(0.0, src)]
    found = {}
    tset = set(targets)
    while pq:
        d, u = heapq.heappop(pq)
        if d > dist.get(u, 1e18) or d > max_min:
            continue
        if u in tset:
            found[u] = d
            if len(found) == len(tset):
                break
        for v, h in adj[u]:
            nd = d + h
            if nd < dist.get(v, 1e18) and nd <= max_min:
                dist[v] = nd
                heapq.heappush(pq, (nd, v))
    return found


site_set = set(site_n)
T = np.full((len(taz), len(sites)), np.inf)
site_n_arr = np.array(site_n, dtype=object)
from collections import defaultdict as dd
site_by_node = dd(list)
for j, nid in enumerate(site_n):
    site_by_node[nid].append(j)

done = 0
for i, nid in enumerate(taz_n):
    found = dijkstra(nid, site_set, MAX_MIN)
    for rn, minutes in found.items():
        for j in site_by_node[rn]:
            T[i, j] = minutes
    done += 1
    if done % 250 == 0:
        print(f"    {done}/{len(taz_n)} TAZ  ({np.isfinite(T[i]).sum()} 可达)")

fin = np.isfinite(T)
print(f"\n  ★ 路时矩阵: 可达 {fin.sum():,}/{T.size:,}  ({fin.mean()*100:.1f}%)")
print(f"    中位路时 {np.median(T[fin]):.2f} min   均值 {T[fin].mean():.2f} min")

np.savez_compressed(RES / "MOS_travel_matrix.npz",
                    T=T, taz_n=np.array(taz_n, dtype=object),
                    site_n=site_n_arr, max_min=MAX_MIN)
print(f"  ✅ {RES / 'MOS_travel_matrix.npz'}")
