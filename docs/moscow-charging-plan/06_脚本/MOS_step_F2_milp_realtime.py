# -*- coding: utf-8 -*-
"""Real-road-time variant of the Moscow charging siting MILP.

Only the reachability graph differs from MOS_step_F_milp.py: an allocation
edge exists when the repaired road-network travel time is at most the chosen
threshold. Candidate screening, K=8, demand, capacity, cost, grid constraints,
solver seed, and epsilon-lexicographic objectives remain unchanged.

By default this runs 10/18/30 minute sensitivity cases and writes
MOS_milp_v3.0.0.csv. Station rows are emitted for the 18-minute main case.
"""
from __future__ import annotations

import argparse
import csv
import json
import math
import re
from collections import defaultdict
from pathlib import Path

import numpy as np

import MOS_step_F_milp as base

SEED = 20261014
VERSION = "v3.0.0"
K_NEAR = 8
MAIN_THRESHOLD_MIN = 18.0
SENSITIVITY_MIN = (10.0, 18.0, 30.0)
SPATIAL_THIN_KM = 1.0

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
MINPUT = ROOT / "01_数据" / "模型输入"
CLEAN = ROOT / "01_数据" / "清洗"
TRAVEL_MATRIX = ROOT / "03_输出" / "结果" / "MOS_travel_matrix.npz"
RESULT = ROOT / "03_输出" / "结果" / f"MOS_milp_{VERSION}.csv"


def rows(path: Path):
    with path.open(encoding="utf-8-sig", newline="") as f:
        return list(csv.DictReader(f))


def number(value):
    if value in (None, ""):
        return None
    m = re.search(r"-?\d+(?:[.,]\d+)?", str(value).replace(" ", ""))
    return float(m.group().replace(",", ".")) if m else None


def norm_status(value):
    s = (value or "").lower()
    if "зелен" in s:
        return "green"
    if "желт" in s:
        return "yellow"
    if "красн" in s:
        return "red"
    return "unknown"


def norm_grid_name(value):
    return re.sub(r"^ПС\s+[\d/,\s]+кВ\s*", "", value or "", flags=re.I).strip().lower()


