"""Accept the refined UI using complete native PNG/JSON interaction sequences.

No image, geometry, hit or input is synthesized here. Painted layout records and
real Slate press/move/release evidence are checked together with independent
network replay and integer station-session sources. PNG visual review is still
required to judge typography and appearance.
"""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from verify_station_click import close, evidence, number, png_info, require
from verify_station_objects import (
    REFINED_BUILD_ID, active_reserved, check_click, check_interior, check_layout, check_markers,
    check_network, contains, overlaps, parse_size, rect, vector,
)
from lab.common import OUT, read, sha256
from lab.station_detail import validate_demo

BUILD_ID = REFINED_BUILD_ID
ORIGINAL_SOURCE_FILES = {"scene.json", "case.json", "planning_summary.json"} | {
    f"plan_{plan}.json" for plan in ("existing", "joint", "energy")
} | {f"replay_{plan}_{node}.json" for plan in ("existing", "joint", "energy")
     for node in ("root", "y27", "y28")}
# A complete fixed run prevents a failed control from being omitted. Replay
# inputs use actual Slate controls; the single reset is just a station fixture.
# capture, kind, key/action, expected minute, inside, inspector, selected, menu
VIEWS = (
    ("refined-before", None, None, None, 583., False, False, None, False),
    ("refined-replay-open", "click", "ui:replay", None, 583., False, False, None, True),
    ("refined-day", "click", "day:2", None, 3463., False, False, None, True),
    ("refined-speed", "click", "speed", None, 3463., False, False, None, True),
    ("refined-jump", "click", "time:540", None, 3420., False, False, None, True),
    ("refined-seek-quarter", "drag", "replay:progress", None, 3239.9975, False, False, None, True),
    ("refined-seek-threequarter", "drag", "replay:progress", None, 3959.9925, False, False, None, True),
    ("refined-playing", "click", "play", None, None, False, False, None, True),
    ("refined-paused", "click", "play", None, None, False, False, None, True),
    ("refined-replay-closed", "click", "ui:replay", None, None, False, False, None, False),
    ("refined-station", "click", "map:s0", "site:s0", 583., True, False, None, False),
    ("refined-hover-charger", "hover", "label:interior:charger:s0_fast_1", None,
     583., True, False, None, False),
    ("refined-unhover", "hover", "ui:directory", None, 583., True, False, None, False),
    ("refined-selected-charger", "click", "label:interior:charger:s0_fast_1", "interior:charger:s0_fast_1",
     583., True, True, "s0_fast_1", False),
    ("refined-hover-selected-charger", "hover", "label:interior:charger:s0_fast_1", None,
     583., True, True, "s0_fast_1", False),
    ("refined-station-overview", "click", "interior:overview", "interior:overview",
     583., True, False, "", False),
    ("refined-hover-vehicle", "hover", "label:interior:vehicle:s0_v0004", None,
     583., True, False, "", False),
    ("refined-selected-vehicle", "click", "label:interior:vehicle:s0_v0004", "interior:vehicle:s0_v0004",
     583., True, True, "s0_v0004", False),
    ("refined-return", "click", "interior:exit", "interior:exit", 583., False, False, None, False),
)


def has_area(bounds):
    return bounds[0] < bounds[2] and bounds[1] < bounds[3]


def panel(layout, key, name, screen, visible=None):
    bounds = vector(layout.get(key), name, f"layout.{key}", 4)
    require(bounds[0] <= bounds[2] and bounds[1] <= bounds[3], name,
            f"layout.{key} has inverted bounds")
    active = has_area(bounds)
    if visible is not None:
        require(active is visible, name, f"{key} bounds disagree with native visibility")
    if active:
        require(contains(screen, bounds[:2]) and contains(screen, bounds[2:]), name,
                f"{key} leaves the native surface")
    return bounds


def controls(layout, name, screen):
    rows = layout.get("controls")
    require(isinstance(rows, list) and rows, name, "native painted controls are absent")
    result = {}
    for index, row in enumerate(rows):
        field = f"layout.controls[{index}]"
        require(isinstance(row, dict) and isinstance(row.get("key"), str) and row["key"],
                name, f"{field} identity is absent")
        require(row.get("enabled") is True, name, f"{field} is not an enabled hit target")
        bounds = rect(row.get("rect"), name, f"{field}.rect")
        require(contains(screen, bounds[:2], 1.) and contains(screen, bounds[2:], 1.),
                name, f"{row['key']} leaves the native surface")
        result.setdefault(row["key"], []).append(bounds)
    require({"ui:scene", "ui:analysis", "ui:experiment", "ui:directory",
             "ui:replay", "play", "replay:progress"} <= set(result), name,
            "navigation or essential floating-player control is missing")
    return result


