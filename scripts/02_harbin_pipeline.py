"""
哈尔滨：bbox 裁剪 → 有向图 → 交通小区
复用俄罗斯三城同一套流程（验证方法可迁移性）
"""
import osmium
import os
import time
import csv
import math
from collections import defaultdict, Counter

SRC = r"D:\OSM_China\heilongjiang.osm.pbf"
BBOX_OUT = r"D:\OSM_China\harbin_bbox.osm.pbf"
GRAPH_DIR = r"D:\OSM_China\graph"
TAZ_DIR = r"D:\OSM_China\taz"

# 哈尔滨市域 bbox（含市区 + 阿城 + 双城 + 呼兰）
# 市区核心约 lon 126.5-126.8, lat 45.7-45.85
# 市域范围（去掉最远郊县，保留主城区+近郊）
HARBIN_BBOX = (45.55, 126.30, 46.05, 127.10)   # (lat_min, lon_min, lat_max, lon_max)


class BBoxFilter(osmium.SimpleHandler):
    def __init__(self, minlon, minlat, maxlon, maxlat, writer):
        super().__init__()
        self.minlon, self.minlat = minlon, minlat
        self.maxlon, self.maxlat = maxlon, maxlat
        self.writer = writer
        self.kept = set()
        self.n_node = 0
        self.n_way = 0

    def node(self, n):
        if self.minlon <= n.location.lon <= self.maxlon and \
           self.minlat <= n.location.lat <= self.maxlat:
            self.writer.add_node(n)
            self.kept.add(n.id)
            self.n_node += 1

    def way(self, w):
        try:
            if all(nd.ref in self.kept for nd in w.nodes):
                self.writer.add_way(w)
                self.n_way += 1
        except Exception:
            pass


def step1_crop():
    print("=" * 78)
    print("步骤1: 哈尔滨 bbox 裁剪")
    print(f"源: {SRC} ({os.path.getsize(SRC)/1024/1024:.1f} MB)")
    print(f"bbox: {HARBIN_BBOX}")
    print("=" * 78)
    t0 = time.time()
    w = osmium.SimpleWriter(BBOX_OUT)
    h = BBoxFilter(HARBIN_BBOX[1], HARBIN_BBOX[0],
                   HARBIN_BBOX[3], HARBIN_BBOX[2], w)
    h.apply_file(SRC, locations=True)
    w.close()
    print(f"节点: {h.n_node:,}  way: {h.n_way:,}")
    print(f"输出: {os.path.getsize(BBOX_OUT)/1024/1024:.2f} MB  耗时: {time.time()-t0:.1f}s")


# ===== 建图 =====
DRIVABLE = {
    "motorway", "motorway_link", "trunk", "trunk_link",
    "primary", "primary_link", "secondary", "secondary_link",
    "tertiary", "tertiary_link", "unclassified", "residential",
    "living_street", "service", "road",
}


def haversine(lon1, lat1, lon2, lat2):
    R = 6371000.0
    p1, p2 = math.radians(lat1), math.radians(lat2)
    dp = math.radians(lat2 - lat1)
    dl = math.radians(lon2 - lon1)
    a = math.sin(dp/2)**2 + math.cos(p1)*math.cos(p2)*math.sin(dl/2)**2
    return 2 * R * math.asin(math.sqrt(a))


