"""Verify saved evidence from real Slate station clicks, without launching UE.

The captured actions, scene transitions and camera targets are the click oracle.
Station metrics are checked against the independent session files; network values
are checked against the saved replay rather than reconstructed from the station.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from verify_station_display import evidence, expected
from lab.common import OUT, read
from lab.station_detail import validate_demo

BUILD_ID = "station-objects-20261009"
VIEWS = (
    # name, inside, selected site, UI target, business action, last opened site,
    # camera distance, selected bay
    ("click-map-before", False, None, None, None, "", None, None),
    ("click-map-s0", True, "s0", "map:s0", "site:s0", "s0", 6000, None),
    ("click-return-map", False, None, "interior:exit", "interior:exit", "s0", None, None),
    ("click-sidebar-s1", True, "s1", "site:s1", "site:s1", "s1", 6000, None),
    ("click-sidebar-return", False, None, "interior:exit", "interior:exit", "s1", None, None),
    ("click-unbuilt-s4", False, "s4", "site:s4", "site:s4", "s1", None, None),
    ("click-sidebar-s0", True, "s0", "site:s0", "site:s0", "s0", 6000, None),
    ("click-bay", True, "s0", "interior:bay:s0_fast_1", "interior:bay:s0_fast_1", "s0", 1800, "s0_fast_1"),
    ("click-charger", True, "s0", "interior:charger-focus", "interior:charger:s0_fast_1", "s0", 650, "s0_fast_1"),
)


def require(condition, view, message):
    if not condition:
        raise ValueError(f"{view}: {message}")


def number(value, view, field):
    require(isinstance(value, (int, float)) and not isinstance(value, bool),
            view, f"{field} must be numeric")
    require(math.isfinite(value), view, f"{field} must be finite")
    return float(value)


def close(actual, reference, view, field, *, abs_tol=1.e-4, rel_tol=1.e-5):
    actual = number(actual, view, field)
    require(math.isclose(actual, reference, abs_tol=abs_tol, rel_tol=rel_tol),
            view, f"{field}: observed {actual}, expected {reference}")


def png_info(path):
    """Read the real PNG's signature, dimensions and digest using the stdlib."""
    raw = path.read_bytes()
    require(len(raw) > 10000, path.stem, "rendered PNG is missing or implausibly small")
    require(raw[:8] == b"\x89PNG\r\n\x1a\n" and raw[12:16] == b"IHDR",
            path.stem, "capture is not a PNG with an IHDR header")
    width, height = struct.unpack(">II", raw[16:24])
    require(width > 0 and height > 0, path.stem, "invalid PNG dimensions")
    return {"path": str(path), "width": width, "height": height,
            "bytes": len(raw), "sha256": hashlib.sha256(raw).hexdigest()}


def check_click(view, key, action, capture):
    name = view["view"]
    click = view.get("ui_click")
    require(click is None or isinstance(click, dict), name, "ui_click must be an object")
    if key is None:
        require(not click or (click.get("dispatched") is False
                             and not click.get("key")),
                name, "baseline contains a dispatched or named click")
        return
    require(isinstance(click, dict), name, "ui_click evidence absent")
    require(click.get("key") == key, name, f"wrong UI click target; expected {key}")
    require(view.get("last_action") == action, name,
            f"business action did not execute; expected {action}")
    require(click.get("hit_target") is True, name, "Slate did not hit the intended target")
    require(click.get("down_handled") is True, name, "mouse down was not handled")
    require(isinstance(click.get("up_handled"), bool), name, "mouse up evidence absent")
    # The map executes on mouse down and can legitimately leave mouse up unhandled.
    if not key.startswith("map:"):
        require(click["up_handled"] is True, name, "button mouse up was not handled")
    dispatched = click["down_handled"] or click["up_handled"]
    require(click.get("dispatched") is True and click["dispatched"] == dispatched,
            name, "click dispatch evidence is inconsistent")
    x = number(click.get("x"), name, "ui_click.x")
    y = number(click.get("y"), name, "ui_click.y")
    # Slate screen-space coordinates include the desktop window offset and DPI.
    # They must be finite; hit_target verifies actual containment in the control.


