"""Verify native Slate clicks and live object labels in the packaged station.

Inputs must come from -LabStationObjectQA. No synthetic screenshot, projected
label or ray hit is produced here: identities and values are checked against
the independent source sessions and network replay, while the native capture
records establish the real interaction and painted label layout.
"""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from verify_station_click import check_interior, close, evidence, number, png_info, require
from verify_station_display import expected
from lab.common import OUT, read, sha256
from lab.station_detail import validate_demo

BUILD_ID = "station-objects-20261009"
# Names and fixtures are fixed so an incomplete or accidentally stale native
# run cannot pass by presenting only its successful captures.
VIEWS = (
    # capture, inside, site, minute, native click key, resolved object action
    ("objects-before", False, None, 583., None, None),
    ("objects-overview", True, "s0", 583., "interior:overview", "interior:overview"),
    ("objects-label-charger", True, "s0", 583.,
     "label:interior:charger:s0_fast_1", "interior:charger:s0_fast_1"),
    ("objects-label-vehicle", True, "s0", 583.,
     "label:interior:vehicle:s0_v0004", "interior:vehicle:s0_v0004"),
    ("objects-model-charger", True, "s0", 583.,
     "model:interior:charger:s0_fast_1", "interior:charger:s0_fast_1"),
    ("objects-model-vehicle", True, "s0", 583.,
     "model:interior:vehicle:s0_v0004", "interior:vehicle:s0_v0004"),
    ("objects-time-change", True, "s0", 596., None, None),
    ("objects-rewind", True, "s0", 530., None, None),
    ("objects-departure", True, "s0", 610., "interior:overview", "interior:overview"),
    ("objects-session-switch", True, "s0", 583., None, None),
    ("objects-bus-model", False, "s0", 583., "model:bus", "bus"),
    ("objects-bus-label", False, "s0", 583., "label:bus", "bus"),
    ("objects-return", False, None, 583., "interior:exit", "interior:exit"),
)


def vector(value, name, field, count=3):
    require(isinstance(value, list) and len(value) == count, name,
            f"{field} must contain {count} coordinates")
    return [number(item, name, f"{field}[{index}]")
            for index, item in enumerate(value)]


def rect(value, name, field):
    result = vector(value, name, field, 4)
    require(result[0] < result[2] and result[1] < result[3], name,
            f"{field} has a nonpositive size")
    return result


def active_reserved(layout, name):
    """Only painted panels reserve space; collapsed panels have empty rectangles.

    Older packages always paint left/right. Scheme 1 exports additional drawer
    and rail bounds, and an empty right rectangle when its inspector is closed.
    Check the full set without treating a collapsed panel as a visible obstacle.
    """
    result = {}
    for field in ("left", "right", "rail", "directory", "inspector",
                  "timeline", "mini_map"):
        if field not in layout:
            continue
        bounds = vector(layout[field], name, f"layout.{field}", 4)
        require(bounds[0] <= bounds[2] and bounds[1] <= bounds[3], name,
                f"layout.{field} has inverted bounds")
        if bounds[0] < bounds[2] and bounds[1] < bounds[3]:
            result[field] = bounds
    return result


def contains(box, point, tolerance=.05):
    return (box[0] - tolerance <= point[0] <= box[2] + tolerance
            and box[1] - tolerance <= point[1] <= box[3] + tolerance)


def overlaps(a, b, tolerance=.05):
    return (a[0] < b[2] - tolerance and b[0] < a[2] - tolerance
            and a[1] < b[3] - tolerance and b[1] < a[3] - tolerance)


def object_identity(row, name, field):
    require(isinstance(row, dict), name, f"{field} must be an object")
    for key in ("key", "id"):
        require(isinstance(row.get(key), str) and row[key], name,
                f"{field}.{key} is missing")
    require(isinstance(row.get("vehicle"), bool), name,
            f"{field}.vehicle is missing")
    expected_key = f"interior:{'vehicle' if row['vehicle'] else 'charger'}:{row['id']}"
    require(row["key"] == expected_key, name, f"{field} identity/key mismatch")
    return row["key"]


