"""Check actual packaged camera frames from continuous city-to-station zoom QA.

Run UE's opt-in zoom QA before this script. Inputs are native screenshot/JSON
pairs; no camera is simulated here. Network and station records are compared
with the authoritative replay and independent synthetic session source files.
"""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from verify_station_click import (
    BUILD_ID, check_click, check_interior, check_network, close,
    evidence, number, png_info, require,
)
from lab.common import OUT, read, sha256
from lab.station_detail import validate_demo

ENTER = ("zoom-enter-0", "zoom-enter-1", "zoom-enter-2", "zoom-enter-3", "zoom-enter-done")
RETURN = ("zoom-return-0", "zoom-return-1", "zoom-return-2", "zoom-return-done")
VIEWS = ("zoom-before", *ENTER, *RETURN, "zoom-s1-done")
DURATION_SECONDS = 1.8
ENTRY_DISTANCE_CM = 6000.
MAX_OFFSET_M = 200.


def vector(value, name, field):
    require(isinstance(value, list) and len(value) == 3, name,
            f"{field} must have three coordinates")
    return [number(item, name, f"{field}[{index}]") for index, item in enumerate(value)]


def camera_evidence(view):
    name = view["view"]
    camera = view.get("camera")
    require(isinstance(camera, dict), name, "camera evidence absent")
    parsed = {key: number(camera.get(key), name, f"camera.{key}") for key in (
        "distance_cm", "rendered_distance_cm", "pitch_deg",
        "rendered_yaw_deg", "rendered_pitch_deg")}
    for key in ("focus_cm", "rendered_focus_cm"):
        parsed[key] = vector(camera.get(key), name, f"camera.{key}")
    require(parsed["distance_cm"] > 0 and parsed["rendered_distance_cm"] > 0,
            name, "camera distance must be positive")
    require(-90 <= parsed["pitch_deg"] <= 90 and -90 <= parsed["rendered_pitch_deg"] <= 90,
            name, "camera pitch is out of range")
    return parsed


def angle_error(actual, reference):
    return abs((actual - reference + 180.) % 360. - 180.)


def transition_evidence(view, *, kind=None, active=False):
    name = view["view"]
    transition = view.get("transition")
    require(isinstance(transition, dict), name, "transition evidence absent")
    require(transition.get("active") is active, name,
            f"transition.active must be {active}")
    require(isinstance(transition.get("kind"), str), name, "transition kind absent")
    parsed = {key: number(transition.get(key), name, f"transition.{key}")
              for key in ("elapsed", "duration", "progress")}
    require(parsed["duration"] >= 0 and parsed["elapsed"] >= 0,
            name, "negative transition time")
    require(0 <= parsed["progress"] <= 1.00001, name,
            "transition progress is outside [0, 1]")
    if kind is not None:
        require(transition["kind"] == kind or (not active and transition["kind"] == ""),
                name, f"wrong transition kind; expected {kind}")
        close(parsed["duration"], DURATION_SECONDS, name, "transition.duration",
              abs_tol=.001, rel_tol=0)
        if active:
            require(0 < parsed["elapsed"] < parsed["duration"]
                    and 0 < parsed["progress"] < 1, name,
                    "active transition is already settled or has not advanced")
        else:
            require(parsed["progress"] >= .999 and parsed["elapsed"] >= parsed["duration"] - .001,
                    name, "completed transition has not reached its endpoint")
    parsed.update(active=active, kind=transition["kind"])
    return parsed


def city_evidence(view, scene, baseline=None):
    name = view["view"]
    city = view.get("city_context")
    require(isinstance(city, dict), name, "city context evidence absent")
    require(city.get("roads_visible") is True and city.get("buildings_visible") is True,
            name, "city roads or buildings were hidden")
    counts = {}
    expected_counts = {
        "road_instances": sum(max(0, len(row["points"]) - 1) for row in scene["roads"]),
        "building_count": len(scene["buildings"]),
    }
    for key, expected in expected_counts.items():
        counts[key] = number(city.get(key), name, f"city_context.{key}")
        require(counts[key] > 0 and counts[key].is_integer(), name, f"invalid city {key}")
        close(counts[key], expected, name, f"city_context.{key}", rel_tol=0)
        if baseline is not None:
            close(counts[key], baseline[key], name, f"city_context.{key} vs baseline", rel_tol=0)
    return dict(roads_visible=True, buildings_visible=True, **counts)