def check_geometry(view, capture, module, directory, inspector):
    """Refined-only geometry branch; legacy whole-row timeline checks stay intact."""
    name, layout = view["view"], view.get("layout")
    require(view.get("build_id") == BUILD_ID and isinstance(layout, dict), name,
            "refined geometry requires its explicit new native BuildId")
    for key, value in (("ui_module", module), ("directory_open", directory),
                       ("inspector_visible", inspector)):
        require(layout.get(key) == value and
                (not isinstance(value, bool) or isinstance(layout.get(key), bool)),
                name, f"wrong {key}; expected {value}")
    require(layout.get("view_type") == ("station" if view["station_interior"] else "city"),
            name, "native view_type disagrees with real city/station state")
    width = number(layout.get("design_width"), name, "layout.design_width")
    height = number(layout.get("design_height"), name, "layout.design_height")
    require(width >= 1279 and height >= 719, name, "minimum 1280×720 canvas was not allocated")
    close(layout.get("viewport_width"), capture["width"], name, "layout.viewport_width", rel_tol=0)
    close(layout.get("viewport_height"), capture["height"], name, "layout.viewport_height", rel_tol=0)
    screen = [0., 0., width, height]
    areas = {key: panel(layout, key, name, screen, visible) for key, visible in
             (("map", True), ("rail", True), ("directory", directory),
              ("inspector", inspector), ("topbar", True), ("player", True),
              ("timeline", True), ("copyright_rect", True))}
    replay_open = layout.get("replay_open")
    require(isinstance(replay_open, bool), name, "real replay-menu state is absent")
    areas["player_menu"] = panel(layout, "player_menu", name, screen, replay_open)
    require(areas["player"] == areas["timeline"], name, "timeline and actual floating-player bounds differ")
    player = areas["player"]
    require(440. <= player[2] - player[0] <= 520. and 36. <= player[3] - player[1] <= 44.,
            name, "always-visible floating player exceeds its compact 440–520 × 36–44 design bounds")
    require(abs((player[0] + player[2]) / 2 - width / 2) <= 1. and
            10. <= height - player[3] <= 28., name, "floating player is not centered near the bottom")
    require(44. <= areas["topbar"][3] - areas["topbar"][1] <= 56., name,
            "topbar is not within 44–56 design pixels")
    map_box = areas["map"]
    require(areas["topbar"][3] <= map_box[1], name, "topbar covers the map hit surface")
    for key in ("rail", "directory", "inspector"):
        require(not has_area(areas[key]) or not overlaps(map_box, areas[key], 1.), name,
                f"map hit surface overlaps {key}")
    require(not directory or areas["directory"][2] <= map_box[0] + 1., name,
            "directory does not reflow the map from the left")
    require(not inspector or areas["inspector"][0] >= map_box[2] - 1., name,
            "inspector does not reflow the map from the right")
    if module == "scene" and not directory and not inspector:
        require((map_box[2] - map_box[0]) / width >= .90 and
                (map_box[3] - map_box[1]) / height >= .86, name,
                "collapsed UI did not restore the broad map surface")
    copyright_text = layout.get("copyright_text")
    require(isinstance(copyright_text, str) and "OpenStreetMap contributors" in copyright_text
            and "ODbL" in copyright_text, name, "painted geography attribution is absent")
    for first, second in (("copyright_rect", "player"), ("copyright_rect", "player_menu"),
                          ("player", "player_menu")):
        require(not has_area(areas[second]) or not overlaps(areas[first], areas[second]), name,
                f"{first} overlaps {second}")
    protected = active_reserved(layout, name, True)
    station_cards = []
    for key in (f"s{index}" for index in range(6)):
        if key not in layout:
            continue
        bounds = rect(layout[key], name, f"layout.{key}")
        require(contains(map_box, bounds[:2]) and contains(map_box, bounds[2:]), name,
                f"{key} city label leaves the usable map")
        for obstacle, reserved in protected.items():
            require(not overlaps(bounds, reserved), name, f"{key} city label is covered by {obstacle}")
        for other, previous_bounds in station_cards:
            require(not overlaps(bounds, previous_bounds), name, f"{key} city label overlaps {other}")
        station_cards.append((key, bounds))
    if view["station_interior"]:
        mini = panel(layout, "mini_map", name, screen, True)
        require(contains(map_box, mini[:2]) and contains(map_box, mini[2:]), name,
                "mini map leaves the usable scene")
        for key in ("player", "player_menu", "copyright_rect"):
            require(not has_area(areas[key]) or not overlaps(mini, areas[key]), name,
                    f"mini map is covered by {key}")
        areas["mini_map"] = mini
    keys = controls(layout, name, screen)
    require(("ui:inspector-close" in keys) is inspector, name,
            "inspector close control disagrees with the painted panel")
    settings = {f"day:{day}" for day in range(7)} | {"speed", "time:540", "replay:time-entry"}
    require((settings <= set(keys)) if replay_open else not settings.intersection(keys), name,
            "weekday/speed/time controls disagree with the collapsed replay menu")
    for key in ("play", "replay:progress", "ui:replay"):
        for bounds in keys[key]:
            require(contains(player, bounds[:2], 1.) and contains(player, bounds[2:], 1.), name,
                    f"{key} is outside the compact player")
    if replay_open:
        for key in settings:
            for bounds in keys[key]:
                require(contains(areas["player_menu"], bounds[:2], 1.) and
                        contains(areas["player_menu"], bounds[2:], 1.), name,
                        f"{key} is outside the actual expanded replay menu")
    return {**areas, "replay_open": replay_open,
            "visible_control_count": sum(map(len, keys.values())),
            "visible_control_keys": sorted(keys)}