def check_network(view, replay):
    """Read this capture's time from source arrays, including boundary tests."""
    name = view["view"]
    require(view.get("mode") == replay["mode"], name, "network mode changed")
    slot = int(number(view.get("minute"), name, "minute") / 30)
    stations = view.get("stations")
    require(isinstance(stations, dict) and set(stations) == set(replay["sites"]),
            name, "network station membership differs from authoritative replay")
    for site_id, observed in stations.items():
        source = replay["sites"][site_id]
        for field in ("ev", "grid", "waiting", "soc", "pv"):
            require(0 <= slot < len(source[field]), name, "network time outside source replay")
            close(observed.get(field), source[field][slot], name,
                  f"stations.{site_id}.{field}")
        assets = source["assets"]
        if not assets["grid_ready"] or not assets["active"]:
            require(observed.get("state") == source["construction_state"], name,
                    f"{site_id} construction state was fabricated")
    feeders = view.get("feeders")
    require(isinstance(feeders, dict) and set(feeders) == set(replay["feeders"]),
            name, "network feeder membership differs from source replay")
    for feeder_id, observed in feeders.items():
        source = replay["feeders"][feeder_id]
        close(observed.get("load"), source["load_kw"][slot], name,
              f"feeders.{feeder_id}.load")
        close(observed.get("capacity"), source["capacity_kw"], name,
              f"feeders.{feeder_id}.capacity")


def check_markers(view, station):
    name = view["view"]
    rows = view.get("interior_markers")
    require(isinstance(rows, list), name, "native actor object markers absent")
    _, bays, visible = expected(station, view["minute"])
    identities = {f"interior:charger:{identity}": False for identity in bays}
    identities.update({f"interior:vehicle:{identity}": True for identity in visible})
    markers = {}
    for index, row in enumerate(rows):
        field = f"interior_markers[{index}]"
        key = object_identity(row, name, field)
        require(key not in markers, name, "duplicate native actor marker")
        require(key in identities and row["vehicle"] is identities[key], name,
                "actor marker belongs to an absent or stale object")
        require(isinstance(row.get("label"), str) and row["label"], name,
                "actor marker's short identifier is absent")
        vector(row.get("anchor_cm"), name, f"{field}.anchor_cm")
        vector(row.get("hit_point_cm"), name, f"{field}.hit_point_cm")
        markers[key] = row
    require(set(markers) == set(identities), name,
            "native actor markers omit chargers/visible vehicles or retain departed objects")
    return markers


def label_reference(row, station, minute):
    """State and live values come from original integer vehicle sessions."""
    _, bay_states, vehicle_states = expected(station, minute)
    if not row["vehicle"]:
        bay = next(item for item in station["bays"] if item["id"] == row["id"])
        power = bay["power_kw"] if bay_states[row["id"]] == "正在充电" else 0.
        return {"state": bay_states[row["id"]], "power_kw": power,
                "nominal_power_kw": bay["power_kw"]}
    vehicle = next(item for item in station["vehicles"] if item["id"] == row["id"])
    start, end = vehicle["start_min"], vehicle["end_min"]
    fraction = min(1., max(0., (minute - start) / (end - start))) if end > start else float(minute >= end)
    energy = vehicle["initial_kwh"] + vehicle["delivered_kwh"] * fraction
    soc = energy / vehicle["battery_kwh"] * 100. if vehicle["battery_kwh"] > 0 else 0.
    waiting = min(vehicle["wait_min"], max(0., minute - vehicle["arrival_min"]))
    power = vehicle["power_kw"] if vehicle_states[row["id"]] == "正在充电" else 0.
    return {"state": vehicle_states[row["id"]], "soc_pct": soc,
            "wait_min": waiting, "power_kw": power}


