"""Rebuild a complete, explicitly synthetic demand case and incoming road times.

python recalc_prepare.py --pbf <heilongjiang-261002.osm.pbf>
Only this preprocessing step needs pyosmium. Prepared gzip inputs are portable.
No straight-line fallback is allowed for missing directed paths.
"""
from __future__ import annotations
import argparse
import ast
from collections import defaultdict
import gzip
import hashlib
import json
import math
from pathlib import Path
import time
import zlib
import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import dijkstra
from scipy.spatial import cKDTree

BASE = Path(__file__).resolve().parents[1]
DRIVE = {"motorway", "motorway_link", "trunk", "trunk_link", "primary", "primary_link",
         "secondary", "secondary_link", "tertiary", "tertiary_link", "unclassified",
         "residential", "living_street", "service", "road"}


def load(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1048576), b""):
            h.update(block)
    return h.hexdigest()


def save_gzip(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    # Fixed gzip timestamp makes identical prepared inputs byte-reproducible.
    with path.open("wb") as raw:
        with gzip.GzipFile(fileobj=raw, mode="wb", mtime=0) as stream:
            stream.write(json.dumps(data, ensure_ascii=False, separators=(",", ":"), allow_nan=False).encode("utf-8"))


def directions(tags):
    value = tags.get("oneway", "").lower()
    if value == "-1":
        return (-1,)
    if value in ("yes", "true", "1"):
        return (1,)
    if value in ("no", "false", "0"):
        return (1, -1)
    if tags.get("junction") == "roundabout" or tags.get("highway") == "motorway":
        return (1,)
    return (1, -1)


def allowed(tags):
    if tags.get("highway") not in DRIVE:
        return False
    # More specific access permission overrides the general access tag.
    access = tags.get("motorcar", tags.get("motor_vehicle", tags.get("vehicle", tags.get("access", "yes"))))
    return access not in ("no", "private", "agricultural", "forestry")


def prepare(pbf, output):
    import osmium
    started = time.perf_counter()
    scene_path = BASE / "07_数据/scene_full.json"
    scene = load(scene_path)
    expanded_path = BASE / "07_数据/reach_expanded.json"
    expanded = load(expanded_path)["sites"]
    # Deduplicate by OSM ID, retaining the published parking coordinates.
    sites = {s["osm_id"]: dict(s) for s in expanded}
    for s in scene["parking"]:
        sites[s["osm_id"]] = dict(s)
    sites = [sites[k] for k in sorted(sites)]
    zones = scene["zones"]
    lon0 = float(np.mean([z["lon"] for z in zones]))
    lat0 = float(np.mean([z["lat"] for z in zones]))
    mx, my = math.pi / 180 * 6371000 * math.cos(math.radians(lat0)), math.pi / 180 * 6371000

    def xy(lon, lat):
        return ((lon-lon0)*mx, (lat-lat0)*my)

    # 30 km exterior buffer; routes leaving this extraction remain unverified.
    all_xy = np.array([xy(v["lon"], v["lat"]) for v in zones + sites])
    lower, upper = all_xy.min(axis=0)-30000, all_xy.max(axis=0)+30000

    class Roads(osmium.SimpleHandler):
        def __init__(self):
            super().__init__()
            self.nodes, self.edges = {}, {}
            self.ways = 0

        def way(self, way):
            tags = dict(way.tags)
            if not allowed(tags):
                return
            self.ways += 1
            default = {"motorway": 110, "trunk": 90, "primary": 70,
                       "secondary": 60, "tertiary": 50, "living_street": 20, "service": 20}
            speed = default.get(tags["highway"].replace("_link", ""), 40)
            raw = tags.get("maxspeed", "")
            try:
                v = float(raw.split()[0].split(";")[0])
                if "mph" in raw:
                    v *= 1.609344
                if 5 <= v <= 130:
                    speed = v
            except (ValueError, IndexError):
                pass
            for a, b in zip(way.nodes, list(way.nodes)[1:]):
                if not a.location.valid() or not b.location.valid():
                    continue
                pa, pb = np.array(xy(a.lon, a.lat)), np.array(xy(b.lon, b.lat))
                if np.any(pa < lower) or np.any(pa > upper) or np.any(pb < lower) or np.any(pb > upper):
                    continue
                self.nodes[a.ref], self.nodes[b.ref] = tuple(pa), tuple(pb)
                minutes = max(float(np.linalg.norm(pb-pa)) / 1000 / speed * 60, 1e-7)
                for direction in directions(tags):
                    edge = (a.ref, b.ref) if direction == 1 else (b.ref, a.ref)
                    self.edges[edge] = min(minutes, self.edges.get(edge, math.inf))

    roads = Roads()
    roads.apply_file(str(pbf), locations=True)
    ids = sorted(roads.nodes)
    index = {nid: i for i, nid in enumerate(ids)}
    coords = np.array([roads.nodes[nid] for nid in ids])
    tree = cKDTree(coords)
    r, c, values = [], [], []
    for (a, b), value in roads.edges.items():
        r.append(index[a]); c.append(index[b]); values.append(value)
    graph = coo_matrix((values, (r, c)), shape=(len(ids), len(ids))).tocsr()
    reverse_graph = graph.transpose().tocsr()
    print(f"Road graph: {len(ids)} nodes / {graph.nnz} directed edges", flush=True)
    z_xy = np.array([xy(z["lon"], z["lat"]) for z in zones])
    s_xy = np.array([xy(s["lon"], s["lat"]) for s in sites])
    z_dist, z_node = tree.query(z_xy)
    s_dist, s_node = tree.query(s_xy)
    reach = [[] for _ in zones]
    max_minutes, max_connector = 18.0, 300.0
    for j in range(len(sites)):
        if s_dist[j] > max_connector:
            continue
        # From station in REVERSED graph gives zone -> station in original graph.
        incoming = dijkstra(reverse_graph, directed=True, indices=int(s_node[j]), limit=max_minutes)
        times = incoming[z_node] + (z_dist + s_dist[j]) / 1000 / 10 * 60
        for i in np.flatnonzero((times <= max_minutes) & (z_dist <= max_connector)):
            reach[int(i)].append([j, round(float(times[i]), 8)])
        if j % 200 == 0:
            print(f"Incoming routing {j}/{len(sites)}", flush=True)
    params_path = BASE / "04_计算结果/params_final.json"
    params = load(params_path)
    summary_path = BASE / "07_数据/demand_5cat_摘要.json"
    summary = load(summary_path)
    scales = ast.literal_eval(summary["scale_preview"])
    spatial = ast.literal_eval(summary["spatial_mode_preview"])
    old_case_path = BASE / "04_计算结果/city_case.json"
    old_case = load(old_case_path)
    temporal = defaultdict(lambda: np.zeros(6))
    for _, g, hb, count in old_case["reqs"]:
        temporal[g][hb] += count
    temporal = {g: (v / v.sum()).tolist() for g, v in temporal.items()}
    pop = np.array([z["pop_weight"] for z in zones], dtype=float)
    road = np.array([z["total_length_m"] for z in zones], dtype=float)
    pop /= pop.sum(); road /= road.sum()
    region_path = BASE / "04_计算结果/ev_regions_v2.json"
    region_map = {int(z): i for i, part in enumerate(load(region_path)["regions"]) for z in part}
    groups, demand = {}, []
    for g in ("private", "taxi", "municipal", "corporate"):
        source = params["user_categories"][g]
        energy = scales[g] * source["daily_km"] * source["kwh_km"] * source["pub"]
        groups[g] = {"vehicles": scales[g], "daily_kwh": energy,
                     "kwh_per_request": source["kwh_sess"],
                     "daily_requests": energy / source["kwh_sess"],
                     "profile": temporal[g], "spatial_proxy": spatial[g]}
    zone_records = []
    for i, z in enumerate(zones):
        zid = int(z["taz_id"])
        zone_records.append({"id": zid, "lon": z["lon"], "lat": z["lat"],
            "region": region_map.get(zid, -1), "connector_m": float(z_dist[i]),
            "daily_requests": {g: v["daily_requests"] * float(road[i] if spatial[g] == "road_density" else pop[i])
                               for g, v in groups.items()}})
    spatial_tree = cKDTree(z_xy)
    _, nearest_zone = spatial_tree.query(s_xy)
    parking_ids = {p["osm_id"] for p in scene["parking"]}
    site_records = [{"id": s["osm_id"], "lon": s["lon"], "lat": s["lat"],
                     "kind": s.get("kind", "parking"), "region": zone_records[int(nearest_zone[j])]["region"],
                     "region_assignment": "nearest_taz_centroid_not_verified_polygon",
                     "feeder": zlib.crc32(s["osm_id"].encode()) % 4,
                     "base_parking": s["osm_id"] in parking_ids,
                     "connector_m": float(s_dist[j]), "eligibility": "scenario_not_construction_permission"}
                    for j, s in enumerate(sites)]
    normalized_reach = [sorted(arcs, key=lambda x: (x[1], x[0])) for arcs in reach]
    metadata = {
        "schema": "harbin-capacity-recalc-v1", "base_year": 2025,
        "source_commit": "aae289a5adbffbfa509c5584f9bf61ffe81c0cf0",
        "demand_status": "reconstructed_scenario_NOT_original_missing_full_demand",
        "road_time_status": "OSM_estimated_free_flow_NOT_observed_travel_time",
        "scope": "single_year_4h_fluid_workload_no_queue_or_dwell_guarantee",
        "pbf_file": pbf.name, "pbf_sha256": digest(pbf),
        "sources": {str(p.relative_to(BASE)): digest(p) for p in
                    (scene_path, expanded_path, params_path, summary_path, old_case_path, region_path)},
        "graph_nodes": len(ids), "graph_edges": graph.nnz, "graph_buffer_m": 30000,
        "road_projection": {"lon0": lon0, "lat0": lat0, "method": "local_equirectangular"},
        "turn_restrictions": "not_modelled", "connector_status": "straight_snap_proxy_NOT_verified_entrance",
        "max_minutes": max_minutes, "max_connector_m": max_connector, "bin_hours": 4,
        "profiles_source": "class-normalized_4h_profiles_from_published_filtered_city_case",
        "unassigned_zone_ids": [z["id"] for z in zone_records if z["region"] == -1],
        "bus": "4500 vehicles listed separately; no bus requests or scheduling in this model",
        "existing_station_capacity": "none provided; greenfield scenario only",
        "grid": "4 synthetic feeders, stable CRC32(OSM ID) modulo 4, 6000 kW each; not actual wiring",
        "osm_attribution": "OpenStreetMap contributors, ODbL 1.0, https://www.openstreetmap.org/copyright",
    }
    prepared = {"metadata": metadata, "groups": groups, "params": params,
                "zones": zone_records, "sites": site_records, "reach_all": normalized_reach}
    save_gzip(output, prepared)
    print(json.dumps({"output": output.name, "zones": len(zones), "sites": len(sites),
        "reachable_zones": sum(bool(a) for a in reach), "arcs": sum(map(len, reach)),
        "requests_per_day": sum(v["daily_requests"] for v in groups.values()),
        "kwh_per_day": sum(v["daily_kwh"] for v in groups.values()),
        "seconds": time.perf_counter()-started}, ensure_ascii=False), flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--pbf", type=Path, required=True)
    parser.add_argument("--output", type=Path, default=BASE / "07_数据/recalc_20261006.json.gz")
    args = parser.parse_args()
    prepare(args.pbf, args.output)
