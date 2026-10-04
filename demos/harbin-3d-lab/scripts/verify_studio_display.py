"""Check renderer evidence for selection, empty states and animation clocks.

Run the packaged UE program with -LabVisualQA. These checks inspect real rendered
screenshots and JSON exports. Visual taste and perceived smoothness still require
manual inspection; frame profiling is reported separately.
"""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image


def read(path):
    raw = path.read_bytes()
    return json.loads(raw.decode("utf-16" if raw[:2] == b"\xff\xfe" else "utf-8-sig"))


def check(folder):
    views = {name: read(folder / f"{name}.json") for name in
             ("overview", "energy-chart", "candidate", "cell", "bus-model",
              "pulse-a", "pulse-b", "flow-motion", "flow-breath-a", "flow-breath-b")}
    assert views["energy-chart"]["detail_tab"] == "energy"
    assert views["candidate"]["detail_tab"] == "build"
    assert views["candidate"]["selected_site"] == "s4"
    assert views["candidate"]["stations"]["s4"]["state"] == "候选未建"
    assert views["cell"]["selection_kind"] == "cell"
    assert views["cell"]["selected_cell"] == 7
    assert views["bus-model"]["selection_kind"] == "bus"
    a, b, motion = [views[name] for name in ("pulse-a", "pulse-b", "flow-motion")]
    assert a["minute"] == b["minute"], "paused model time changed"
    assert a["flow_clock"] == b["flow_clock"], "flow animation moved while paused"
    assert abs(a["pulse"] - b["pulse"]) > .8, "selection breathing not changing"
    assert motion["flow_clock"] > b["flow_clock"], "playing flow clock not advancing"
    assert motion["minute"] > b["minute"], "playing simulation time not advancing"
    assert a["map_flows"] == b["map_flows"], "animation changed model flow counts"
    pa, pb = [np.asarray(Image.open(folder / f"pulse-{suffix}.png").convert("RGB"), dtype=float)
              for suffix in ("a", "b")]
    pixel_difference = float(np.mean(np.abs(pa - pb)))
    assert pixel_difference > .01, "rendered paused selection did not change"
    fa, fb = [views[name] for name in ("flow-breath-a", "flow-breath-b")]
    assert fa["minute"] == fb["minute"], "breathing changed paused model time"
    assert fa["flow_clock"] == fb["flow_clock"], "paused flow tails moved"
    assert fa["map_flows"] == fb["map_flows"], "breathing changed request volumes"
    assert abs(fa["traffic_pulse"] - fb["traffic_pulse"]) > .8
    ia, ib = [np.asarray(Image.open(folder / f"flow-breath-{suffix}.png").convert("RGB"), dtype=float)
              for suffix in ("a", "b")]
    ih, iw = ia.shape[:2]
    # Map interior excludes top/side/bottom controls. Paused overview has no
    # selected ground polygon, so this detects the actual traffic-layer pulse.
    diff = np.abs(ia[int(ih*.25):int(ih*.85), int(iw*.16):int(iw*.79)] -
                  ib[int(ih*.25):int(ih*.85), int(iw*.16):int(iw*.79)])
    traffic_pixel_difference = float(diff.mean())
    traffic_changed_fraction = float((diff.max(axis=2) > 10).mean())
    assert traffic_pixel_difference > .2, "rendered traffic breathing too faint or absent"
    assert traffic_changed_fraction > .005, "too few map pixels show traffic breathing"
    # The panel surface must be dark; catches an un-tinted white Slate draw box.
    im = np.asarray(Image.open(folder / "overview.png").convert("RGB"))
    h, w = im.shape[:2]
    panel = im[int(h * .55):int(h * .75), int(w * .86):int(w * .98)]
    assert float(np.median(panel)) < 70, "dark inspector surface missing"
    return {"checks": "passed", "views": list(views),
            "render_size": [w, h], "paused_pulse": [a["pulse"], b["pulse"]],
            "paused_frame_mean_pixel_difference": pixel_difference,
            "paused_traffic_pulse": [fa["traffic_pulse"], fb["traffic_pulse"]],
            "traffic_map_mean_pixel_difference": traffic_pixel_difference,
            "traffic_map_changed_fraction": traffic_changed_fraction,
            "flow_clock_advanced_seconds": motion["flow_clock"] - b["flow_clock"],
            "model_flow_counts_unchanged_while_pulsing": True}


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("folder", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    report = json.dumps(check(args.folder), ensure_ascii=False, indent=2)
    if args.output:
        args.output.write_text(report, encoding="utf-8")
    print(report)