def check_model_hit_regions(view, map_box, markers=None):
    """Labels must leave a real, visible model click area unobstructed.

    Native painting exports the projected collision hit points. This geometry
    check complements (and never replaces) the actual ray hits and Slate clicks.
    Legacy captures did not export the regions and remain verifiable as before.
    """
    name, layout = view["view"], view["layout"]
    near_view = (view.get("station_interior") is True
                 or view.get("camera", {}).get("distance_cm", math.inf) < 20000)
    required = view.get("build_id") == "dark-directory-20261012" and near_view
    regions = layout.get("object_hit_regions")
    require(regions is not None or not required, name,
            "new native build lacks projected model click regions")
    if regions is None:
        return []
    require(isinstance(regions, list), name,
            "projected model click regions must be an array")
    mini_map = (rect(layout["mini_map"], name, "layout.mini_map")
                if "mini_map" in layout else None)
    seen, result = set(), []
    for index, row in enumerate(regions):
        field = f"layout.object_hit_regions[{index}]"
        require(isinstance(row, dict), name, f"{field} must be an object")
        key = row.get("key")
        require(isinstance(key, str) and key and key not in seen, name,
                f"{field} identity is absent or duplicated")
        require(key == "bus" or markers is not None and key in markers, name,
                f"{field} references an absent native model")
        point = vector(row.get("point"), name, f"{field}.point", 2)
        bounds = rect(row.get("rect"), name, f"{field}.rect")
        require(contains(map_box, point), name,
                f"{field} projected model point leaves the current map")
        require(mini_map is None or not contains(mini_map, point), name,
                f"{field} projected model point is covered by the mini map")
        require(contains(bounds, point), name,
                f"{field} click reserve does not contain its model point")
        seen.add(key)
        result.append({"key": key, "point": point, "rect": bounds})
    return result


def check_bus_label(view, map_box, object_boxes=(), model_regions=()):
    """H01 is the original city bus, outside synthetic station membership."""
    name, layout = view["view"], view["layout"]
    bus = layout.get("bus_label")
    if bus is None:
        return None
    require(isinstance(bus, dict) and bus.get("key") == "bus", name,
            "nearby original H01 label has an invalid interaction identity")
    bus_box = rect(bus.get("rect"), name, "layout.bus_label.rect")
    bus_anchor = vector(bus.get("anchor"), name, "layout.bus_label.anchor", 2)
    require(contains(map_box, bus_box[:2]) and contains(map_box, bus_box[2:])
            and contains(map_box, bus_anchor), name,
            "nearby H01 label leaves the map/viewport")
    for reserved, bounds in active_reserved(layout, name).items():
        require(not overlaps(bus_box, bounds), name,
                f"nearby H01 label overlaps {reserved}")
    for other_key, bounds in object_boxes:
        require(not overlaps(bus_box, bounds), name,
                f"nearby H01 label overlaps {other_key}")
    for model in model_regions:
        require(not overlaps(bus_box, model["rect"]), name,
                f"nearby H01 label covers the physical model click area for {model['key']}")
    for field in ("caption", "state"):
        require(isinstance(bus.get(field), str) and bus[field], name,
                f"layout.bus_label.{field} is absent")
    require("H01" in bus["caption"], name,
            "original nearby bus label does not identify H01")
    if "bus_state" in view:
        require(bus["state"] == view["bus_state"], name,
                "nearby H01 label state differs from the actual city bus state")
    return {"key": "bus", "rect": bus_box, "anchor": bus_anchor,
            "caption": bus["caption"], "state": bus["state"]}