def placement_evidence(view, scene, site_id, *, visible=False):
    name = view["view"]
    placement = view.get("station_placement")
    require(isinstance(placement, dict), name, "station placement evidence absent")
    require(placement.get("embedded") is True, name, "station is still an isolated scene")
    require(isinstance(placement.get("actor_visible"), bool)
            and isinstance(placement.get("illustrative"), bool),
            name, "station visibility/illustrative flags absent")
    if visible:
        require(placement["actor_visible"] is True, name, "station actor is hidden")
    source = vector(placement.get("source_center_cm"), name, "station_placement.source_center_cm")
    display = vector(placement.get("display_center_cm"), name, "station_placement.display_center_cm")
    sites = {row["id"]: row for row in scene["sites"]}
    require(site_id in sites, name, f"geographic source lacks {site_id}")
    origin = sites[site_id]["centre"]
    expected_source = [origin[0] * 100., -origin[1] * 100., 0.]
    for index in range(3):
        close(source[index], expected_source[index], name,
              f"station_placement.source_center_cm[{index}]", abs_tol=.1, rel_tol=0)
    actual_offset = math.hypot(display[0] - source[0], display[1] - source[1]) / 100.
    declared_offset = number(placement.get("offset_m"), name, "station_placement.offset_m")
    require(0 <= declared_offset <= MAX_OFFSET_M + .001
            and actual_offset <= MAX_OFFSET_M + .001,
            name, "embedded station moved more than 200 metres from its geographic origin")
    close(declared_offset, actual_offset, name, "station_placement.offset_m",
          abs_tol=.02, rel_tol=0)
    # A nearby collision-clearing display offset is an illustration, not a
    # surveyed relocation. Do not let a shifted station claim exact placement.
    if actual_offset > .05:
        require(placement["illustrative"] is True, name,
                "shifted station is not explicitly marked illustrative")
    return dict(source_center_cm=source, display_center_cm=display,
                offset_m=declared_offset, illustrative=placement["illustrative"],
                embedded=True, actor_visible=placement["actor_visible"])


def settled(camera, name):
    close(camera["rendered_distance_cm"], camera["distance_cm"], name,
          "settled rendered distance", abs_tol=max(5., camera["distance_cm"] * .02), rel_tol=0)
    require(math.dist(camera["rendered_focus_cm"], camera["focus_cm"]) <= 5.,
            name, "settled focus differs from the camera target")


def check_sequence(names, views, cameras, transitions, *, decreasing):
    distances = [cameras[name]["rendered_distance_cm"] for name in names]
    for previous, current, a, b in zip(names, names[1:], distances, distances[1:]):
        require(b < a - .1 if decreasing else b > a + .1, current,
                f"actual camera distance is not strictly {'decreasing' if decreasing else 'increasing'} after {previous}")
    active_names = names[:-1]
    for previous, current in zip(active_names, active_names[1:]):
        require(transitions[current]["elapsed"] > transitions[previous]["elapsed"]
                and transitions[current]["progress"] > transitions[previous]["progress"],
                current, "transition samples did not advance")
    for name in names:
        camera = cameras[name]
        close(camera["distance_cm"], cameras[names[0]]["distance_cm"], name,
              "transition target distance", rel_tol=0)
        require(math.dist(camera["focus_cm"], cameras[names[0]]["focus_cm"]) <= 1.,
                name, "transition focus target changed mid-zoom")
    return distances


