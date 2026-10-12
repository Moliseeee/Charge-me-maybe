"""Verify geometry emitted by the packaged UE renderer, not a mocked layout.

Run the demo with -LabLayoutQA, then pass its Saved/VisualQA directory.
PNG inspection remains required: bounds checks cannot judge typography or beauty.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path


def contained(rect, bounds, tolerance=1.0):
    left, top, right, bottom = rect
    x0, y0, x1, y1 = bounds
    return (left < right and top < bottom and left >= x0 - tolerance
            and top >= y0 - tolerance and right <= x1 + tolerance
            and bottom <= y1 + tolerance)


def verify(path: Path):
    raw = path.read_bytes()
    data = json.loads(raw.decode("utf-16" if raw.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig"))
    layout = data["layout"]
    width, height = layout["design_width"], layout["design_height"]
    screen = [0, 0, width, height]
    refined = data.get("build_id") == "dark-refined-20261012"
    if refined:
        from verify_refined_ui import check_geometry
        from verify_station_click import png_info
        check_geometry(data, png_info(path.with_suffix(".png")), layout["ui_module"],
                       layout["directory_open"], layout["inspector_visible"])
    elif "ui_module" in layout:
        assert width >= 1279 and height >= 719, (path.name, "minimum canvas", width, height)
        assert layout["ui_module"] in {"scene", "analysis", "experiment"}, (path.name, "unknown module")
        for name in ("map", "rail", "timeline"):
            assert contained(layout[name], screen), (path.name, name, layout[name], screen)
        assert layout["rail"][2] < layout["map"][0], "navigation rail overlaps map"
        for name, flag in (("directory", "directory_open"), ("inspector", "inspector_visible")):
            bounds = layout[name]
            active = bounds[0] < bounds[2] and bounds[1] < bounds[3]
            assert isinstance(layout[flag], bool) and active is layout[flag], (path.name, name, "visibility mismatch")
            if active:
                assert contained(bounds, screen), (path.name, name, bounds, screen)
                assert bounds[2] < layout["map"][0] if name == "directory" else bounds[0] > layout["map"][2], (path.name, name, "panel overlaps map")
            else:
                assert bounds[0] <= bounds[2] and bounds[1] <= bounds[3], (path.name, name, "inverted collapsed panel")
    else:
        # Historical captures retain their original canvas and always-on panels.
        assert width >= 1919 and height >= 999, (path.name, "minimum canvas", width, height)
        for name in ("map", "left", "right", "timeline"):
            assert contained(layout[name], screen), (path.name, name, layout[name], screen)
        assert layout["left"][2] < layout["map"][0], "left panel overlaps map"
        assert layout["right"][0] > layout["map"][2], "right panel overlaps map"
    if not refined:
        assert layout["map"][3] < layout["timeline"][1], "timeline overlaps map"
    stations = {k: v for k, v in layout.items() if k in {f"s{i}" for i in range(6)}}
    for name, rect in stations.items():
        assert contained(rect, layout["map"]), (path.name, name, rect)
    # Site-card collision is independently checked; cell/feeder labels are visual QA.
    names = sorted(stations)
    for i, first in enumerate(names):
        for second in names[i + 1:]:
            a, b = stations[first], stations[second]
            overlap = max(a[0], b[0]) < min(a[2], b[2]) and max(a[1], b[1]) < min(a[3], b[3])
            assert not overlap, (path.name, "station overlap", first, second)
    assert path.with_suffix(".png").exists(), (path.name, "missing rendered screenshot")
    return {"view": data["view"], "pixels": [layout["viewport_width"], layout["viewport_height"]],
            "slate_canvas": [round(width, 2), round(height, 2)], "station_cards": len(stations),
            "geometry_checks": "passed"}


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("folder", type=Path)
    args = parser.parse_args()
    paths = [args.folder / f"layout-{i}.json" for i in range(4)]
    results = [verify(path) for path in paths]
    print(json.dumps(results, ensure_ascii=False, indent=2))