def check_layout(view, station, markers, capture):
    name = view["view"]
    layout = view.get("layout")
    require(isinstance(layout, dict), name, "painted Slate layout evidence absent")
    close(layout.get("viewport_width"), capture["width"], name,
          "layout.viewport_width", rel_tol=0)
    close(layout.get("viewport_height"), capture["height"], name,
          "layout.viewport_height", rel_tol=0)
    design_width = number(layout.get("design_width"), name, "layout.design_width")
    design_height = number(layout.get("design_height"), name, "layout.design_height")
    require(design_width > 0 and design_height > 0, name, "invalid Slate design size")
    map_box = rect(layout.get("map"), name, "layout.map")
    require(contains([0, 0, design_width, design_height], map_box[:2])
            and contains([0, 0, design_width, design_height], map_box[2:]), name,
            "map rectangle leaves the allocated Slate surface")
    labels, candidates = layout.get("object_labels", []), layout.get("object_candidates", [])
    model_regions = check_model_hit_regions(view, map_box, markers)
    if not view["station_interior"]:
        require(isinstance(labels, list) and isinstance(candidates, list), name,
                "map object label/candidate records must be arrays when present")
        require(not labels and not candidates and not view.get("interior_markers"), name,
                "map retains station object tags after returning")
        return {"label_count": 0, "candidate_count": 0, "labels": [],
                "model_hit_region_count": len(model_regions),
                "bus_label": check_bus_label(view, map_box, model_regions=model_regions)}
    require(isinstance(labels, list) and isinstance(candidates, list), name,
            "painted label/candidate records absent")
    require(station is not None and markers is not None, name, "station layout lacks source markers")
    protected = active_reserved(layout, name)
    require("timeline" in protected and "mini_map" in protected, name,
            "station view lacks its painted timeline or mini map")
    candidates_by_key = {}
    for index, row in enumerate(candidates):
        field = f"layout.object_candidates[{index}]"
        key = object_identity(row, name, field)
        require(key in markers, name, "projected label candidate references a stale actor marker")
        require(key not in candidates_by_key, name, "duplicate projected label candidate")
        anchor = vector(row.get("anchor"), name, f"{field}.anchor", 2)
        require(contains(map_box, anchor), name,
                "an offscreen/panel-covered object was treated as an onscreen label candidate")
        candidates_by_key[key] = row
    labels_by_key, painted_boxes, results = {}, [], []
    for index, row in enumerate(labels):
        field = f"layout.object_labels[{index}]"
        key = object_identity(row, name, field)
        require(key not in labels_by_key and key in candidates_by_key, name,
                "painted label is duplicated or has no onscreen actor candidate")
        require(row["vehicle"] is markers[key]["vehicle"], name,
                "painted label object type differs from actual actor")
        box = rect(row.get("rect"), name, f"{field}.rect")
        anchor = vector(row.get("anchor"), name, f"{field}.anchor", 2)
        require(contains(map_box, box[:2]) and contains(map_box, box[2:]), name,
                "label is clipped by map bounds or extends into a panel")
        for reserved, bounds in protected.items():
            require(not overlaps(box, bounds), name, f"label overlaps {reserved}")
        for other_key, bounds in painted_boxes:
            require(not overlaps(box, bounds), name, f"label overlaps {other_key}")
        for model in model_regions:
            require(not overlaps(box, model["rect"]), name,
                    f"label covers the physical model click area for {model['key']}")
        require(math.dist(anchor, candidates_by_key[key]["anchor"]) <= .2, name,
                "label leader anchor differs from its projected object")
        for text_field in ("caption", "state", "value"):
            require(isinstance(row.get(text_field), str) and row[text_field], name,
                    f"{field}.{text_field} is empty")
        reference = label_reference(row, station, view["minute"])
        require(row["state"] == reference["state"], name,
                f"{key} label state does not match source session time")
        short_state = {"排队等待": "排队", "正在充电": "充电", "充毕占位": "占位",
                       "驶入车位": "入位", "正在离场": "离场"}.get(reference["state"], reference["state"])
        caption = f"{'车' if row['vehicle'] else '桩'} {markers[key]['label']} · {short_state}"
        require(row["caption"] == caption, name,
                f"{key} painted caption does not identify its current model/state")
        value = (f"电量 {reference['soc_pct']:.0f}%" if row["vehicle"]
                 else f"{reference['power_kw']:.0f} / {reference['nominal_power_kw']:.0f} kW")
        require(row["value"] == value, name,
                f"{key} painted value differs from independent session values")
        # Numeric records must come from the values actually supplied to the
        # painted label, rather than merely copying a separate source object.
        metric = "soc_pct" if row["vehicle"] else "power_kw"
        close(row.get(metric), reference[metric], name,
              f"{field}.{metric}", abs_tol=.001)
        require(isinstance(row.get("selected"), bool), name, "label selection flag absent")
        require(row["selected"] is (row["id"] == view.get("interior_selection")), name,
                "painted label selection does not match the actual selected object")
        painted_boxes.append((key, box))
        labels_by_key[key] = row
        results.append({"key": key, "rect": box, "anchor": anchor, **reference,
                        "caption": row["caption"], "value": row["value"],
                        "selected": row["selected"]})
    require(set(labels_by_key) == set(candidates_by_key), name,
            "one or more onscreen objects has no painted/clickable small label")
    require(labels, name, "station view has no visible object labels")
    return {"label_count": len(labels), "candidate_count": len(candidates),
            "model_hit_region_count": len(model_regions), "labels": results,
            "bus_label": check_bus_label(view, map_box, painted_boxes, model_regions)}