def verify(folder, data_dir, expected_build_id=BUILD_ID):
    folder, data_dir = Path(folder), Path(data_dir)
    inputs = {"scene": data_dir / "scene.json", "replay": data_dir / "replay_existing_root.json",
              "sessions": data_dir / "station_demo_existing_root.json"}
    digests = {key: sha256(path) for key, path in inputs.items()}
    scene, replay, demo = (read(inputs[key]) for key in ("scene", "replay", "sessions"))
    require(validate_demo(demo), "source sessions", "independent session validation failed")
    views, captures = {}, {}
    for name in VIEWS:
        path = folder / f"{name}.json"
        require(path.is_file() and path.with_suffix(".png").is_file(), name,
                "native PNG/JSON capture pair missing")
        view = evidence(path)
        require(isinstance(view, dict) and view.get("view") == name, name, "snapshot label mismatch")
        require(view.get("build_id") == expected_build_id, name, "wrong or missing package build marker")
        require(view.get("plan") == "existing" and view.get("node") == "root", name,
                "zoom changed the source plan/year")
        views[name], captures[name] = view, png_info(path.with_suffix(".png"))
        check_network(view, replay)
    require(len({(row["width"], row["height"]) for row in captures.values()}) == 1,
            "zoom sequence", "viewport dimensions changed between captures")
    baseline = views["zoom-before"]
    cameras = {name: camera_evidence(view) for name, view in views.items()}
    city_before = city_evidence(baseline, scene)
    cities = {name: city_evidence(view, scene, city_before) for name, view in views.items()}
    transitions, placements, metrics = {}, {}, {}
    for name, view in views.items():
        inside = name in ENTER or name == "zoom-s1-done"
        require(view.get("station_interior") is inside, name, "wrong station UI mode")
        if name in ENTER:
            transitions[name] = transition_evidence(view, kind="enter", active=name != ENTER[-1])
        elif name in RETURN:
            transitions[name] = transition_evidence(view, kind="return", active=name != RETURN[-1])
        elif name == "zoom-s1-done":
            transitions[name] = transition_evidence(view, kind="enter")
        else:
            transitions[name] = transition_evidence(view)
        if name != "zoom-before":
            site_id = "s1" if name == "zoom-s1-done" else "s0"
            require(view.get("selected_site") == site_id and view.get("selection_kind") == "site",
                    name, f"selected station differs from {site_id}")
            placements[name] = placement_evidence(view, scene, site_id, visible=inside)
            if inside:
                metrics[name] = check_interior(view, demo["stations"][site_id])
        if not inside:
            require(not view.get("interior_bays") and not view.get("interior_visible_vehicles"),
                    name, "map UI claims station session rows")
        if name != "zoom-s1-done":
            require(angle_error(cameras[name]["rendered_yaw_deg"], cameras["zoom-before"]["rendered_yaw_deg"]) <= .05,
                    name, "zoom-only camera changed heading")
            close(cameras[name]["rendered_pitch_deg"], cameras["zoom-before"]["rendered_pitch_deg"],
                  name, "zoom-only rendered pitch", abs_tol=.05, rel_tol=0)
        require(view.get("mode") == baseline.get("mode") and view.get("map_mode") == baseline.get("map_mode"),
                name, "zoom changed network/map display modes")
    # The first record of each phase must visibly retain part of the previous
    # camera view; target-only JSON cannot stand in for actual rendered motion.
    first = cameras[ENTER[0]]["rendered_distance_cm"]
    before = cameras["zoom-before"]["rendered_distance_cm"]
    target = cameras[ENTER[0]]["distance_cm"]
    require(before > first > target + max(5., target * .02), ENTER[0],
            "first enter sample is unchanged or already instantaneously at the station")
    require(transitions[ENTER[0]]["elapsed"] < DURATION_SECONDS * .5, ENTER[0],
            "first enter sample was captured too late to demonstrate a continuous zoom")
    for name in ENTER:
        close(cameras[name]["distance_cm"], ENTRY_DISTANCE_CM, name, "entry target distance", rel_tol=0)
    enter_distances = check_sequence(ENTER, views, cameras, transitions, decreasing=True)
    settled(cameras[ENTER[-1]], ENTER[-1])
    first_return = cameras[RETURN[0]]["rendered_distance_cm"]
    require(cameras[ENTER[-1]]["rendered_distance_cm"] < first_return < before - max(5., before * .02),
            RETURN[0], "first return sample is unchanged or already instantaneously at the map")
    require(transitions[RETURN[0]]["elapsed"] < DURATION_SECONDS * .5, RETURN[0],
            "first return sample was captured too late")
    return_distances = check_sequence(RETURN, views, cameras, transitions, decreasing=False)
    for name in RETURN:
        close(cameras[name]["distance_cm"], before, name, "return target distance", abs_tol=5., rel_tol=0)
        require(math.dist(cameras[name]["focus_cm"], cameras["zoom-before"]["rendered_focus_cm"]) <= 5.,
                name, "return target is not the actual pre-click map view")
    settled(cameras[RETURN[-1]], RETURN[-1])
    settled(cameras["zoom-s1-done"], "zoom-s1-done")
    close(cameras["zoom-s1-done"]["distance_cm"], ENTRY_DISTANCE_CM,
          "zoom-s1-done", "s1 entry distance", rel_tol=0)
    for name in (ENTER[-1], "zoom-s1-done"):
        require(math.dist(cameras[name]["rendered_focus_cm"], placements[name]["display_center_cm"]) <= 20000.,
                name, "settled camera is not near its geographically embedded station")
    # Prove the transitions began through the real Slate map/sidebar controls.
    for name in ENTER:
        check_click(views[name], "map:s0", "site:s0", captures[name])
    for name in RETURN:
        check_click(views[name], "interior:exit", "interior:exit", captures[name])
    check_click(views["zoom-s1-done"], "site:s1", "site:s1", captures["zoom-s1-done"])
    check_click(baseline, None, None, captures["zoom-before"])
    require(captures["zoom-before"]["sha256"] != captures[ENTER[0]]["sha256"]
            and captures[ENTER[0]]["sha256"] != captures[ENTER[-1]]["sha256"]
            and captures[RETURN[0]]["sha256"] != captures[RETURN[-1]]["sha256"],
            "zoom sequence", "transition captures reused an unchanged rendered PNG")
    require(digests == {key: sha256(path) for key, path in inputs.items()},
            "source data", "source scene/replay/sessions changed during verification")
    return {"checks": "passed", "build_id": expected_build_id,
            "enter_rendered_distances_cm": enter_distances,
            "return_rendered_distances_cm": return_distances,
            "source_files": {key: {"path": str(path), "sha256": digests[key]} for key, path in inputs.items()},
            "views": [{"view": name, "checks": "passed", "camera": cameras[name],
                       "transition": transitions[name], "city_context": cities[name],
                       "station_placement": placements.get(name), "metrics": metrics.get(name),
                       "capture": captures[name]} for name in VIEWS],
            "scope": "Native packaged camera frames from real Slate clicks; city continuity, geographically embedded station placement, unchanged authoritative network/session data.",
            "limit": "Finite sampled frames and PNG header checks do not prove every frame or replace visual review of occlusion, lighting and geometry."}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, help="New package HarbinCharge/Saved/VisualQA folder")
    parser.add_argument("--data-dir", type=Path, default=OUT, help="Source scene, independent sessions and replay folder")
    parser.add_argument("--expected-build-id", default=BUILD_ID,
                        help="Require this explicit package build marker")
    parser.add_argument("--output", type=Path, help="Write verification report as UTF-8 JSON")
    args = parser.parse_args()
    try:
        result = verify(args.folder, args.data_dir, args.expected_build_id)
    except (OSError, ValueError, KeyError, TypeError, AssertionError, IndexError, OverflowError) as error:
        result = {"checks": "failed", "build_id": args.expected_build_id, "error": str(error) or error.__class__.__name__}
    text = json.dumps(result, ensure_ascii=False, indent=2, allow_nan=False)
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(text, encoding="utf-8")
    print(text)
    return 0 if result["checks"] == "passed" else 1


if __name__ == "__main__":
    raise SystemExit(main())