class GraphBuilder(osmium.SimpleHandler):
    def __init__(self):
        super().__init__()
        self.nodes = {}
        self.used_nodes = set()
        self.links = []
        self.n_way_ok = 0
        self.n_way_skip = 0

    def node(self, n):
        self.nodes[n.id] = (n.location.lon, n.location.lat)

    def way(self, w):
        tags = {t.k: t.v for t in w.tags}
        hw = tags.get("highway")
        if hw not in DRIVABLE:
            self.n_way_skip += 1
            return
        if tags.get("motor_vehicle") == "no" or tags.get("access") in ("private", "no"):
            self.n_way_skip += 1
            return
        nds = [nd.ref for nd in w.nodes]
        if len(nds) < 2:
            return

        oneway = tags.get("oneway", "")
        is_oneway = oneway in ("yes", "true", "1") or hw in ("motorway", "motorway_link")
        is_reverse = oneway == "-1"

        lanes_raw = tags.get("lanes", "").strip()
        lanes = 2
        if lanes_raw:
            try:
                lanes = int(lanes_raw.split(";")[0].split()[0])
                if not (1 <= lanes <= 12):
                    lanes = 2
            except (ValueError, TypeError, IndexError):
                lanes = 2

        maxspeed = tags.get("maxspeed", "").strip()
        speed = None
        if maxspeed:
            try:
                speed = float(maxspeed.split()[0].replace("km/h", ""))
                if not (5 <= speed <= 200):
                    speed = None
            except (ValueError, TypeError, IndexError):
                speed = None
        if speed is None:
            speed = {"motorway": 110, "trunk": 90, "primary": 70,
                     "secondary": 60, "tertiary": 50}.get(hw, 40)

        name = tags.get("name", "")

        for i in range(len(nds) - 1):
            u, v = nds[i], nds[i+1]
            if u not in self.nodes or v not in self.nodes:
                continue
            self.used_nodes.add(u)
            self.used_nodes.add(v)
            x1, y1 = self.nodes[u]
            x2, y2 = self.nodes[v]
            L = round(haversine(x1, y1, x2, y2), 2)
            self.links.append((u, v, L, lanes, speed, hw, name))
            if not is_oneway and not is_reverse:
                self.links.append((v, u, L, lanes, speed, hw, name))
        self.n_way_ok += 1


def step2_graph():
    os.makedirs(GRAPH_DIR, exist_ok=True)
    print()
    print("=" * 78)
    print("步骤2: 生成有向图")
    print("=" * 78)
    t0 = time.time()
    gb = GraphBuilder()
    gb.apply_file(BBOX_OUT, locations=True)
    print(f"解析耗时: {time.time()-t0:.1f}s")
    print(f"  全量节点:   {len(gb.nodes):,}")
    print(f"  路网节点:   {len(gb.used_nodes):,}")
    print(f"  有向边:     {len(gb.links):,}")
    print(f"  机动车 way: {gb.n_way_ok:,}  (跳过 {gb.n_way_skip:,})")

    node_csv = os.path.join(GRAPH_DIR, "Harbin_node.csv")
    with open(node_csv, "w", newline="", encoding="utf-8") as f:
        wr = csv.writer(f)
        wr.writerow(["node_id", "x", "y"])
        for nid in gb.used_nodes:
            lon, lat = gb.nodes[nid]
            wr.writerow([nid, f"{lon:.7f}", f"{lat:.7f}"])

    link_csv = os.path.join(GRAPH_DIR, "Harbin_link.csv")
    with open(link_csv, "w", newline="", encoding="utf-8") as f:
        wr = csv.writer(f)
        wr.writerow(["link_id", "from_node_id", "to_node_id", "length_m",
                     "lanes", "free_speed_kmh", "link_type_name", "name"])
        for i, (u, v, L, ln, sp, hw, nm) in enumerate(gb.links, 1):
            wr.writerow([i, u, v, L, ln, sp, hw, nm])

    total_km = sum(l[2] for l in gb.links) / 1000
    print(f"\n输出:")
    print(f"  Harbin_node.csv  {os.path.getsize(node_csv)/1024/1024:.2f} MB")
    print(f"  Harbin_link.csv  {os.path.getsize(link_csv)/1024/1024:.2f} MB")
    print(f"\n路网总长: {total_km:,.1f} km")
    print("道路类型 TOP8:")
    for k, v in Counter(l[5] for l in gb.links).most_common(8):
        print(f"    {k:<18} {v:>9,}")


