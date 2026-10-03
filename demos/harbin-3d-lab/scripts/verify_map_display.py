"""Compare data exported by the running UE map against immutable model replays.

Run the packaged game with -LabVisualQA first. This tests the C++ presentation
adapter, not a Python reimplementation substituted for the live renderer.
"""
from collections import defaultdict
import argparse
import json
import math
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    raw = path.read_bytes()
    return json.loads(raw.decode("utf-16" if raw.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig"))


def check(package):
    folder = package / "HarbinCharge/Saved/VisualQA"
    results = []
    for view in ["overview", "energy-site", "year-2026", "region", "playing", "heat-hour", "heat-day", "heat-energy", "energy-chart", "bus-model"]:
        actual = read(folder / f"{view}.json")
        replay = read(ROOT / "output" / f"replay_{actual['plan']}_{actual['node']}.json")
        slot = min(335, int(actual["minute"] / 30))
        window = 1440 if actual["daily"] else 60
        start = int(actual["minute"] / window) * window
        expected = defaultdict(float)
        for flow in replay["flows"]:
            if start <= flow["start"] < start + window:
                expected[flow["route"]] += flow["amount"]
        observed = {row["route"]: row["amount"] for row in actual["map_flows"]}
        assert set(observed) == set(expected), (view, "route membership")
        for route in expected:
            assert math.isclose(observed[route], expected[route], rel_tol=1e-5, abs_tol=1e-5), (view, route)
        field = ("unserved_kwh" if actual["kwh"] else "unserved_requests") if actual["map_mode"] == "gap" else ("demand_kwh" if actual["kwh"] else "arrivals")
        for zid, value in enumerate(actual["heat_values"]):
            expected_heat = sum(replay["zones"][str(zid)][field][start//30:(start+window)//30])
            assert math.isclose(value, expected_heat, rel_tol=1e-5, abs_tol=1e-5), (view, zid, "origin heatmap")
        scale_field = "demand_kwh" if actual["kwh"] else "arrivals"
        expected_max = max(.001, max(sum(z[scale_field][i:i+window//30]) for z in replay["zones"].values() for i in range(0,336,window//30)))
        assert math.isclose(actual["heat_max"], expected_max, rel_tol=1e-5, abs_tol=1e-5), (view,"fixed week scale")
        assert set(actual["stations"]) == set(replay["sites"])
        for sid, displayed in actual["stations"].items():
            site = replay["sites"][sid]
            for field in ("ev", "grid", "waiting", "soc", "pv"):
                assert math.isclose(displayed[field], site[field][slot], rel_tol=1e-5, abs_tol=1e-5), (view, sid, field)
            if displayed["state"] == "正在充电":
                assert site["ev"][slot] > .01
            if displayed["state"] == "充毕仍占位":
                assert site["ev"][slot] <= .01 and site["public_occupied"][slot] > .001
            if not site["assets"]["grid_ready"] or not site["assets"]["active"]:
                assert displayed["state"] == site["construction_state"]
        for fid, displayed in actual["feeders"].items():
            feeder = replay["feeders"][fid]
            assert math.isclose(displayed["load"], feeder["load_kw"][slot], rel_tol=1e-5, abs_tol=1e-5)
            assert math.isclose(displayed["capacity"], feeder["capacity_kw"], rel_tol=1e-5, abs_tol=1e-5)
        assert (folder / f"{view}.png").stat().st_size > 10000
        results.append({"view": view, "slot": slot, "routes": len(observed),
                        "displayed_requests_in_window": sum(observed.values()), "window_minutes": window,
                        "passed": True, "capture": str(folder / f"{view}.png")})
    report = {"scope": "Live UE map adapter vs source replays; includes snapshots, not a city validation or usability certification",
              "passed": True, "views": results}
    (ROOT / "output/map-display-verification.json").write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    print(json.dumps(report, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--package", type=Path, default=ROOT / "dist/HarbinExhibitVisual/Windows")
    check(parser.parse_args().package)