def native_click(view, key, previous, action=None):
    name, click = view["view"], view.get("ui_click")
    require(isinstance(click, dict) and click.get("key") == key, name,
            "actual Slate click targeted the wrong or absent control")
    for field in ("hit_target", "down_handled", "up_handled", "dispatched"):
        require(click.get(field) is True, name, f"native click {field} is false/absent")
    for axis in ("x", "y"):
        number(click.get(axis), name, f"ui_click.{axis}")
    if not key.startswith(("label:", "model:", "map:")):
        require(previous is not None and key in previous["visible_control_keys"], name,
                "control was not visible in the preceding painted frame")
    if action is not None:
        check_click(view, key, action)
    else:
        require(view.get("last_action") == key, name,
                "native clicked control did not execute its business action")


def native_hover(view, key):
    name, hover = view["view"], view.get("ui_hover")
    require(isinstance(hover, dict) and hover.get("key") == key, name,
            "actual native mouse-move target is absent/wrong")
    require(hover.get("hit_target") is True and hover.get("dispatched") is True, name,
            "real Slate mouse-move did not dispatch over its target")
    for axis in ("x", "y"):
        number(hover.get(axis), name, f"ui_hover.{axis}")
    if key.startswith("label:"):
        point = [number(hover.get(f"local_{axis}"), name, f"ui_hover.local_{axis}")
                 for axis in ("x", "y")]
        target = rect(hover.get("target_rect"), name, "ui_hover.target_rect")
        require(contains(target, point), name, "real hover point missed the label at dispatch")
        require(view["layout"].get("hovered_label_key") == key[6:], name,
                "hovered painted tier did not follow the real native mouse move")
        painted = label(view, key[6:])
        require(contains(painted["rect"], point), name,
                "held real pointer left the final compact label after hover painting")


def native_drag(view, previous, fraction):
    name, drag = view["view"], view.get("ui_drag")
    require(isinstance(drag, dict) and drag.get("key") == "replay:progress", name,
            "native progress-slider drag evidence is absent/wrong")
    for field in ("hit_target", "down_handled", "move_handled", "up_handled", "dispatched"):
        require(drag.get(field) is True, name, f"native drag {field} is false/absent")
    target = rect(drag.get("target_rect"), name, "ui_drag.target_rect")
    for prefix in ("start", "end"):
        point = [number(drag.get(f"{prefix}_{axis}"), name, f"ui_drag.{prefix}_{axis}")
                 for axis in ("x", "y")]
        require(contains(target, point, 1.), name, "actual drag start/end leaves its native slider")
    close(drag.get("requested_fraction"), fraction, name, "ui_drag.requested_fraction", rel_tol=0)
    # This BuildId paints an 8px thumb with SSlider's default IndentHandle=true.
    # The installed engine PositionToValue removes 16px and starts at 8px.
    require(target[2] - target[0] > 16., name, "native slider has no usable drag track")
    close((drag["end_x"] - target[0] - 8.) / (target[2] - target[0] - 16.), fraction,
          name, "actual native drag endpoint fraction", abs_tol=.0001, rel_tol=0)
    close(drag.get("minute_before"), previous["minute"], name, "ui_drag.minute_before", rel_tol=0)
    close(drag.get("minute_after"), view["minute"], name, "ui_drag.minute_after", rel_tol=0)
    require(abs(view["minute"] - previous["minute"]) > 100., name,
            "real progress drag did not change the replay clock")