def load_static_inputs():
    """Load all non-reachability inputs exactly as in the v2 model."""
    params = json.loads((MINPUT / "MOS_params.json").read_text(encoding="utf-8"))
    total = float(params["demand"]["private_MWh_d"]) + float(params["demand"]["taxi_MWh_d"])
    pop = {int(r["taz_id"]): float(r["pop_300m_radius"] or 0)
           for r in rows(MINPUT / "MOS_taz_population.csv")}
    taz_raw = rows(MINPUT / "MOS_taz_node.csv")
    taz_ids = np.array([int(r["taz_id"]) for r in taz_raw], dtype=np.int32)
    weights = np.array([pop.get(int(i), 0.0) for i in taz_ids])
    weights = weights / weights.sum() if weights.sum() else np.full(len(weights), 1 / len(weights))
    demand = total * weights

    sites, seen = [], set()
    for filename in ("MOS_M1b_parking_grid.csv", "MOS_M2_extended.csv"):
        for r in rows(MINPUT / filename):
            uid = r["osm_id"] if "/" in r["osm_id"] else "node/" + r["osm_id"]
            if uid in seen:
                continue
            seen.add(uid)
            sites.append({"uid": uid, "lon": float(r["lon"]), "lat": float(r["lat"]),
                          "tier": r.get("tier", "B") or "B", "type": r.get("source_type", "")})
    sx = np.array([s["lon"] for s in sites])
    sy = np.array([s["lat"] for s in sites])

    cap = []
    for r in rows(CLEAN / "MOS_PS_capacity.csv"):
        allowed = number(r.get("allowed_MVA"))
        if "Москва" in r.get("location", "") and allowed is not None:
            cap.append({"name": r.get("name", ""), "key": norm_grid_name(r.get("name", "")),
                        "allowed": allowed, "status": norm_status(r.get("status", ""))})
    by_name = {g["key"]: g for g in cap if g["key"]}
    matched = []
    for r in rows(MINPUT / "MOS_substations.csv"):
        lon, lat = number(r.get("lon")), number(r.get("lat"))
        key = (r.get("name") or "").strip().lower()
        if lon is not None and lat is not None and key in by_name:
            matched.append((lon, lat, by_name[key]))
    if not matched:
        raise RuntimeError("No OSM-to-capacity substation matches")

    km_lon = 111.32 * math.cos(math.radians(55.75))
    km_lat = 110.57
    rp = np.array([[p[0], p[1]] for p in matched])
    dg = np.sqrt(((sx[:, None] - rp[None, :, 0]) * km_lon) ** 2 +
                 ((sy[:, None] - rp[None, :, 1]) * km_lat) ** 2)
    grid_idx = dg.argmin(axis=1).astype(np.int32)
    grid_dist = dg[np.arange(len(sites)), grid_idx]
    eligible = np.array([matched[int(g)][2]["status"] != "red" and
                         matched[int(g)][2]["allowed"] > 0 for g in grid_idx])

    # Same deterministic 1 km candidate screen as v2.
    cells = {}
    for j in np.flatnonzero(eligible):
        key = (int(math.floor(sx[j] * km_lon / SPATIAL_THIN_KM)),
               int(math.floor(sy[j] * km_lat / SPATIAL_THIN_KM)))
        rank = (0 if sites[j]["tier"] == "A" else 1, sites[j]["uid"])
        if key not in cells or rank < cells[key][0]:
            cells[key] = (rank, int(j))
    screened = np.array(sorted(v[1] for v in cells.values()), dtype=np.int32)

    with np.load(TRAVEL_MATRIX, allow_pickle=True) as data:
        required = {"T", "taz_n", "site_n", "max_min"}
        if not required.issubset(data.files):
            raise RuntimeError(f"Travel matrix keys {data.files}, expected {sorted(required)}")
        T = np.asarray(data["T"], dtype=float)
        matrix_max_min = float(np.asarray(data["max_min"]).reshape(-1)[0])
        taz_n = np.asarray(data["taz_n"])
        site_n = np.asarray(data["site_n"])
    expected = (len(taz_ids), len(sites))
    if T.shape != expected or len(taz_n) != expected[0] or len(site_n) != expected[1]:
        raise RuntimeError(f"Matrix/order dimensions {T.shape}/{len(taz_n)}/{len(site_n)}, expected {expected}")

    return {"params": params, "total": total, "taz_ids": taz_ids, "demand": demand,
            "all_sites": sites, "grid_idx": grid_idx, "grid_dist_all": grid_dist,
            "matched": matched, "screened": screened, "red_sites": int((~eligible).sum()),
            "T": T, "matrix_max_min": matrix_max_min}