def check_camera(view, inside, distance):
    name = view["view"]
    camera = view.get("camera")
    require(isinstance(camera, dict), name, "camera evidence absent")
    target = number(camera.get("distance_cm"), name, "camera.distance_cm")
    rendered = number(camera.get("rendered_distance_cm"), name, "camera.rendered_distance_cm")
    pitch = number(camera.get("pitch_deg"), name, "camera.pitch_deg")
    focus = camera.get("focus_cm")
    require(isinstance(focus, list) and len(focus) == 3, name, "camera.focus_cm must have three coordinates")
    focus = [number(value, name, f"camera.focus_cm[{index}]") for index, value in enumerate(focus)]
    require(target > 0 and rendered > 0 and -90 <= pitch <= 90, name, "invalid camera distance or pitch")
    if distance is not None:
        close(target, distance, name, "camera.distance_cm", rel_tol=0)
        close(rendered, distance, name, "camera.rendered_distance_cm",
              abs_tol=max(5., distance * .02), rel_tol=0)
    # StationInterior now describes the UI, while the station remains embedded
    # in the actual city. A map view can also be focused on a nearby station.
    if inside:
        placement = view.get("station_placement")
        require(isinstance(placement, dict) and placement.get("embedded") is True
                and placement.get("actor_visible") is True,
                name, "station is not visibly embedded in the city")
        center = placement.get("display_center_cm")
        require(isinstance(center, list) and len(center) == 3,
                name, "station display center must have three coordinates")
        center = [number(value, name, f"station_placement.display_center_cm[{index}]")
                  for index, value in enumerate(center)]
        require(math.dist(focus, center) <= 20000, name,
                "station camera focus is not near its embedded display center")
    return {"distance_cm": target, "rendered_distance_cm": rendered,
            "pitch_deg": pitch, "focus_cm": focus}


def check_network(view, replay):
    """Source replay is authoritative; clicking must not rewrite network values."""
    name = view["view"]
    close(view["minute"], 583, name, "minute", rel_tol=0)
    require(view.get("mode") == replay["mode"], name, "network calculation mode changed")
    slot = int(view["minute"] / 30)
    stations = view.get("stations")
    require(isinstance(stations, dict) and set(stations) == set(replay["sites"]),
            name, "network station membership differs from the replay")
    for site_id, displayed in stations.items():
        site = replay["sites"][site_id]
        for field in ("ev", "grid", "waiting", "soc", "pv"):
            close(displayed.get(field), site[field][slot], name, f"stations.{site_id}.{field}")
        assets = site["assets"]
        if not assets["grid_ready"] or not assets["active"]:
            require(displayed.get("state") == site["construction_state"],
                    name, f"{site_id} construction state was fabricated")
    feeders = view.get("feeders")
    require(isinstance(feeders, dict) and set(feeders) == set(replay["feeders"]),
            name, "network feeder membership differs from the replay")
    for feeder_id, displayed in feeders.items():
        feeder = replay["feeders"][feeder_id]
        close(displayed.get("load"), feeder["load_kw"][slot], name, f"feeders.{feeder_id}.load")
        close(displayed.get("capacity"), feeder["capacity_kw"], name, f"feeders.{feeder_id}.capacity")


def check_interior(view, station):
    name = view["view"]
    require(view.get("station_source") == station["source"]
            and station["source"].startswith("站内合成模拟"),
            name, "station source is absent or differs from the independent sessions")
    require(bool(station["bays"]), name, "an unbuilt station opened an interior")
    metrics, bays, visible = expected(station, view["minute"])
    observed_metrics = view.get("interior_metrics")
    require(isinstance(observed_metrics, dict), name, "station metrics absent")
    for field, value in metrics.items():
        close(observed_metrics.get(field, 0), value, name, f"interior_metrics.{field}")
    bay_rows = view.get("interior_bays")
    vehicle_rows = view.get("interior_visible_vehicles")
    require(isinstance(bay_rows, list) and isinstance(vehicle_rows, list), name, "station session evidence absent")
    require(len(bay_rows) == len(bays) and {row["id"]: row["state"] for row in bay_rows} == bays,
            name, "bay membership or states differ from independent sessions")
    require(len(vehicle_rows) == len(visible) and {row["id"]: row["state"] for row in vehicle_rows} == visible,
            name, "vehicle membership or states differ from independent sessions")
    source_vehicles = {row["id"]: row for row in station["vehicles"]}
    source_bays = {row["id"]: row for row in station["bays"]}
    for rows, source, label in ((bay_rows, source_bays, "bay"), (vehicle_rows, source_vehicles, "vehicle")):
        for row in rows:
            # Evidence copies source records and adds a state, so verify the actual
            # session identity and values rather than accepting the state alone.
            for field, value in source[row["id"]].items():
                require(field in row, name, f"{label} {row['id']} lacks source field {field}")
                if isinstance(value, (int, float)) and not isinstance(value, bool):
                    close(row[field], value, name, f"{label}.{row['id']}.{field}")
                else:
                    require(row[field] == value, name, f"{label}.{row['id']}.{field} differs from source")
    require(metrics["power_kw"] <= station["layout"]["grid_capacity_kw"] + 1.e-4
            and metrics["idle"] >= 0, name, "station capacity violated")
    require(number(view.get("interior_component_count"), name, "interior_component_count") > 20,
            name, "station components absent")
    require(number(view.get("interior_static_instances"), name, "interior_static_instances") > 30,
            name, "station geometry absent")
    return metrics


