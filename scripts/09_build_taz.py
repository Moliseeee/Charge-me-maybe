"""
步骤4: 三层架构 - 第2层"交通小区图"
把路段级图（77万节点）聚合成交通小区（网格 / Voronoi），用于选址优化

方法：等距网格划分（H3 风格的简化版）
  - 每个小区 = 一个网格单元（如 500m x 500m）
  - 小区中心 = 该单元内所有路网节点的质心
  - 小区属性: 节点数、路网长度、道路等级构成 → 作为需求代理变量

产出:
  - {city}_taz_node.csv : 小区中心点 + 属性
  - {city}_taz_link.csv : 小区间的有向连接（相邻小区，带长度和通行时间）
"""
import csv
import math
import os
import time
from collections import defaultdict, Counter


def lonlat_to_xy(lon, lat, lat0):
    """简化的等距投影（局部），返回米"""
    R = 6371000.0
    x = math.radians(lon) * R * math.cos(math.radians(lat0))
    y = math.radians(lat) * R
    return x, y


def build_taz(city, graph_dir, out_dir, grid_m=800):
    node_csv = os.path.join(graph_dir, f"{city}_node.csv")
    link_csv = os.path.join(graph_dir, f"{city}_link.csv")

    print("=" * 76)
    print(f"[{city}] 构建交通小区图 (网格 {grid_m}m)")
    print("=" * 76)

    t0 = time.time()

    # 1. 读节点
    nodes = {}
    with open(node_csv, encoding="utf-8") as f:
        rd = csv.DictReader(f)
        for r in rd:
            nodes[int(r["node_id"])] = (float(r["x"]), float(r["y"]))
    print(f"读取节点: {len(nodes):,}")

    if not nodes:
        print("[FAIL] 无节点")
        return

    # 2. 中心纬度 → 投影
    lat0 = sum(v[1] for v in nodes.values()) / len(nodes)
    lon0 = sum(v[0] for v in nodes.values()) / len(nodes)
    print(f"中心: lon={lon0:.5f}, lat={lat0:.5f}")

    # 3. 网格划分：每个节点映射到网格单元
    node2cell = {}
    cell_nodes = defaultdict(list)
    for nid, (lon, lat) in nodes.items():
        x, y = lonlat_to_xy(lon, lat, lat0)
        cx = int(x // grid_m)
        cy = int(y // grid_m)
        cell = (cx, cy)
        node2cell[nid] = cell
        cell_nodes[cell].append(nid)

    print(f"生成的交通小区数: {len(cell_nodes):,}")

    # 4. 小区中心点 + 属性
    # 统计每个小区的路网长度、道路等级构成
    cell_length = defaultdict(float)
    cell_type_count = defaultdict(Counter)
    cell_lanes = defaultdict(float)
    cell_n = defaultdict(int)

    with open(link_csv, encoding="utf-8") as f:
        rd = csv.DictReader(f)
        for r in rd:
            u = int(r["from_node_id"])
            if u not in node2cell:
                continue
            cell = node2cell[u]
            L = float(r["length_m"])
            cell_length[cell] += L
            cell_type_count[cell][r["link_type_name"]] += 1
            try:
                cell_lanes[cell] += float(r["lanes"])
            except (ValueError, TypeError):
                pass
            cell_n[cell] += 1

    # 5. 给小区编号并写文件
    os.makedirs(out_dir, exist_ok=True)
    cells = sorted(cell_nodes.keys())
    cell2id = {c: i + 1 for i, c in enumerate(cells)}

    taz_node = os.path.join(out_dir, f"{city}_taz_node.csv")
    with open(taz_node, "w", newline="", encoding="utf-8") as f:
        wr = csv.writer(f)
        wr.writerow(["taz_id", "x", "y", "n_nodes", "n_links",
                     "total_length_m", "avg_lanes", "road_type_mix"])
        for c in cells:
            nids = cell_nodes[c]
            lon = sum(nodes[n][0] for n in nids) / len(nids)
            lat = sum(nodes[n][1] for n in nids) / len(nids)
            nl = cell_n.get(c, 0)
            avg_lanes = round(cell_lanes.get(c, 0) / nl, 2) if nl else 0
            # 道路构成简化为最多的类型
            mix = cell_type_count[c].most_common(3)
            mix_str = "|".join(f"{k}:{v}" for k, v in mix)
            wr.writerow([cell2id[c], f"{lon:.7f}", f"{lat:.7f}",
                         len(nids), nl, round(cell_length.get(c, 0), 1),
                         avg_lanes, mix_str])

    # 6. 小区间的有向连接（相邻小区）
    # 两个小区相邻 = 网格坐标相邻（8邻域）
    valid = set(cells)
    adj_pairs = set()
    for c in cells:
        cx, cy = c
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                if dx == 0 and dy == 0:
                    continue
                nb = (cx + dx, cy + dy)
                if nb in valid:
                    adj_pairs.add((c, nb))

    taz_link = os.path.join(out_dir, f"{city}_taz_link.csv")
    with open(taz_link, "w", newline="", encoding="utf-8") as f:
        wr = csv.writer(f)
        wr.writerow(["link_id", "from_taz_id", "to_taz_id",
                     "length_m", "link_type_name"])
        i = 0
        for (c1, c2) in sorted(adj_pairs):
            n1 = cell_nodes[c1]
            n2 = cell_nodes[c2]
            lon1 = sum(nodes[n][0] for n in n1) / len(n1)
            lat1 = sum(nodes[n][1] for n in n1) / len(n1)
            lon2 = sum(nodes[n][0] for n in n2) / len(n2)
            lat2 = sum(nodes[n][1] for n in n2) / len(n2)
            # 距离
            R = 6371000.0
            p1, p2 = math.radians(lat1), math.radians(lat2)
            dp = math.radians(lat2 - lat1)
            dl = math.radians(lon2 - lon1)
            a = math.sin(dp/2)**2 + math.cos(p1)*math.cos(p2)*math.sin(dl/2)**2
            dist = 2 * R * math.asin(math.sqrt(a))
            i += 1
            # 双向
            wr.writerow([i, cell2id[c1], cell2id[c2], round(dist, 1), "grid_adjacency"])
            i += 1
            wr.writerow([i, cell2id[c2], cell2id[c1], round(dist, 1), "grid_adjacency"])

    dt = time.time() - t0
    print(f"\n输出 (耗时 {dt:.1f}s):")
    print(f"  {os.path.basename(taz_node)}  {os.path.getsize(taz_node)/1024:.1f} KB")
    print(f"  {os.path.basename(taz_link)}  {os.path.getsize(taz_link)/1024:.1f} KB")

    # 统计
    lens = [cell_length[c] for c in cells if c in cell_length]
    if lens:
        print(f"\n小区路网长度分布: 最小 {min(lens):.0f}m  "
              f"中位 {sorted(lens)[len(lens)//2]:.0f}m  最大 {max(lens):.0f}m")
    empty = sum(1 for c in cells if c not in cell_length)
    print(f"  空小区(无路网): {empty}")
    print(f"  小区间有向连接: {i:,}")


if __name__ == "__main__":
    import sys
    G = r"D:\OSM_Russia\graph"
    O = r"D:\OSM_Russia\taz"
    if len(sys.argv) > 1 and sys.argv[1] == "yekat":
        build_taz("Yekaterinburg", G, O)
    else:
        build_taz("Moscow", G, O)