def check_click(view, key, action):
    name = view["view"]
    if key is None:
        return
    click = view.get("ui_click")
    require(isinstance(click, dict) and click.get("key") == key, name,
            "real Slate click evidence is absent or targeted another control")
    require(view.get("last_action") == action, name,
            "click did not resolve to the intended object action")
    require(click.get("hit_target") is True and click.get("dispatched") is True
            and click.get("down_handled") is True, name,
            "native Slate mouse-down did not actually hit/dispatch its target")
    require(isinstance(click.get("up_handled"), bool), name,
            "native mouse-up evidence absent")
    for field in ("x", "y"):
        number(click.get(field), name, f"ui_click.{field}")
    if key.startswith("label:"):
        # Compare with the rectangle at dispatch. The final saved rectangle
        # moves during the focus animation, so it is not a clicktime oracle.
        point = [number(click.get(f"local_{axis}"), name, f"ui_click.local_{axis}")
                 for axis in ("x", "y")]
        bounds = rect(click.get("target_rect"), name, "ui_click.target_rect")
        require(contains(bounds, point), name,
                "label click point is outside its actual clicktime hit rectangle")
    elif key.startswith("model:"):
        require(click["up_handled"] is True, name, "model click release was not handled")
        hit = view.get("pick_evidence")
        require(isinstance(hit, dict) and hit.get("success") is True
                and hit.get("key") == action, name,
                "actual native collision trace did not hit the intended model")
        require(isinstance(hit.get("component"), str) and hit["component"], name,
                "native raytrace component identity absent")
        vector(hit.get("location_cm"), name, "pick_evidence.location_cm")
    else:
        require(click["up_handled"] is True, name, "native control mouse-up was not handled")
    if action == "bus":
        require(view.get("station_interior") is False
                and view.get("selection_kind") == "bus"
                and view.get("selected_site") == "s0", name,
                "H01 click did not enter the intended original city bus view")
        camera = view.get("camera")
        require(isinstance(camera, dict), name, "H01 focus camera evidence absent")
        close(camera.get("distance_cm"), 4800., name, "camera.distance_cm", rel_tol=0)
        close(camera.get("rendered_distance_cm"), 4800., name,
              "camera.rendered_distance_cm", abs_tol=96., rel_tol=0)
        require(math.dist(vector(camera.get("focus_cm"), name, "camera.focus_cm"),
                          vector(camera.get("rendered_focus_cm"), name,
                                 "camera.rendered_focus_cm")) <= 5., name,
                "H01 focus has not settled at the original bus")
        require(isinstance(view.get("layout", {}).get("bus_label"), dict), name,
                "clicked/focused original H01 has no visible small label")
    if action.startswith(("interior:charger:", "interior:vehicle:")):
        selected_id = action.rsplit(":", 1)[-1]
        require(view.get("interior_selection") == selected_id, name,
                "clicked object was not selected")
        selected_labels = [row for row in view.get("layout", {}).get("object_labels", [])
                           if row.get("id") == selected_id]
        require(len(selected_labels) == 1 and selected_labels[0].get("selected") is True,
                name, "clicked/focused object has no visible selected small label")
        camera = view.get("camera")
        require(isinstance(camera, dict), name, "object focus camera evidence absent")
        distance = 2200. if action.startswith("interior:vehicle:") else 650.
        close(camera.get("distance_cm"), distance, name, "camera.distance_cm", rel_tol=0)
        close(camera.get("rendered_distance_cm"), distance, name,
              "camera.rendered_distance_cm", abs_tol=max(5., distance * .02), rel_tol=0)