def step3_taz(grid_m=800):
    os.makedirs(TAZ_DIR, exist_ok=True)
    print()
    print("=" * 78)
    print(f"步骤3: 交通小区图 (网格 {grid_m}m)")
    print("=" * 78)
    t0 = time.time()
    nodes = {}
    with open(os.path.join(GRAPH_DIR, "Harbin_node.csv"), encoding="utf-8") as f:
        for r in csv.DictReader(f):
            nodes[int(r["node_id"])] = (float(r["x"]), float(r["y"]))
    print(f"读取节点: {len(nodes):,}")

    lat0 = sum(v[1] for v in nodes.values()) / len(nodes)
    print(f"中心纬度: {lat0:.5f}")

    R = 6371000.0
    node2cell = {}
    cell_nodes = defaultdict(list)
    for nid, (lon, lat) in nodes.items():
        x = math.radians(lon) * R * math.cos(math.radians(lat0))
        y = math.radians(lat) * R
        cell = (int(x // grid_m), int(y // grid_m))
        node2cell[nid] = cell
        cell_nodes[cell].append(nid)
    print(f"交通小区数: {len(cell_nodes):,}")

    cell_length = defaultdict(float)
    cell_type = defaultdict(Counter)
    cell_lanes = defaultdict(float)
    cell_n = defaultdict(int)

    with open(os.path.join(GRAPH_DIR, "Harbin_link.csv"), encoding="utf-8") as f:
        for r in csv.DictReader(f):
            u = int(r["from_node_id"])
            if u not in node2cell:
                continue
            c = node2cell[u]
            cell_length[c] += float(r["length_m"])
            cell_type[c][r["link_type_name"]] += 1
            try:
                cell_lanes[c] += float(r["lanes"])
            except (ValueError, TypeError):
                pass
            cell_n[c] += 1

    cells = sorted(cell_nodes.keys())
    cell2id = {c: i + 1 for i, c in enumerate(cells)}

    with open(os.path.join(TAZ_DIR, "Harbin_taz_node.csv"), "w",
              newline="", encoding="utf-8") as f:
        wr = csv.writer(f)
        wr.writerow(["taz_id", "x", "y", "n_nodes", "n_links",
                     "total_length_m", "avg_lanes", "road_type_mix"])
        for c in cells:
            ids = cell_nodes[c]
            lon = sum(nodes[n][0] for n in ids) / len(ids)
            lat = sum(nodes[n][1] for n in ids) / len(ids)
            nl = cell_n.get(c, 0)
            av = round(cell_lanes.get(c, 0) / nl, 2) if nl else 0
            mix = "|".join(f"{k}:{v}" for k, v in cell_type[c].most_common(3))
            wr.writerow([cell2id[c], f"{lon:.7f}", f"{lat:.7f}",
                         len(ids), nl, round(cell_length.get(c, 0), 1), av, mix])

    valid = set(cells)
    pairs = set()
    for c in cells:
        cx, cy = c
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                if dx == 0 and dy == 0:
                    continue
                nb = (cx + dx, cy + dy)
                if nb in valid:
                    pairs.add((c, nb))

    with open(os.path.join(TAZ_DIR, "Harbin_taz_link.csv"), "w",
              newline="", encoding="utf-8") as f:
        wr = csv.writer(f)
        wr.writerow(["link_id", "from_taz_id", "to_taz_id",
                     "length_m", "link_type_name"])
        i = 0
        for (c1, c2) in sorted(pairs):
            n1, n2 = cell_nodes[c1], cell_nodes[c2]
            lon1 = sum(nodes[n][0] for n in n1) / len(n1)
            lat1 = sum(nodes[n][1] for n in n1) / len(n1)
            lon2 = sum(nodes[n][0] for n in n2) / len(n2)
            lat2 = sum(nodes[n][1] for n in n2) / len(n2)
            d = haversine(lon1, lat1, lon2, lat2)
            i += 1
            wr.writerow([i, cell2id[c1], cell2id[c2], round(d, 1), "grid_adjacency"])
            i += 1
            wr.writerow([i, cell2id[c2], cell2id[c1], round(d, 1), "grid_adjacency"])

    print(f"耗时 {time.time()-t0:.1f}s")
    print(f"  Harbin_taz_node.csv  {os.path.getsize(os.path.join(TAZ_DIR, 'Harbin_taz_node.csv'))/1024:.1f} KB")
    print(f"  Harbin_taz_link.csv  {os.path.getsize(os.path.join(TAZ_DIR, 'Harbin_taz_link.csv'))/1024:.1f} KB")
    print(f"  小区间有向连接: {i:,}")


if __name__ == "__main__":
    step1_crop()
    step2_graph()
    step3_taz()
