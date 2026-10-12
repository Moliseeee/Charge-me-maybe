"""Place full-size illustrative station plots without altering source site identities.

Only the standard library is used. Coordinates in scene.json are east/north metres;
UE coordinates are east/south centimetres. The rectangle includes the 9 cm curb
overhang and the asymmetric local Y centre from LabStationInterior.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EPS = 1e-8
GRID_M = 50.0
BUILDING_CLEARANCE_M = 0.25
Point = tuple[float, float]


def cross(a: Point, b: Point, c: Point) -> float:
    return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])


def point_segment_distance(p: Point, a: Point, b: Point) -> float:
    dx, dy = b[0] - a[0], b[1] - a[1]
    den = dx * dx + dy * dy
    t = max(0.0, min(1.0, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / den)) if den else 0.0
    return math.hypot(p[0] - a[0] - t * dx, p[1] - a[1] - t * dy)


def on_segment(p: Point, a: Point, b: Point) -> bool:
    return point_segment_distance(p, a, b) <= EPS


def segments_intersect(a: Point, b: Point, c: Point, d: Point) -> bool:
    ab_c, ab_d, cd_a, cd_b = cross(a, b, c), cross(a, b, d), cross(c, d, a), cross(c, d, b)
    if ((ab_c > EPS and ab_d < -EPS) or (ab_c < -EPS and ab_d > EPS)) and \
       ((cd_a > EPS and cd_b < -EPS) or (cd_a < -EPS and cd_b > EPS)):
        return True
    return any(on_segment(p, u, v) for p, u, v in ((a, c, d), (b, c, d), (c, a, b), (d, a, b)))


def segment_distance(a: Point, b: Point, c: Point, d: Point) -> float:
    if segments_intersect(a, b, c, d):
        return 0.0
    return min(point_segment_distance(a, c, d), point_segment_distance(b, c, d),
               point_segment_distance(c, a, b), point_segment_distance(d, a, b))


def edges(poly: list[Point]):
    return zip(poly, poly[1:] + poly[:1])


def point_in_polygon(p: Point, poly: list[Point]) -> bool:
    inside = False
    for a, b in edges(poly):
        if on_segment(p, a, b):
            return True
        if (a[1] > p[1]) != (b[1] > p[1]):
            if p[0] < a[0] + (p[1] - a[1]) * (b[0] - a[0]) / (b[1] - a[1]):
                inside = not inside
    return inside


def polygons_intersect(a: list[Point], b: list[Point]) -> bool:
    return any(segments_intersect(u, v, w, x) for u, v in edges(a) for w, x in edges(b)) or \
        point_in_polygon(a[0], b) or point_in_polygon(b[0], a)


def segment_polygon_distance(a: Point, b: Point, poly: list[Point]) -> float:
    if point_in_polygon(a, poly) or point_in_polygon(b, poly):
        return 0.0
    return min(segment_distance(a, b, c, d) for c, d in edges(poly))


def bounds(poly: list[Point], padding: float = 0.0) -> tuple[float, float, float, float]:
    return (min(p[0] for p in poly) - padding, min(p[1] for p in poly) - padding,
            max(p[0] for p in poly) + padding, max(p[1] for p in poly) + padding)


def boxes_overlap(a, b) -> bool:
    return a[0] <= b[2] + EPS and a[2] + EPS >= b[0] and a[1] <= b[3] + EPS and a[3] + EPS >= b[1]


def polygon_area(poly: list[Point]) -> float:
    return abs(sum(a[0] * b[1] - b[0] * a[1] for a, b in edges(poly))) / 2.0


def read_points(raw, *, minimum: int, label: str, strip_closure: bool = True) -> list[Point]:
    points = []
    for item in raw:
        if len(item) < 2:
            raise ValueError(f"{label}: invalid point")
        p = float(item[0]), float(item[1])
        if not all(math.isfinite(v) for v in p):
            raise ValueError(f"{label}: non-finite coordinate")
        if not points or math.dist(points[-1], p) > EPS:
            points.append(p)
    if strip_closure and len(points) > 1 and math.dist(points[0], points[-1]) <= EPS:
        points.pop()
    if len(points) < minimum:
        raise ValueError(f"{label}: needs {minimum} distinct points")
    return points


def hull(points: list[Point]) -> list[Point]:
    points = sorted(set(points))
    if len(points) <= 2:
        return points
    lower, upper = [], []
    for p in points:
        while len(lower) > 1 and cross(lower[-2], lower[-1], p) <= EPS:
            lower.pop()
        lower.append(p)
    for p in reversed(points):
        while len(upper) > 1 and cross(upper[-2], upper[-1], p) <= EPS:
            upper.pop()
        upper.append(p)
    return lower[:-1] + upper[:-1]


def minimum_rectangle_angle(poly: list[Point]) -> float:
    convex = hull(poly)
    candidates = []
    for a, b in edges(convex):
        theta = math.atan2(b[1] - a[1], b[0] - a[0])
        ct, st = math.cos(theta), math.sin(theta)
        xs = [ct * p[0] + st * p[1] for p in convex]
        ys = [-st * p[0] + ct * p[1] for p in convex]
        candidates.append(((max(xs) - min(xs)) * (max(ys) - min(ys)), theta % math.pi))
    return min(candidates)[1]


def rectangle(center: Point, theta: float, half_width: float, half_depth: float) -> list[Point]:
    ct, st = math.cos(theta), math.sin(theta)
    return [(center[0] + ct * x - st * y, center[1] + st * x + ct * y)
            for x, y in ((-half_width, -half_depth), (half_width, -half_depth),
                         (half_width, half_depth), (-half_width, half_depth))]


def rectangle_fits(poly: list[Point], container: list[Point]) -> bool:
    # Corners alone are insufficient for a concave parking polygon. Split each
    # rectangle edge at all container crossings and check every open subsegment.
    if not all(point_in_polygon(p, container) for p in poly):
        return False
    for a, b in edges(poly):
        dx, dy = b[0] - a[0], b[1] - a[1]
        den_len = dx * dx + dy * dy
        splits = [0.0, 1.0]
        for c, d in edges(container):
            ex, ey = d[0] - c[0], d[1] - c[1]
            den = dx * ey - dy * ex
            if abs(den) > EPS:
                t = ((c[0] - a[0]) * ey - (c[1] - a[1]) * ex) / den
                u = ((c[0] - a[0]) * dy - (c[1] - a[1]) * dx) / den
                if -EPS <= t <= 1 + EPS and -EPS <= u <= 1 + EPS:
                    splits.append(max(0.0, min(1.0, t)))
            elif abs(cross(a, b, c)) <= EPS:
                for p in (c, d):
                    t = ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / den_len
                    if 0 <= t <= 1:
                        splits.append(t)
        splits = sorted(set(splits))
        if any(not point_in_polygon((a[0] + (l + r) / 2 * dx, a[1] + (l + r) / 2 * dy), container)
               for l, r in zip(splits, splits[1:])):
            return False
    return True


class Obstacles:
    def __init__(self, scene: dict, road_clearance: float):
        self.buildings, self.roads, self.index = [], [], {}
        for row in scene["buildings"]:
            poly = read_points(row["points"], minimum=3, label=row["id"])
            box = bounds(poly, BUILDING_CLEARANCE_M)
            self.buildings.append((row["id"], poly, box))
            self._index("building", len(self.buildings) - 1, box)
        for row in scene["roads"]:
            points = read_points(row["points"], minimum=2, label=row["id"], strip_closure=False)
            width = float(row["width"])
            if not math.isfinite(width) or width < 0:
                raise ValueError(f"{row['id']}: invalid road width")
            radius = width / 2 + road_clearance
            for i, (a, b) in enumerate(zip(points, points[1:])):
                box = bounds([a, b], radius)
                self.roads.append((f"{row['id']}:{i}", a, b, radius, box))
                self._index("road", len(self.roads) - 1, box)

    def _cells(self, box):
        return ((x, y) for x in range(math.floor(box[0] / GRID_M), math.floor(box[2] / GRID_M) + 1)
                for y in range(math.floor(box[1] / GRID_M), math.floor(box[3] / GRID_M) + 1))

    def _index(self, kind, i, box):
        for cell in self._cells(box):
            self.index.setdefault(cell, []).append((kind, i))

    def clear(self, poly: list[Point]) -> bool:
        box = bounds(poly)
        nearby = {item for cell in self._cells(box) for item in self.index.get(cell, ())}
        for kind, i in nearby:
            if kind == "building":
                _, other, other_box = self.buildings[i]
                if boxes_overlap(box, other_box):
                    if polygons_intersect(poly, other) or any(segment_polygon_distance(a, b, poly) <= BUILDING_CLEARANCE_M + EPS
                                                              for a, b in edges(other)):
                        return False
            else:
                _, a, b, radius, other_box = self.roads[i]
                if boxes_overlap(box, other_box) and segment_polygon_distance(a, b, poly) <= radius + EPS:
                    return False
        return True


def clamp(value, low, high):
    return max(low, min(high, value))


def layout_envelope(site_id: str, documents: list[tuple[Path, dict]]) -> dict:
    variants = []
    for path, doc in documents:
        station = doc.get("stations", {}).get(site_id)
        if station is None:
            raise ValueError(f"{path.name}: missing station {site_id}")
        layout = station.get("layout", {})
        count = len(station["bays"]) if "bays" in station else int(layout.get("fast_count", 0)) + int(layout.get("slow_count", 0))
        count = clamp(count, 0, 32)
        columns = clamp(count if count <= 8 else math.ceil(count / 2), 1, 16)
        queue = clamp(int(layout.get("queue_capacity", 6)), 0, 16)
        bay_width = clamp(float(layout.get("bay_width_m", 2.8)) * 100, 250, 360)
        bay_length = clamp(float(layout.get("bay_length_m", 5.4)) * 100, 500, 650)
        aisle = clamp(float(layout.get("aisle_width_m", 6.0)) * 100, 550, 800)
        width = max(2800, columns * bay_width + 1500, math.ceil(queue / 2) * 510 + 800)
        north = aisle / 2 + bay_length + 410
        south = -(aisle / 2 + bay_length + 350) - (320 if queue > 1 else 0) - 250
        variants.append({"file": path.name, "bay_count": count, "columns": columns, "queue_capacity": queue,
                         "bay_width_cm": bay_width, "bay_length_cm": bay_length, "aisle_width_cm": aisle,
                         "site_width_cm": width, "north_cm": north, "south_cm": south})
    width = max(v["site_width_cm"] for v in variants)
    north = max(v["north_cm"] for v in variants)
    south = min(v["south_cm"] for v in variants)
    return {"site_width_cm": width, "site_depth_cm": north - south, "north_cm": north, "south_cm": south,
            "local_center_cm": [0.0, (north + south) / 2, 0.0],
            "half_width_m": (width / 2 + 9) / 100, "half_depth_m": ((north - south) / 2 + 9) / 100,
            "curb_overhang_cm": 9.0, "variants": variants}


def yaw_candidates(site: dict, obstacles: Obstacles) -> tuple[list[float], str]:
    source = tuple(map(float, site["centre"]))
    if len(site.get("points", [])) >= 3:
        theta = minimum_rectangle_angle(read_points(site["points"], minimum=3, label=site["id"]))
        origin = "source parking polygon minimum-area bounding rectangle axes"
    else:
        _, a, b, _, _ = min(obstacles.roads, key=lambda r: point_segment_distance(source, r[1], r[2]))
        theta = math.atan2(b[1] - a[1], b[0] - a[0]) % math.pi
        origin = "nearest source road segment axes; source site is a point"
    axes = [theta % math.pi, (theta + math.pi / 2) % math.pi]
    # A 180 degree flip leaves the safety rectangle unchanged. Prefer the sign
    # whose UE yaw faces the default city camera, without accepting a larger
    # offset merely for presentation direction.
    angles = [a - math.pi for a in axes]
    return sorted(angles, key=lambda a: abs(-math.degrees(a) - 180.0)), origin


def search(source: Point, angles: list[float], half_width: float, half_depth: float,
           obstacles: Obstacles, maximum: float, container: list[Point] | None):
    # One metre radial resolution; each ring's chord spacing is <= one metre.
    # This makes the chosen candidate nearest on the stated sampled search, not
    # an unsupported claim of a globally exact continuous optimum.
    if container:
        if polygon_area(container) + EPS < 4 * half_width * half_depth:
            return None, 0
        maximum = min(maximum, max(math.dist(source, p) for p in container))
    tested = 0
    found = None
    for ring in range(math.ceil(maximum) + 1):
        radius = min(float(ring), maximum)
        sample_count = max(1, math.ceil(2 * math.pi * radius))
        for i in range(sample_count):
            angle = i * 2 * math.pi / sample_count
            center = source[0] + radius * math.cos(angle), source[1] + radius * math.sin(angle)
            for theta in angles:
                tested += 1
                poly = rectangle(center, theta, half_width, half_depth)
                if container is not None and not rectangle_fits(poly, container):
                    continue
                if obstacles.clear(poly):
                    found = center, theta
                    break
            if found:
                break
        if found:
            break
    if found is None:
        return None, tested
    center, theta = found
    # Local refinement keeps the final orientation fixed and respects the same
    # full-size rectangle, obstacle checks, parking containment and 200 m cap.
    for step in (0.5, 0.1, 0.02):
        while True:
            candidates = [(center[0] + dx * step, center[1] + dy * step)
                          for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1), (-1, -1), (-1, 1), (1, -1), (1, 1))]
            candidates.sort(key=lambda p: math.dist(p, source))
            better = None
            for candidate in candidates:
                if math.dist(candidate, source) >= math.dist(center, source) - EPS or math.dist(candidate, source) > maximum + EPS:
                    continue
                tested += 1
                poly = rectangle(candidate, theta, half_width, half_depth)
                if (container is None or rectangle_fits(poly, container)) and obstacles.clear(poly):
                    better = candidate
                    break
            if better is None:
                break
            center = better
    return (center, theta), tested


def local_point(p: Point, center: Point, theta: float) -> Point:
    x, y = p[0] - center[0], p[1] - center[1]
    return math.cos(theta) * x + math.sin(theta) * y, -math.sin(theta) * x + math.cos(theta) * y


def clip_segment_box(a: Point, b: Point, hx: float, hy: float) -> bool:
    # Independent slab intersection, including collinear contact and endpoints.
    low, high = 0.0, 1.0
    for start, finish, half in ((a[0], b[0], hx), (a[1], b[1], hy)):
        delta = finish - start
        if abs(delta) <= EPS:
            if start < -half - EPS or start > half + EPS:
                return False
        else:
            near, far = sorted(((-half - start) / delta, (half - start) / delta))
            low, high = max(low, near), min(high, far)
            if low > high + EPS:
                return False
    return True


def winding_contains(p: Point, poly: list[Point]) -> bool:
    winding = 0
    for a, b in edges(poly):
        if on_segment(p, a, b):
            return True
        if a[1] <= p[1] < b[1] and cross(a, b, p) > 0:
            winding += 1
        elif b[1] <= p[1] < a[1] and cross(a, b, p) < 0:
            winding -= 1
    return winding != 0


def segment_box_distance(a: Point, b: Point, hx: float, hy: float) -> float:
    if clip_segment_box(a, b, hx, hy):
        return 0.0
    def point_box(p):
        return math.hypot(max(abs(p[0]) - hx, 0), max(abs(p[1]) - hy, 0))
    return min(point_box(a), point_box(b),
               *(point_segment_distance(p, a, b) for p in ((-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy))))


def independent_validation(center: Point, theta: float, hx: float, hy: float, obstacles: Obstacles) -> dict:
    # Fresh full traversal, no spatial index and no primary polygon collision
    # predicate. It catches enclosed small buildings, box-inside-building cases,
    # edge crossings and road endpoint disks, not merely corner containment.
    building_hits, road_hits = [], []
    nearest_building, nearest_road = math.inf, math.inf
    corners = [(-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy)]
    for identity, poly, _ in obstacles.buildings:
        local = [local_point(p, center, theta) for p in poly]
        crossing = any(clip_segment_box(a, b, hx, hy) for a, b in edges(local))
        contained = any(winding_contains(p, local) for p in corners)
        if crossing or contained:
            building_hits.append(identity)
            nearest_building = 0.0
        else:
            nearest_building = min(nearest_building, *(segment_box_distance(a, b, hx, hy) for a, b in edges(local)))
    for identity, a, b, radius, _ in obstacles.roads:
        distance = segment_box_distance(local_point(a, center, theta), local_point(b, center, theta), hx, hy) - radius
        nearest_road = min(nearest_road, distance)
        if distance <= EPS:
            road_hits.append(identity)
    return {"passed": not building_hits and not road_hits and nearest_building > BUILDING_CLEARANCE_M - EPS,
            "method": "full traversal; local slab/winding/segment-box distance",
            "buildings_checked": len(obstacles.buildings), "road_segments_checked": len(obstacles.roads),
            "building_intersections": building_hits, "road_buffer_intersections": road_hits,
            "minimum_building_gap_m": nearest_building if math.isfinite(nearest_building) else None,
            "minimum_road_buffer_gap_m": nearest_road if math.isfinite(nearest_road) else None}


def self_test() -> int:
    box = rectangle((0, 0), 0, 2, 1)
    cases = [
        polygons_intersect(box, [(-0.1, -0.1), (0.1, -0.1), (0.1, 0.1), (-0.1, 0.1)]),
        polygons_intersect(box, rectangle((0, 0), 0, 10, 10)),
        polygons_intersect(box, rectangle((2, 0), math.pi / 4, 1, 1)),
        not polygons_intersect(box, rectangle((10, 10), math.pi / 7, 1, 1)),
        segments_intersect((0, 0), (4, 0), (1, 0), (2, 0)),
        not segments_intersect((0, 0), (1, 0), (2, 0), (4, 0)),
        abs(segment_box_distance((2.5, 1.5), (3, 2), 2, 1) - math.sqrt(0.5)) < EPS,
        abs(segment_polygon_distance((2.5, 1.5), (3, 2), box) - math.sqrt(0.5)) < EPS,
        clip_segment_box((-3, 0), (3, 0), 2, 1),
        clip_segment_box((0, 0), (0, 0), 2, 1),
        not clip_segment_box((3, 0), (3, 0), 2, 1),
        rectangle_fits(box, rectangle((0, 0), 0, 3, 2)),
        not rectangle_fits(box, [(-3, -2), (3, -2), (3, 2), (0.5, 2), (0.5, 0), (-0.5, 0), (-0.5, 2), (-3, 2)]),
    ]
    if not all(cases):
        raise AssertionError(f"geometry self-test failed: {[i + 1 for i, result in enumerate(cases) if not result]}")
    return len(cases)


def build(scene: dict, documents: list[tuple[Path, dict]], road_clearance: float, maximum: float) -> dict:
    obstacles = Obstacles(scene, road_clearance)
    placements = {}
    for site in sorted(scene["sites"], key=lambda s: s["id"]):
        identity = site["id"]
        source = tuple(map(float, site["centre"]))
        envelope = layout_envelope(identity, documents)
        hx, hy = envelope["half_width_m"], envelope["half_depth_m"]
        angles, angle_source = yaw_candidates(site, obstacles)
        parking = read_points(site["points"], minimum=3, label=identity) if site.get("points") else None
        result, parking_tested = search(source, angles, hx, hy, obstacles, maximum, parking) if parking else (None, 0)
        strategy = "source_parking_polygon"
        warnings = ["Illustrative rendering placement only; not a surveyed facility location or a construction/land-use approval.",
                    "Source site identity, centre, planning results and site routing coordinates are unchanged."]
        if result is None:
            strategy = "nearby_clear_illustrative_plot"
            warnings.append("Full-size station plot does not fit unobstructed inside the supplied source parking polygon." if parking
                            else "Source is an OSM parking point; no surveyed parking boundary is available.")
            result, fallback_tested = search(source, angles, hx, hy, obstacles, maximum, None)
        else:
            fallback_tested = 0
        z = 20.0 if site.get("owner") == "N" else 10.0
        record = {"site_id": identity, "source_osm_id": site.get("osm_id"), "status": "blocked" if result is None else "placed",
                  "source_center_m": list(source), "source_center_ue_cm": [source[0] * 100, -source[1] * 100, 0.0],
                  "placement_strategy": strategy, "yaw_source": angle_source, "layout_envelope": envelope,
                  "search": {"maximum_offset_m": maximum, "radial_step_m": 1.0, "maximum_chord_spacing_m": 1.0,
                             "local_refinement_m": 0.02, "parking_candidates_tested": parking_tested,
                  "fallback_candidates_tested": fallback_tested}, "warnings": warnings,
                  "footprint_warning": "Static rectangle covers station props and curb overhang. Illustrative departure paths extend outside it; exterior road access and vehicle dynamics are not validated.",
                  "departure_vehicle_extent_left_m": 6.18, "departure_visual_extent_left_m": 6.40}
        if result:
            center, theta = result
            validation = independent_validation(center, theta, hx, hy, obstacles)
            if not validation["passed"]:
                raise AssertionError(f"{identity}: independent validation rejected placement: {validation}")
            local_y = envelope["local_center_cm"][1]
            yaw = -math.degrees(theta)
            ue_center = [center[0] * 100, -center[1] * 100, z]
            # Actor-local asymmetric footprint centre is rotated in UE space.
            actor = [ue_center[0] - math.sin(theta) * local_y,
                     ue_center[1] - math.cos(theta) * local_y, z]
            offset = center[0] - source[0], center[1] - source[1]
            footprint = rectangle(center, theta, hx, hy)
            record.update({"placement_center_m": list(center), "placement_center_ue_cm": ue_center,
                           "actor_location_ue_cm": actor, "yaw_deg": yaw, "source_width_axis_deg": math.degrees(theta),
                           "offset_m": list(offset), "offset_distance_m": math.hypot(*offset),
                           "footprint": {"corners_m": [list(p) for p in footprint],
                                         "corners_ue_cm": [[p[0] * 100, -p[1] * 100, z] for p in footprint],
                                         "width_m": hx * 2, "depth_m": hy * 2,
                                         "inside_source_parking_polygon": bool(parking and rectangle_fits(footprint, parking))},
                           "validation": validation})
            if math.hypot(*offset) > 0.01:
                record["warnings"].append(f"Display plot centre is offset {math.hypot(*offset):.2f} m from the preserved source site centre.")
        else:
            record["warnings"].append(f"BLOCKED: no collision-free full-size sampled placement within {maximum:g} m; do not place an overlapping plot.")
        placements[identity] = record
        print(f"{identity}: {record['status']} / {strategy} / offset={record.get('offset_distance_m', float('nan')):.2f} m", flush=True)
    return {"schema_version": 1, "purpose": "fixed full-size illustrative station rendering placement",
            "coordinate_system": {"source": "scene local east/north metres", "ue": "x=east*100, y=-north*100; centimetres",
                                  "yaw_deg": "Unreal yaw; physical plot centre is independent of asymmetric actor-local origin"},
            "constraints": {"source_buildings_preserved": True, "source_roads_preserved": True,
                            "vehicle_scale_preserved": True, "road_clearance_m": road_clearance,
                            "building_clearance_m": BUILDING_CLEARANCE_M,
                            "road_buffer": "each polyline segment capsule including both endpoint disks; width/2 + clearance",
                            "maximum_display_offset_m": maximum, "touching_counts_as_intersection": True},
            "verification": {"geometry_self_tests_passed": self_test(), "all_placed_sites_independently_clear":
                             all(p["validation"]["passed"] for p in placements.values() if p["status"] == "placed"),
                             "placed_count": sum(p["status"] == "placed" for p in placements.values()),
                             "blocked_sites": [k for k, p in placements.items() if p["status"] == "blocked"]},
            "stations": placements}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--scene", type=Path, default=ROOT / "output/scene.json")
    parser.add_argument("--sessions-dir", type=Path, default=ROOT / "output")
    parser.add_argument("--output", type=Path, default=ROOT / "output/station_placements.json")
    parser.add_argument("--road-clearance-m", type=float, default=1.0)
    parser.add_argument("--max-offset-m", type=float, default=200.0)
    args = parser.parse_args()
    if not 0 <= args.road_clearance_m <= 20 or not 0 < args.max_offset_m <= 200:
        parser.error("road clearance must be 0..20 m; maximum offset must be >0 and <=200 m")
    self_test()
    paths = sorted(args.sessions_dir.glob("station_demo_*.json"))
    if not paths:
        parser.error("no station_demo_*.json session files found")
    scene_bytes = args.scene.read_bytes()
    documents = [(path, json.loads(path.read_text(encoding="utf-8"))) for path in paths]
    output = build(json.loads(scene_bytes), documents, args.road_clearance_m, args.max_offset_m)
    output["sources"] = {"scene": str(args.scene.resolve()), "scene_sha256": hashlib.sha256(scene_bytes).hexdigest(),
                         "session_files": [{"name": path.name, "sha256": hashlib.sha256(path.read_bytes()).hexdigest()} for path in paths]}
    if args.scene.read_bytes() != scene_bytes:
        raise RuntimeError("source scene changed during placement generation; rerun against a stable source")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(output, ensure_ascii=False, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    print(f"Wrote {args.output}; verification={output['verification']}")
    return 2 if output["verification"]["blocked_sites"] else 0


if __name__ == "__main__":
    raise SystemExit(main())