def verify(folder, data_dir, expected_size=None, expected_build_id=BUILD_ID):
    folder, data_dir = Path(folder), Path(data_dir)
    source_paths = {"scene": data_dir / "scene.json"}
    for node in ("root", "y27"):
        source_paths[f"sessions_{node}"] = data_dir / f"station_demo_existing_{node}.json"
        source_paths[f"replay_{node}"] = data_dir / f"replay_existing_{node}.json"
    digests = {key: sha256(path) for key, path in source_paths.items()}
    sources = {key: read(path) for key, path in source_paths.items()}
    scene = sources["scene"]
    for node in ("root", "y27"):
        require(validate_demo(sources[f"sessions_{node}"]), "source sessions",
                f"independent {node} station session validation failed")
    views, captures, results = {}, {}, []
    for name, inside, site, minute, click_key, action in VIEWS:
        path = folder / f"{name}.json"
        require(path.is_file() and path.with_suffix(".png").is_file(), name,
                "native capture PNG/JSON pair missing")
        view, capture = evidence(path), png_info(path.with_suffix(".png"))
        require(isinstance(view, dict) and view.get("view") == name, name,
                "snapshot label mismatch")
        require(view.get("build_id") == expected_build_id, name, "wrong/missing package build marker")
        node = "y27" if name in ("objects-session-switch", "objects-bus-model",
                                  "objects-bus-label", "objects-return") else "root"
        require(view.get("plan") == "existing" and view.get("node") == node, name,
                "object QA differs from the fixed source plan/year")
        demo, replay = sources[f"sessions_{node}"], sources[f"replay_{node}"]
        close(view.get("minute"), minute, name, "minute", rel_tol=0)
        require(view.get("station_interior") is inside, name, "wrong station/map mode")
        station, markers, metrics = None, None, None
        if inside:
            require(view.get("selected_site") == site and view.get("selection_kind") == "site", name,
                    "selected station differs from the fixed QA fixture")
            station = demo["stations"][site]
            metrics = check_interior(view, station)
            markers = check_markers(view, station)
            placement = view.get("station_placement")
            require(isinstance(placement, dict) and placement.get("embedded") is True
                    and placement.get("actor_visible") is True, name,
                    "object QA left the real embedded city station")
        else:
            require(not view.get("interior_bays") and not view.get("interior_visible_vehicles"), name,
                    "map still reports station object sessions")
        check_network(view, replay)
        context = view.get("city_context")
        require(isinstance(context, dict) and context.get("roads_visible") is True
                and context.get("buildings_visible") is True, name,
                "object interactions hid the surrounding city")
        close(context.get("road_instances"), sum(max(0, len(row["points"]) - 1)
                                                 for row in scene["roads"]), name,
              "city_context.road_instances", rel_tol=0)
        close(context.get("building_count"), len(scene["buildings"]), name,
              "city_context.building_count", rel_tol=0)
        layout = check_layout(view, station, markers, capture)
        check_click(view, click_key, action)
        views[name], captures[name] = view, capture
        results.append({"view": name, "checks": "passed", "site": site, "minute": minute,
                        "native_click": click_key, "metrics": metrics,
                        "marker_count": len(markers) if markers is not None else 0,
                        "layout": layout, "capture": capture})
    dimensions = {(item["width"], item["height"]) for item in captures.values()}
    require(len(dimensions) == 1, "object sequence", "capture viewport dimensions changed")
    if expected_size:
        require(dimensions == {tuple(expected_size)}, "object sequence",
                f"native captures do not have required size {expected_size}")
    overview_labels = views["objects-overview"]["layout"]["object_labels"]
    require({row["vehicle"] for row in overview_labels} == {False, True}, "objects-overview",
            "overview did not expose both charger and vehicle small labels")
    require(views["objects-time-change"]["interior_selection"] == "s0_v0004",
            "objects-time-change", "selected vehicle was lost before its charge completion")
    rewind = views["objects-rewind"]
    require(not rewind.get("interior_selection"), "objects-rewind",
            "rewinding before a selected vehicle's arrival did not clear selection")
    require(not rewind.get("interior_visible_vehicles")
            and all(not row["vehicle"] for row in rewind["interior_markers"])
            and all(not row["vehicle"] for row in rewind["layout"]["object_labels"]),
            "objects-rewind", "not-yet-arrived vehicles remain visible/labeled after rewinding")
    departed = views["objects-departure"]
    require(departed.get("interior_selection") != "s0_v0004", "objects-departure",
            "departed selected vehicle remains active in the object selection")
    require(views["objects-session-switch"].get("interior_selection") == "entry",
            "objects-session-switch", "session rebuild retained the previous object selection")
    require(sources["sessions_root"]["stations"]["s0"]["vehicles"]
            != sources["sessions_y27"]["stations"]["s0"]["vehicles"],
            "source sessions", "year switch fixtures do not exercise different sessions")
    require(digests == {key: sha256(path) for key, path in source_paths.items()}, "source data",
            "authoritative scene/replay/independent sessions changed during verification")
    return {"checks": "passed", "build_id": expected_build_id, "resolution": list(next(iter(dimensions))),
            "source_files": {key: {"path": str(path), "sha256": digests[key]}
                             for key, path in source_paths.items()}, "views": results,
            "scope": "Real Slate label/model clicks and native collision hits; all painted onscreen object tags, nonoverlapping layout, live source session states/values and removal/rebuild at time/station boundaries.",
            "limit": "Evidence validates finite captured states. PNG metadata and layout records do not replace visual inspection of text readability, model occlusion or every animation frame."}