def problem_at_threshold(static, threshold_min):
    """Replace v2's Euclidean edge test with T[i,j] <= threshold, retaining nearest K."""
    if threshold_min > static["matrix_max_min"] + 1e-9:
        raise ValueError("Threshold exceeds the matrix truncation limit")
    edge_i, edge_old_j, edge_time = [], [], []
    screened = static["screened"]
    T = static["T"]
    taz_has_any = np.isfinite(T).any(axis=1)
    taz_has_threshold = np.zeros(T.shape[0], dtype=bool)
    for i in range(T.shape[0]):
        ti = T[i, screened]
        valid_pos = np.flatnonzero(ti <= threshold_min)
        if len(valid_pos) > K_NEAR:
            order = np.argsort(ti[valid_pos], kind="stable")[:K_NEAR]
            valid_pos = valid_pos[order]
        if len(valid_pos):
            taz_has_threshold[i] = True
        for pos in valid_pos:
            j = int(screened[pos])
            edge_i.append(i); edge_old_j.append(j); edge_time.append(float(T[i, j]))
    used_old = sorted(set(edge_old_j))
    old_to_new = {old: new for new, old in enumerate(used_old)}
    sites = [static["all_sites"][j] for j in used_old]
    return {"params": static["params"], "total": static["total"],
            "taz_ids": static["taz_ids"], "demand": static["demand"], "sites": sites,
            "grid": np.array([static["grid_idx"][j] for j in used_old], dtype=np.int32),
            "grid_dist": np.array([static["grid_dist_all"][j] for j in used_old]),
            "matched": static["matched"],
            "edge_i": np.asarray(edge_i, dtype=np.int32),
            "edge_j": np.asarray([old_to_new[j] for j in edge_old_j], dtype=np.int32),
            "edge_time": np.asarray(edge_time), "edge_dist": np.asarray(edge_time),
            "raw_sites": len(static["all_sites"]), "screened_sites": len(screened),
            "red_sites": static["red_sites"], "threshold_min": float(threshold_min),
            "isolated_matrix_count": int((~taz_has_any).sum()),
            "no_edge_count": int((~taz_has_threshold).sum()),
            "no_edge_demand_MWh_d": float(static["demand"][~taz_has_threshold].sum())}


def audit_solution(p, r):
    base.audit_solution(p, r)
    if r.get("feasible"):
        r["max_used_edge_time_min"] = (float(np.max(p["edge_time"][r["y"] > 1e-9]))
                                         if np.any(r["y"] > 1e-9) else 0.0)


def solve_case(static, threshold, time_limit):
    p = problem_at_threshold(static, threshold)
    primary = base.solve(p, "service", time_limit=time_limit, mip_gap=1e-8)
    if not primary.get("feasible"):
        raise RuntimeError(f"{threshold:g} min primary failed: {primary['status']}")
    service_floor = max(0.0, primary["served"] - p["total"] * 1e-4)
    lex = base.solve(p, "cost", served_floor=service_floor, time_limit=time_limit,
                     warm=base.greedy_warm(p, target_service=service_floor / p["total"]))
    if not lex.get("feasible"):
        raise RuntimeError(f"{threshold:g} min secondary failed: {lex['status']}")
    audit_solution(p, primary); audit_solution(p, lex)
    return p, primary, lex


def result_row(threshold, p, primary, lex):
    return {
        "record_type": "summary" if threshold == MAIN_THRESHOLD_MIN else "sensitivity",
        "label": f"travel_time_{threshold:g}min",
        "threshold_min": threshold,
        "solver_status": lex["status"], "solve_seconds": round(lex["elapsed"], 3),
        "mip_gap": lex["gap"], "service_pct": round(100 * lex["service"], 5),
        "served_MWh_d": round(lex["served"], 6),
        "unserved_MWh_d": round(p["total"] - lex["served"], 6),
        "capex_MRUB": round(lex["capex"] / 1e6, 3),
        "stations": int(np.sum(lex["x"] > 0.5)), "units": int(round(lex["u"].sum())),
        "primary_status": primary["status"], "primary_solve_seconds": round(primary["elapsed"], 3),
        "primary_gap": primary["gap"], "primary_service_pct": round(100 * primary["service"], 5),
        "primary_served_MWh_d": round(primary["served"], 6),
        "variables": lex["ncol"], "constraints": lex["nrow"], "nonzeros": lex["nnz"],
        "raw_candidates": p["raw_sites"], "screened_candidates": p["screened_sites"],
        "active_candidates": len(p["sites"]), "allocation_edges": len(p["edge_i"]), "K_near": K_NEAR,
        "matrix_isolated_TAZ": p["isolated_matrix_count"], "no_edge_TAZ": p["no_edge_count"],
        "no_edge_demand_MWh_d": round(p["no_edge_demand_MWh_d"], 6),
        "q_unit_MWh_d": base.Q_UNIT, "fixed_site_MRUB": base.FIXED_SITE_RUB / 1e6,
        "unit_capex_MRUB": base.UNIT_CAPEX_RUB / 1e6, "seed": SEED,
        "max_demand_residual": lex["max_demand_residual"],
        "max_site_capacity_violation": lex["max_site_capacity_violation"],
        "max_grid_capacity_violation": lex["max_grid_capacity_violation"],
        "max_integrality_residual": lex["max_integrality_residual"],
        "max_used_edge_time_min": lex["max_used_edge_time_min"],
    }