def verify(folder, data_dir, expected_build_id=BUILD_ID):
    folder, data_dir = Path(folder), Path(data_dir)
    views, captures = {}, {}
    # Require the complete screenshot/JSON set before interpreting partial runs.
    for name, *_ in VIEWS:
        path = folder / f"{name}.json"
        require(path.is_file(), name, "JSON evidence missing")
        require(path.with_suffix(".png").is_file(), name, "rendered screenshot missing")
        views[name] = evidence(path)
        require(isinstance(views[name], dict), name, "JSON evidence must be an object")
        captures[name] = png_info(path.with_suffix(".png"))
    dimensions = {(capture["width"], capture["height"]) for capture in captures.values()}
    require(len(dimensions) == 1, "click sequence", "viewport dimensions changed between captures")
    demo = read(data_dir / "station_demo_existing_root.json")
    require(validate_demo(demo), "source sessions", "independent session validation failed")
    replay = read(data_dir / "replay_existing_root.json")
    baseline = views["click-map-before"]
    results = []
    previous_inside = None
    for name, inside, site_id, key, action, last_open, distance, selected_bay in VIEWS:
        view = views[name]
        require(view.get("view") == name, name, "snapshot label mismatch")
        require(view.get("build_id") == expected_build_id, name, "wrong or missing package build marker")
        require(view.get("plan") == "existing" and view.get("node") == "root", name, "wrong plan/year baseline")
        require(view.get("station_interior") is inside, name, "wrong map/interior scene mode")
        require(view.get("last_station_open") == last_open, name, "last successful station open is incorrect")
        require(view.get("mode") == baseline.get("mode") and view.get("map_mode") == baseline.get("map_mode"),
                name, "click changed a network/map display mode")
        if site_id is not None:
            require(view.get("selected_site") == site_id and view.get("selection_kind") == "site",
                    name, f"selected site is not {site_id}")
        check_click(view, key, action, captures[name])
        camera = check_camera(view, inside, distance)
        check_network(view, replay)
        metrics = None
        if inside:
            require(site_id in demo["stations"], name, "station session source missing")
            metrics = check_interior(view, demo["stations"][site_id])
        else:
            require(not view.get("interior_bays") and not view.get("interior_visible_vehicles"),
                    name, "map snapshot still claims station geometry/sessions")
        if selected_bay is not None:
            require(view.get("interior_selection") == selected_bay, name, f"selected bay is not {selected_bay}")
        if name == "click-unbuilt-s4":
            require(view.get("detail_tab") == "build", name, "unbuilt site did not show construction details")
            require(not demo["stations"]["s4"]["bays"] and not demo["stations"]["s4"]["vehicles"],
                    name, "source no longer describes an unbuilt station")
        results.append({"view": name, "checks": "passed", "scene": "station" if inside else "map",
                        "previous_scene": None if previous_inside is None else "station" if previous_inside else "map",
                        "site": view.get("selected_site"), "action": action, "camera": camera,
                        "metrics": metrics, "capture": captures[name]})
        previous_inside = inside
    return {"checks": "passed", "build_id": expected_build_id, "views": results,
            "scope": "Saved evidence from real map/sidebar/button clicks; independent station sessions and unchanged source network replay.",
            "limit": "PNG existence/header checks do not replace visual review, live usability testing or a long offline soak."}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, help="New package HarbinCharge/Saved/VisualQA folder")
    parser.add_argument("--data-dir", type=Path, default=OUT, help="Independent station demo and network replay folder")
    parser.add_argument("--expected-build-id", default=BUILD_ID,
                        help="Require this explicit package build marker")
    parser.add_argument("--output", type=Path, help="Write the verification report as UTF-8 JSON")
    args = parser.parse_args()
    try:
        result = verify(args.folder, args.data_dir, args.expected_build_id)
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