def parse_size(value):
    parts = value.lower().split("x")
    if len(parts) != 2:
        raise argparse.ArgumentTypeError("size must be WIDTHxHEIGHT")
    try:
        size = tuple(int(part) for part in parts)
    except ValueError as error:
        raise argparse.ArgumentTypeError("size must contain integers") from error
    if min(size) <= 0:
        raise argparse.ArgumentTypeError("size must be positive")
    return size


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, help="Native package HarbinCharge/Saved/VisualQA folder")
    parser.add_argument("--data-dir", type=Path, default=OUT,
                        help="Authoritative scene, independent station demo and network replay folder")
    parser.add_argument("--expected-size", type=parse_size,
                        help="Require native capture dimensions, e.g. 1920x1080 or 1280x720")
    parser.add_argument("--expected-build-id", default=BUILD_ID,
                        help="Require this explicit package build marker; default preserves legacy verification")
    parser.add_argument("--output", type=Path, help="Write verification report as UTF-8 JSON")
    args = parser.parse_args()
    try:
        result = verify(args.folder, args.data_dir, args.expected_size, args.expected_build_id)
    except (OSError, ValueError, KeyError, TypeError, AssertionError, IndexError, OverflowError) as error:
        result = {"checks": "failed", "build_id": args.expected_build_id,
                  "error": str(error) or error.__class__.__name__}
    text = json.dumps(result, ensure_ascii=False, indent=2, allow_nan=False)
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(text, encoding="utf-8")
    print(text)
    return 0 if result["checks"] == "passed" else 1


if __name__ == "__main__":
    raise SystemExit(main())
