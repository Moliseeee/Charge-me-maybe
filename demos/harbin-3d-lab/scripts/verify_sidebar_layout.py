"""Accept scheme 1 using native -LabSidebarQA captures and source data.

This verifier never builds screenshots, clicks or layout evidence. UE must first
produce every PNG/JSON pair using real Slate controls. Source replay and station
sessions remain separate oracles for values; exported painted/widget geometry
establishes clipping, available map space and collapsed control availability.
Inspect the actual PNGs separately to assess appearance and text readability.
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
    check_click as check_object_click, check_interior,
    check_layout as check_object_layout, check_markers, check_network,
    contains, overlaps, parse_size, rect, vector,
)
from lab.common import OUT, read, sha256
from lab.station_detail import validate_demo

BUILD_ID = "dark-directory-20261012"
# Explicit full sequence: omission of a failed control cannot yield acceptance.
# name, actual click key, resulting business action, inside, module, directory,
# inspector, selected station object. UI-only actions are verified by state.
VIEWS = (
    ("sidebar-before", None, None, False, "scene", False, False, None),
    ("sidebar-directory", "ui:directory", None, False, "scene", True, False, None),
    ("sidebar-station", "site:s0", "site:s0", True, "scene", False, False, None),
    ("sidebar-station-directory", "ui:directory", None, True, "scene", True, False, None),
    ("sidebar-charger", "interior:charger:s0_fast_1", "interior:charger:s0_fast_1",
     True, "scene", False, True, "s0_fast_1"),
    ("sidebar-related-vehicle", "ui:related-vehicle", "interior:vehicle:s0_v0004",
     True, "scene", False, True, "s0_v0004"),
    ("sidebar-related-charger", "interior:charger-focus", "interior:charger:s0_fast_1",
     True, "scene", False, True, "s0_fast_1"),
    ("sidebar-inspector-closed", "ui:inspector-close", None,
     True, "scene", False, False, "s0_fast_1"),
    ("sidebar-label-reopen", "label:interior:charger:s0_fast_1", "interior:charger:s0_fast_1",
     True, "scene", False, True, "s0_fast_1"),
    ("sidebar-station-overview", "interior:overview", "interior:overview",
     True, "scene", False, False, ""),
    ("sidebar-return", "interior:exit", "interior:exit",
     False, "scene", False, False, None),
    ("sidebar-analysis", "ui:analysis", None,
     False, "analysis", False, True, None),
    ("sidebar-scene", "ui:scene", None, False, "scene", False, False, None),
    ("sidebar-experiment", "ui:experiment", None,
     False, "experiment", False, False, None),
    ("sidebar-scene-again", "ui:scene", None,
     False, "scene", False, False, None),
)


def has_area(bounds):
    return bounds[0] < bounds[2] and bounds[1] < bounds[3]


def panel(layout, field, view, screen, expected_visible=None):
    bounds = vector(layout.get(field), view, f"layout.{field}", 4)
    require(bounds[0] <= bounds[2] and bounds[1] <= bounds[3], view,
            f"layout.{field} has inverted bounds")
    visible = has_area(bounds)
    if expected_visible is not None:
        require(visible is expected_visible, view,
                f"{field} bounds disagree with painted visibility")
    if visible:
        require(contains(screen, bounds[:2]) and contains(screen, bounds[2:]),
                view, f"{field} leaves the native allocated surface")
    return bounds


def check_controls(layout, name, screen):
    controls = layout.get("controls")
    require(isinstance(controls, list) and controls, name,
            "real visible Slate control bounds are absent")
    result = {}
    for index, row in enumerate(controls):
        field = f"layout.controls[{index}]"
        require(isinstance(row, dict) and isinstance(row.get("key"), str)
                and row["key"], name, f"{field} control identity missing")
        require(row.get("enabled") is True, name,
                f"{field} is not an enabled native interaction target")
        bounds = rect(row.get("rect"), name, f"{field}.rect")
        require(contains(screen, bounds[:2], 1.) and contains(screen, bounds[2:], 1.),
                name, f"{row['key']} visible control leaves the allocated surface")
        result.setdefault(row["key"], []).append(bounds)
    require({"ui:scene", "ui:analysis", "ui:experiment", "ui:directory"}
            <= set(result), name, "primary navigation or directory control is missing")
    return result


def check_geometry(view, capture, module, directory, inspector):
    if view.get("build_id") == "dark-refined-20261012":
        from verify_refined_ui import check_geometry as check_refined_geometry
        return check_refined_geometry(view, capture, module, directory, inspector)
    name, layout = view["view"], view.get("layout")
    require(isinstance(layout, dict), name, "native layout evidence missing")
    for field, value in (("ui_module", module), ("directory_open", directory),
                         ("inspector_visible", inspector)):
        matches = (layout.get(field) is value if isinstance(value, bool)
                   else layout.get(field) == value)
        require(matches, name, f"wrong {field}: expected {value}")
    width = number(layout.get("design_width"), name, "layout.design_width")
    height = number(layout.get("design_height"), name, "layout.design_height")
    require(width >= 1279 and height >= 719, name, "minimum 1280×720 design was not allocated")
    screen = [0., 0., width, height]
    close(layout.get("viewport_width"), capture["width"], name,
          "layout.viewport_width", rel_tol=0)
    close(layout.get("viewport_height"), capture["height"], name,
          "layout.viewport_height", rel_tol=0)
    map_box = panel(layout, "map", name, screen, True)
    rail = panel(layout, "rail", name, screen, True)
    drawer = panel(layout, "directory", name, screen, directory)
    detail = panel(layout, "inspector", name, screen, inspector)
    timeline = panel(layout, "timeline", name, screen, True)
    # The world/label hit surface must use the same clear region as the panels.
    for field, bounds in (("rail", rail), ("directory", drawer),
                          ("inspector", detail), ("timeline", timeline)):
        require(not has_area(bounds) or not overlaps(map_box, bounds, 1.), name,
                f"map object hit surface overlaps visible {field}")
    require(not directory or drawer[2] <= map_box[0] + 1., name,
            "expanded directory is not on the left of the usable map")
    require(not inspector or detail[0] >= map_box[2] - 1., name,
            "opened inspector is not on the right of the usable map")
    require(map_box[3] <= timeline[1] + 1., name, "timeline covers map labels or object hit targets")
    if module == "scene" and not directory and not inspector:
        require((map_box[2] - map_box[0]) / width >= .85, name,
                "collapsed side panels do not restore a broad scene viewport")
    controls = check_controls(layout, name, screen)
    require(("ui:inspector-close" in controls) is inspector, name,
            "inspector close control is absent or retained after its panel collapses")
    if module == "scene":
        if view["station_interior"]:
            require(("interior:charger:s0_fast_1" in controls) is directory, name,
                    "charger directory control disagrees with collapsed/expanded directory")
            require("interior:overview" in controls and "interior:exit" in controls,
                    name, "station/city return controls are missing")
        else:
            require(("site:s0" in controls) is directory, name,
                    "site directory control disagrees with collapsed/expanded directory")
    return {"map": map_box, "rail": rail, "directory": drawer,
            "inspector": detail, "timeline": timeline,
            "visible_control_count": sum(map(len, controls.values())),
            "visible_control_keys": sorted(controls)}


def check_native_click(view, key, action, previous):
    name = view["view"]
    click = view.get("ui_click")
    if key is None:
        require(not click or not click.get("dispatched"), name,
                "baseline contains a dispatched click")
        return
    require(isinstance(click, dict) and click.get("key") == key, name,
            "real Slate click did not target the fixture control")
    require(click.get("hit_target") is True and click.get("down_handled") is True
            and click.get("dispatched") is True and click.get("up_handled") is True,
            name, "Slate control did not handle the actual press/release")
    for axis in ("x", "y"):
        number(click.get(axis), name, f"ui_click.{axis}")
    if not key.startswith(("label:", "model:", "map:")):
        require(previous is not None and key in previous["visible_control_keys"], name,
                "fixture clicked a control absent from the preceding native painted frame")
    if action is not None:
        check_object_click(view, key, action)


def verify(folder, data_dir, expected_size=None, expected_build_id=BUILD_ID):
    folder, data_dir = Path(folder), Path(data_dir)
    source_paths = {"scene": data_dir / "scene.json",
                    "replay": data_dir / "replay_existing_root.json",
                    "sessions": data_dir / "station_demo_existing_root.json"}
    digests = {key: sha256(path) for key, path in source_paths.items()}
    sources = {key: read(path) for key, path in source_paths.items()}
    require(validate_demo(sources["sessions"]), "source sessions",
            "independent station sessions failed validation")
    scene, replay = sources["scene"], sources["replay"]
    station = sources["sessions"]["stations"]["s0"]
    occupant = next(row for row in station["vehicles"]
                    if row["bay_id"] == "s0_fast_1" and row["enter_min"] <= 583 < row["leave_min"])
    require(occupant["id"] == "s0_v0004", "source sessions",
            "association fixture no longer describes the actual occupant")
    results, views, geometry, captures = [], {}, {}, {}
    previous = None
    for name, key, action, inside, module, directory, inspector, selected in VIEWS:
        path = folder / f"{name}.json"
        require(path.is_file() and path.with_suffix(".png").is_file(), name,
                "complete native PNG/JSON capture pair missing")
        view, capture = evidence(path), png_info(path.with_suffix(".png"))
        require(view.get("view") == name and view.get("build_id") == expected_build_id,
                name, "wrong capture label or package build marker")
        require(view.get("plan") == "existing" and view.get("node") == "root",
                name, "navigation changed the source plan or year")
        close(view.get("minute"), 583., name, "minute", rel_tol=0)
        require(view.get("station_interior") is inside, name, "wrong city/station state")
        check_network(view, replay)
        context = view.get("city_context")
        require(isinstance(context, dict) and context.get("roads_visible") is True
                and context.get("buildings_visible") is True, name,
                "navigation hid the surrounding city")
        close(context.get("road_instances"), sum(max(0, len(row["points"]) - 1)
                                                 for row in scene["roads"]), name,
              "city_context.road_instances", rel_tol=0)
        close(context.get("building_count"), len(scene["buildings"]), name,
              "city_context.building_count", rel_tol=0)
        metrics = markers = None
        if inside:
            require(view.get("selected_site") == "s0", name, "wrong station source")
            metrics, markers = check_interior(view, station), check_markers(view, station)
            if selected is not None:
                require(view.get("interior_selection") == selected, name,
                        "selection identity disagrees with the clicked source object")
        else:
            require(not view.get("interior_bays") and not view.get("interior_visible_vehicles"),
                    name, "city/module view retains station session objects")
        layout = check_geometry(view, capture, module, directory, inspector)
        label_layout = check_object_layout(view, station if inside else None, markers, capture)
        check_native_click(view, key, action, previous)
        views[name], geometry[name], captures[name] = view, layout, capture
        previous = layout
        results.append({"view": name, "checks": "passed", "module": module,
                        "native_click": key, "directory_open": directory,
                        "inspector_visible": inspector, "geometry": layout,
                        "metrics": metrics, "labels": label_layout, "capture": capture})
    dimensions = {(row["width"], row["height"]) for row in captures.values()}
    require(len(dimensions) == 1, "sidebar sequence", "capture resolution changed")
    if expected_size:
        require(dimensions == {tuple(expected_size)}, "sidebar sequence",
                f"captures do not have requested native resolution {expected_size}")
    require(geometry["sidebar-directory"]["map"][0] > geometry["sidebar-before"]["map"][0] + 100.,
            "sidebar-directory", "directory did not reflow the map hit surface")
    require(geometry["sidebar-inspector-closed"]["map"][2]
            > geometry["sidebar-related-charger"]["map"][2] + 100.,
            "sidebar-inspector-closed", "closing inspector did not restore scene space")
    a, b = views["sidebar-related-charger"]["camera"], views["sidebar-inspector-closed"]["camera"]
    close(b["distance_cm"], a["distance_cm"], "sidebar-inspector-closed",
          "camera target distance", rel_tol=0)
    require(math.dist(vector(a["focus_cm"], "sidebar-related-charger", "camera.focus_cm", 3),
                          vector(b["focus_cm"], "sidebar-inspector-closed", "camera.focus_cm", 3)) <= 1.,
            "sidebar-inspector-closed", "closing inspector moved the camera target")
    before, after = views["sidebar-before"]["camera"], views["sidebar-return"]["camera"]
    close(after["rendered_distance_cm"], before["rendered_distance_cm"], "sidebar-return",
          "restored city distance", abs_tol=10., rel_tol=0)
    require(math.dist(before["rendered_focus_cm"], after["rendered_focus_cm"]) <= 10.,
            "sidebar-return", "city return did not restore the pre-entry focus")
    require(digests == {key: sha256(path) for key, path in source_paths.items()},
            "source data", "source scene/replay/sessions changed during verification")
    return {"checks": "passed", "build_id": expected_build_id,
            "resolution": list(next(iter(dimensions))),
            "source_files": {key: {"path": str(path), "sha256": digests[key]}
                             for key, path in source_paths.items()},
            "views": results,
            "scope": "Native Slate clicks, painted visible control bounds and collapse/reflow, source-correct charger/vehicle associations, surrounding city and original replay values.",
            "limit": "Finite captured states; actual PNG visual inspection remains necessary. This does not establish animation smoothness, typography quality or long-run performance."}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, help="Packaged HarbinCharge/Saved/VisualQA folder")
    parser.add_argument("--data-dir", type=Path, default=OUT)
    parser.add_argument("--expected-size", type=parse_size)
    parser.add_argument("--expected-build-id", default=BUILD_ID)
    parser.add_argument("--output", type=Path)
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