def station_rows(p, lex):
    by_site = defaultdict(list)
    for e, j in enumerate(p["edge_j"]):
        by_site[int(j)].append(e)
    out = []
    for j in np.flatnonzero(lex["x"] > 0.5):
        g = int(p["grid"][j]); gd = p["matched"][g][2]
        allocated = float(sum(lex["y"][e] for e in by_site[int(j)]))
        used_times = [p["edge_time"][e] for e in by_site[int(j)] if lex["y"][e] > 1e-9]
        out.append({"record_type": "station", "label": p["sites"][j]["uid"],
                    "threshold_min": MAIN_THRESHOLD_MIN, "solver_status": lex["status"],
                    "solve_seconds": round(lex["elapsed"], 3), "mip_gap": lex["gap"],
                    "service_pct": round(100 * lex["service"], 5),
                    "capex_MRUB": round(lex["capex"] / 1e6, 3),
                    "site_uid": p["sites"][j]["uid"], "lon": p["sites"][j]["lon"],
                    "lat": p["sites"][j]["lat"], "tier": p["sites"][j]["tier"],
                    "source_type": p["sites"][j]["type"], "units": int(round(lex["u"][j])),
                    "ports": 2 * int(round(lex["u"][j])),
                    "allocated_MWh_d": round(allocated, 6),
                    "capacity_MWh_d": round(base.Q_UNIT * lex["u"][j], 6),
                    "max_allocated_travel_min": round(max(used_times), 6) if used_times else 0.0,
                    "grid_name": gd["name"], "grid_status": gd["status"],
                    "grid_allowed_MVA": gd["allowed"],
                    "grid_distance_km": round(float(p["grid_dist"][j]), 4)})
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--time-limit", type=float, default=60.0, help="seconds for each MILP stage")
    ap.add_argument("--thresholds", type=float, nargs="+", default=list(SENSITIVITY_MIN))
    args = ap.parse_args()
    np.random.seed(SEED)
    # base.solve reads these module globals; explicitly pin them to the v2 values.
    base.SEED = SEED
    static = load_static_inputs()
    output = []
    main_payload = None
    for threshold in args.thresholds:
        print(f"Solving threshold={threshold:g} min ...", flush=True)
        p, primary, lex = solve_case(static, float(threshold), args.time_limit)
        output.append(result_row(float(threshold), p, primary, lex))
        print(f"  primary {primary['status']}: {100*primary['service']:.5f}%, "
              f"gap={primary['gap']:.6g}, {primary['elapsed']:.2f}s", flush=True)
        print(f"  secondary {lex['status']}: {int(np.sum(lex['x']>.5))} stations, "
              f"{int(round(lex['u'].sum()))} units, {lex['capex']/1e6:.1f} MRUB, "
              f"gap={lex['gap']:.6g}, {lex['elapsed']:.2f}s", flush=True)
        if abs(float(threshold) - MAIN_THRESHOLD_MIN) < 1e-9:
            main_payload = (p, lex)
    if main_payload is None:
        raise RuntimeError("The required 18-minute main case was not requested")
    output.extend(station_rows(*main_payload))
    fields = []
    for row in output:
        for key in row:
            if key not in fields:
                fields.append(key)
    RESULT.parent.mkdir(parents=True, exist_ok=True)
    with RESULT.open("w", encoding="utf-8-sig", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=fields, extrasaction="ignore")
        writer.writeheader(); writer.writerows(output)
    print(f"Output: {RESULT}")


if __name__ == "__main__":
    main()