def label(view, key):
    rows = [row for row in view["layout"].get("object_labels", []) if row["key"] == key]
    require(len(rows) == 1, view["view"], "interaction fixture has no unique painted label")
    return rows[0]


def verify(folder, data_dir, expected_size=None, protected_hashes=None):
    folder, data_dir = Path(folder), Path(data_dir)
    sources = {key: data_dir / filename for key, filename in
               (("scene", "scene.json"), ("replay", "replay_existing_root.json"),
                ("sessions", "station_demo_existing_root.json"))}
    digests = {key: sha256(path) for key, path in sources.items()}
    scene, replay, sessions = (read(sources[key]) for key in ("scene", "replay", "sessions"))
    require(validate_demo(sessions), "source sessions", "independent station sessions failed validation")
    station = sessions["stations"]["s0"]
    protected = None
    if protected_hashes:
        protected = read(protected_hashes)
        protected = protected.get("original_network_sha256", protected)
        require(isinstance(protected, dict) and set(protected) == ORIGINAL_SOURCE_FILES,
                "protected source data", "protection baseline does not name the exact original 15 source files")
        for filename, digest in protected.items():
            require(sha256(data_dir / filename) == digest, "protected source data",
                    f"{filename} differs from the original network baseline")
    views, geometries, captures, results = {}, {}, {}, []
    previous_view = previous_geometry = None
    for index, (name, kind, key, action, minute, inside, inspector, selected, menu) in enumerate(VIEWS):
        path = folder / f"{name}.json"
        require(path.is_file() and path.with_suffix(".png").is_file(), name,
                "complete native PNG/JSON capture pair missing")
        view, capture = evidence(path), png_info(path.with_suffix(".png"))
        require(view.get("view") == name and view.get("build_id") == BUILD_ID, name,
                "wrong capture label or stale package BuildId")
        require(view.get("plan") == "existing" and view.get("node") == "root", name,
                "controls changed the original source plan/year")
        require(view.get("station_interior") is inside, name, "wrong city/station mode")
        current_minute = number(view.get("minute"), name, "minute")
        if minute is not None:
            close(current_minute, minute, name, "minute", abs_tol=3. if kind == "drag" else .001, rel_tol=0)
        elif name == "refined-replay-closed":
            close(current_minute, previous_view["minute"], name, "paused clock", rel_tol=0)
        else:
            require(previous_view["minute"] <= current_minute <= previous_view["minute"] + 72., name,
                    "playing clock did not progress within its finite real-time capture interval")
        require(view.get("playing") is (name == "refined-playing"), name,
                "play/pause state disagrees with real native player controls")
        close(view.get("speed"), 12. if index < 3 else 24., name, "speed", rel_tol=0)
        check_network(view, replay)
        context = view.get("city_context")
        require(isinstance(context, dict) and context.get("roads_visible") is True and
                context.get("buildings_visible") is True, name, "refined controls hid the real city context")
        close(context.get("road_instances"), sum(max(0, len(row["points"]) - 1)
                                                for row in scene["roads"]), name,
              "city_context.road_instances", rel_tol=0)
        close(context.get("building_count"), len(scene["buildings"]), name,
              "city_context.building_count", rel_tol=0)
        markers = metrics = None
        if inside:
            require(view.get("selected_site") == "s0" and view.get("selection_kind") == "site", name,
                    "station input fixture targeted another real site")
            markers, metrics = check_markers(view, station), check_interior(view, station)
            if selected is not None:
                require(view.get("interior_selection") == selected, name,
                        "actual selected station model identity is wrong")
        else:
            require(not view.get("interior_bays") and not view.get("interior_visible_vehicles"), name,
                    "returned city retains station session objects")
        geometry = check_geometry(view, capture, "scene", False, inspector)
        require(geometry["replay_open"] is menu, name, "real expanded replay menu state is wrong")
        object_layout = check_layout(view, station if inside else None, markers, capture)
        if kind == "click":
            native_click(view, key, previous_geometry, action)
        elif kind == "hover":
            native_hover(view, key)
        elif kind == "drag":
            native_drag(view, previous_view, .25 if name.endswith("quarter") and
                        not name.endswith("threequarter") else .75)
        else:
            require(not view.get("ui_click", {}).get("dispatched") and
                    not view.get("ui_drag", {}).get("dispatched") and
                    not view.get("ui_hover", {}).get("dispatched"), name,
                    "baseline contains a dispatched synthetic setup input")
        if name == "refined-unhover":
            require(view["layout"]["hovered_label_key"] == "", name,
                    "moving the real cursor off labels retained a hover tier")
            require(label(view, "interior:charger:s0_fast_1")["tier"] == "compact", name,
                    "charger did not return to its compact default label")
        if name in ("refined-hover-charger", "refined-hover-vehicle"):
            require(label(view, key[6:])["tier"] == "hover", name,
                    "real pointer hover did not expand the short status")
        if name == "refined-hover-selected-charger":
            selected_label = label(view, key[6:])
            require(selected_label["tier"] == "selected" and selected_label["hovered"] is True, name,
                    "selected label lost selection priority when the real pointer hovered")
        if name == "refined-playing":
            require(current_minute > previous_view["minute"] + .1, name,
                    "play button toggled its flag without advancing the replay clock")
        views[name], geometries[name], captures[name] = view, geometry, capture
        previous_view, previous_geometry = view, geometry
        results.append({"view": name, "checks": "passed", "native_input": kind,
                        "key": key, "minute": current_minute, "geometry": geometry,
                        "metrics": metrics, "objects": object_layout, "capture": capture})
    dimensions = {(row["width"], row["height"]) for row in captures.values()}
    require(len(dimensions) == 1, "refined sequence", "native capture dimensions changed")
    if expected_size:
        require(dimensions == {tuple(expected_size)}, "refined sequence", "wrong native capture resolution")
    charger_key = "interior:charger:s0_fast_1"
    default = label(views["refined-station"], charger_key)
    hover = label(views["refined-hover-charger"], charger_key)
    require(default["tier"] == "compact" and
            all(abs(before - after) <= .2 for before, after in zip(default["rect"], hover["rect"])) and
            hover["hover_rect"][0] < hover["hover_rect"][2], "refined-hover-charger",
            "hover did not preserve its compact hit target while exposing a separate status tooltip")
    before, after = views["refined-before"]["camera"], views["refined-return"]["camera"]
    close(after["rendered_distance_cm"], before["rendered_distance_cm"], "refined-return",
          "restored city distance", abs_tol=10., rel_tol=0)
    require(math.dist(before["rendered_focus_cm"], after["rendered_focus_cm"]) <= 10.,
            "refined-return", "return did not restore the city camera")
    require(digests == {key: sha256(path) for key, path in sources.items()}, "source data",
            "authoritative scene/replay/sessions changed during verification")
    if protected:
        require(all(sha256(data_dir / filename) == digest for filename, digest in protected.items()),
                "protected source data", "original network data changed during verification")
    return {"checks": "passed", "build_id": BUILD_ID,
            "resolution": list(next(iter(dimensions))), "capture_pairs": len(VIEWS),
            "source_files": {key: {"path": str(path), "sha256": digests[key]}
                             for key, path in sources.items()},
            "original_network_protection": "passed" if protected else "not_requested",
            "views": results,
            "scope": "Real native replay menu/day/speed/jump/drag/play/pause and label hover/selection; compact floating geometry, attribution, minimap/model hit preservation and independent source values.",
            "limit": "Finite captured states. Native PNG visual review is still required. This sequence tests the 09:00 jump button; manual HH:MM entry and right-click/wheel shielding over the expanded replay menu remain source-review paths. Animation smoothness and long-run performance are not established."}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--data-dir", type=Path, default=OUT)
    parser.add_argument("--expected-size", type=parse_size)
    parser.add_argument("--protected-hashes", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    try:
        result = verify(args.folder, args.data_dir, args.expected_size, args.protected_hashes)
    except (OSError, ValueError, KeyError, TypeError, AssertionError, IndexError, OverflowError) as error:
        result = {"checks": "failed", "build_id": BUILD_ID,
                  "error": str(error) or error.__class__.__name__}
    text = json.dumps(result, ensure_ascii=False, indent=2, allow_nan=False)
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(text, encoding="utf-8")
    print(text)
    return 0 if result["checks"] == "passed" else 1


if __name__ == "__main__":
    raise SystemExit(main())
