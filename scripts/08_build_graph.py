"""
验证莫斯科裁剪结果 → 生成有向图
只用莫斯科 bbox 数据，快速验证整条管线
"""
import osmium
import os
import csv
import math
import time
from collections import Counter


def haversine(lon1, lat1, lon2, lat2):
    R = 6371000.0
    p1, p2 = math.radians(lat1), math.radians(lat2)
    dp = math.radians(lat2 - lat1)
    dl = math.radians(lon2 - lon1)
    a = math.sin(dp/2)**2 + math.cos(p1)*math.cos(p2)*math.sin(dl/2)**2
    return 2 * R * math.asin(math.sqrt(a))


DRIVABLE = {
    "motorway", "motorway_link", "trunk", "trunk_link",
    "primary", "primary_link", "secondary", "secondary_link",
    "tertiary", "tertiary_link", "unclassified", "residential",
    "living_street", "service", "road",
}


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


def run(pbf, outdir, city):
    os.makedirs(outdir, exist_ok=True)
    print("=" * 76)
    print(f"[{city}] 生成有向图")
    print(f"源: {pbf}  ({os.path.getsize(pbf)/1024/1024:.2f} MB)")
    print("=" * 76)
    t0 = time.time()
    gb = GraphBuilder()
    gb.apply_file(pbf, locations=True)
    dt = time.time() - t0
    print(f"解析耗时: {dt:.1f}s")
    print(f"  全量节点:     {len(gb.nodes):,}")
    print(f"  路网节点:     {len(gb.used_nodes):,}")
    print(f"  有向边:       {len(gb.links):,}")
    print(f"  机动车 way:   {gb.n_way_ok:,}  (跳过 {gb.n_way_skip:,})")

    node_csv = os.path.join(outdir, f"{city}_node.csv")
    with open(node_csv, "w", newline="", encoding="utf-8") as f:
        wr = csv.writer(f)
        wr.writerow(["node_id", "x", "y"])
        for nid in gb.used_nodes:
            lon, lat = gb.nodes[nid]
            wr.writerow([nid, f"{lon:.7f}", f"{lat:.7f}"])

    link_csv = os.path.join(outdir, f"{city}_link.csv")
    with open(link_csv, "w", newline="", encoding="utf-8") as f:
        wr = csv.writer(f)
        wr.writerow(["link_id", "from_node_id", "to_node_id", "length_m",
                     "lanes", "free_speed_kmh", "link_type_name", "name"])
        for i, (u, v, L, ln, sp, hw, nm) in enumerate(gb.links, 1):
            wr.writerow([i, u, v, L, ln, sp, hw, nm])

    total_km = sum(l[2] for l in gb.links) / 1000
    print(f"\n输出:")
    print(f"  {os.path.basename(node_csv)}  {os.path.getsize(node_csv)/1024/1024:.2f} MB")
    print(f"  {os.path.basename(link_csv)}  {os.path.getsize(link_csv)/1024/1024:.2f} MB")
    print(f"\n统计: 有向路网总长 {total_km:,.1f} km")
    print(f"  道路类型 TOP8:")
    for k, v in Counter(l[5] for l in gb.links).most_common(8):
        print(f"      {k:<18} {v:>9,}")
    return len(gb.used_nodes), len(gb.links), total_km


if __name__ == "__main__":
    import sys
    if len(sys.argv) > 1 and sys.argv[1] == "yekat":
        run(r"D:\OSM_Russia\yekat_bbox.osm.pbf", r"D:\OSM_Russia\graph", "Yekaterinburg")
    else:
        run(r"D:\OSM_Russia\moscow_bbox.osm.pbf", r"D:\OSM_Russia\graph", "Moscow")
