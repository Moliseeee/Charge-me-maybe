# -*- coding: utf-8 -*-
"""Static joint siting-sizing-allocation MILP for Moscow charging planning.

Dependencies: Python stdlib, numpy, highspy.  Existing inputs are read-only.
The single output CSV contains summary, comparison/frontier, and station records.
"""
from __future__ import annotations

import argparse
import csv
import json
import math
import re
import time
from collections import Counter, defaultdict
from pathlib import Path

import highspy
import numpy as np

SEED = 20261014
VERSION = "v2.0.0"
K_NEAR = 8
MAX_KM = 3.0
GRID_SHARE = 1.0
UNIT_KW = 150.0
POWER_FACTOR = 0.90
MVA_PER_UNIT = UNIT_KW / 1000.0 / POWER_FACTOR
EFFECTIVE_HOURS = 12.0
EFFECTIVE_UTIL = 0.15
Q_UNIT = UNIT_KW * EFFECTIVE_HOURS * EFFECTIVE_UTIL / 1000.0  # MWh/day
SITE_UNIT_CAP = 30
SPATIAL_THIN_KM = 1.0  # deterministic tractability screen before per-TAZ nearest-K
# The source provides only 18 MRUB per 3-unit pool, not a verified civil-works split.
# Baseline therefore uses F_j=0 and C_j=6 MRUB/unit; a nonzero F is an explicit future input.
FIXED_SITE_RUB = 0.0
UNIT_CAPEX_RUB = 6_000_000.0
GREEDY_SERVICE = 0.5170
GREEDY_COST_RUB = 1_188_000_000.0  # legacy 198 units * 6 MRUB/unit
INF = highspy.kHighsInf

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
MINPUT = ROOT / "01_数据" / "模型输入"
CLEAN = ROOT / "01_数据" / "清洗"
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


def load_problem():
    params = json.loads((MINPUT / "MOS_params.json").read_text(encoding="utf-8"))
    total_demand = float(params["demand"]["private_MWh_d"]) + float(params["demand"]["taxi_MWh_d"])
    pop = {int(r["taz_id"]): float(r["pop_300m_radius"] or 0) for r in rows(MINPUT / "MOS_taz_population.csv")}
    taz_raw = rows(MINPUT / "MOS_taz_node.csv")
    taz_ids = np.array([int(r["taz_id"]) for r in taz_raw], dtype=np.int32)
    tx = np.array([float(r["x"]) for r in taz_raw])
    ty = np.array([float(r["y"]) for r in taz_raw])
    weights = np.array([pop.get(int(i), 0.0) for i in taz_ids])
    weights = weights / weights.sum() if weights.sum() else np.full(len(weights), 1 / len(weights))
    demand = total_demand * weights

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
        lon, lat, key = number(r.get("lon")), number(r.get("lat")), (r.get("name") or "").strip().lower()
        if lon is not None and lat is not None and key in by_name:
            matched.append((lon, lat, by_name[key]))
    if not matched:
        raise RuntimeError("No OSM-to-capacity substation name matches; cannot enforce grid aggregation")

    km_lon = 111.32 * math.cos(math.radians(55.75))
    km_lat = 110.57
    rp = np.array([[p[0], p[1]] for p in matched])
    dg = np.sqrt(((sx[:, None] - rp[None, :, 0]) * km_lon) ** 2 +
                 ((sy[:, None] - rp[None, :, 1]) * km_lat) ** 2)
    grid_idx = dg.argmin(axis=1).astype(np.int32)
    grid_dist = dg[np.arange(len(sites)), grid_idx]
    eligible = np.array([matched[int(g)][2]["status"] != "red" and matched[int(g)][2]["allowed"] > 0
                         for g in grid_idx])

    # Remove near-duplicate candidates deterministically (prefer A tier, then UID), then apply K-nearest.
    # This is a planning-scale screen, not a claim that omitted parcels are physically equivalent.
    cells = {}
    for j in np.flatnonzero(eligible):
        key = (int(math.floor(sx[j] * km_lon / SPATIAL_THIN_KM)),
               int(math.floor(sy[j] * km_lat / SPATIAL_THIN_KM)))
        rank = (0 if sites[j]["tier"] == "A" else 1, sites[j]["uid"])
        if key not in cells or rank < cells[key][0]:
            cells[key] = (rank, int(j))
    screened = np.array(sorted(v[1] for v in cells.values()), dtype=np.int32)
    # Compute distances one TAZ at a time: select only nearest K screened sites within 3 km.
    edge_i, edge_old_j, edge_dist = [], [], []
    for i in range(len(taz_ids)):
        d = np.sqrt(((sx - tx[i]) * km_lon) ** 2 + ((sy - ty[i]) * km_lat) ** 2)
        valid = screened[d[screened] <= MAX_KM]
        if len(valid) > K_NEAR:
            valid = valid[np.argsort(d[valid], kind="stable")[:K_NEAR]]
        for j in valid:
            edge_i.append(i); edge_old_j.append(int(j)); edge_dist.append(float(d[j]))
    used_old = sorted(set(edge_old_j))
    old_to_new = {old: new for new, old in enumerate(used_old)}
    edge_j = np.array([old_to_new[j] for j in edge_old_j], dtype=np.int32)
    edge_i = np.array(edge_i, dtype=np.int32)
    edge_dist = np.array(edge_dist)
    active_sites = [sites[j] for j in used_old]
    active_grid = np.array([grid_idx[j] for j in used_old], dtype=np.int32)
    active_gdist = np.array([grid_dist[j] for j in used_old])
    return {"params": params, "total": total_demand, "taz_ids": taz_ids, "demand": demand,
            "sites": active_sites, "grid": active_grid, "grid_dist": active_gdist,
            "matched": matched, "edge_i": edge_i, "edge_j": edge_j, "edge_dist": edge_dist,
            "raw_sites": len(sites), "screened_sites": len(screened), "red_sites": int((~eligible).sum())}


def add_row(store, lower, upper, indices, values):
    store[0].append(float(lower)); store[1].append(float(upper))
    store[2].extend(int(x) for x in indices); store[3].extend(float(x) for x in values)
    store[4].append(len(store[2]))


def solve(p, mode, target=None, budget=None, served_floor=None, time_limit=120.0, mip_gap=0.001,
          warm=None):
    """Build a fresh sparse MILP. mode is 'service' or 'cost'."""
    n_i, n_j, n_e = len(p["demand"]), len(p["sites"]), len(p["edge_i"])
    x0, u0, y0, z0 = 0, n_j, 2 * n_j, 2 * n_j + n_e
    n_col = 2 * n_j + n_e + n_i
    cost = np.zeros(n_col)
    lower = np.zeros(n_col)
    upper = np.full(n_col, INF)
    upper[x0:x0+n_j] = 1.0
    upper[u0:u0+n_j] = SITE_UNIT_CAP
    upper[z0:z0+n_i] = p["demand"]
    if mode == "service":
        cost[y0:y0+n_e] = -1.0
    else:
        cost[x0:x0+n_j] = FIXED_SITE_RUB / 1e6
        cost[u0:u0+n_j] = UNIT_CAPEX_RUB / 1e6

    h = highspy.Highs()
    h.setOptionValue("output_flag", False)
    h.setOptionValue("random_seed", SEED)
    h.setOptionValue("threads", 1)
    h.setOptionValue("time_limit", float(time_limit))
    h.setOptionValue("mip_rel_gap", float(mip_gap))
    h.addCols(n_col, cost, lower, upper, 0, np.zeros(n_col, np.int32), np.array([], np.int32), np.array([], float))
    int_cols = np.arange(0, 2 * n_j, dtype=np.int32)
    h.changeColsIntegrality(len(int_cols), int_cols,
                            np.full(len(int_cols), int(highspy.HighsVarType.kInteger), dtype=np.uint8))

    rs = ([], [], [], [], [0])  # lower, upper, column index, coefficient, CSR starts
    by_i, by_j = [[] for _ in range(n_i)], [[] for _ in range(n_j)]
    for e, (i, j) in enumerate(zip(p["edge_i"], p["edge_j"])):
        by_i[int(i)].append(e); by_j[int(j)].append(e)
    # Demand conservation.
    for i in range(n_i):
        inds = [y0 + e for e in by_i[i]] + [z0 + i]
        add_row(rs, p["demand"][i], p["demand"][i], inds, [1.0] * len(inds))
    # Reach is enforced by creating variables only for <=3 km edges. The requested
    # y_ij <= d_i*x_j inequalities are implied exactly: demand conservation gives
    # y_ij<=d_i, while site capacity + u_j<=U*x_j gives y_ij=0 when x_j=0.
    # Site energy capacity and x/u linkage.
    for j in range(n_j):
        add_row(rs, -INF, 0.0, [y0 + e for e in by_j[j]] + [u0 + j],
                [1.0] * len(by_j[j]) + [-Q_UNIT])
        add_row(rs, -INF, 0.0, [u0 + j, x0 + j], [1.0, -SITE_UNIT_CAP])
        add_row(rs, -INF, 0.0, [x0 + j, u0 + j], [1.0, -1.0])
    # One shared capacity budget per matched substation (not repeated per candidate).
    grid_to_sites = defaultdict(list)
    for j, g in enumerate(p["grid"]):
        grid_to_sites[int(g)].append(j)
    for g, js in grid_to_sites.items():
        allowed = p["matched"][g][2]["allowed"] * GRID_SHARE
        add_row(rs, -INF, allowed, [u0 + j for j in js], [MVA_PER_UNIT] * len(js))
    # Epsilon constraints for secondary analyses.
    if target is not None:
        add_row(rs, float(target) * p["total"], INF, [y0 + e for e in range(n_e)], [1.0] * n_e)
    if served_floor is not None:
        add_row(rs, float(served_floor), INF, [y0 + e for e in range(n_e)], [1.0] * n_e)
    if budget is not None:
        add_row(rs, -INF, float(budget) / 1e6,
                list(range(x0, x0+n_j)) + list(range(u0, u0+n_j)),
                [FIXED_SITE_RUB / 1e6] * n_j + [UNIT_CAPEX_RUB / 1e6] * n_j)
    starts = np.asarray(rs[4][:-1], dtype=np.int32)
    h.addRows(len(rs[0]), np.asarray(rs[0]), np.asarray(rs[1]), len(rs[2]), starts,
              np.asarray(rs[2], dtype=np.int32), np.asarray(rs[3]))
    if warm is not None and len(warm) == n_col:
        h.setSolution(n_col, np.arange(n_col, dtype=np.int32), np.asarray(warm, dtype=float))
    started = time.perf_counter(); h.run(); elapsed = time.perf_counter() - started
    status = h.modelStatusToString(h.getModelStatus())
    info = h.getInfo()
    sol = np.asarray(h.getSolution().col_value)
    # A time-limited model with no incumbent returns an all-zero vector; demand equalities reject it.
    conservation_error = (abs(float(sol[z0:z0+n_i].sum() + sol[y0:y0+n_e].sum()) - p["total"])
                          if len(sol) == n_col else INF)
    feasible = (len(sol) == n_col and np.all(np.isfinite(sol)) and "Infeasible" not in status
                and conservation_error <= 1e-5)
    if not feasible:
        return {"status": status, "elapsed": elapsed, "gap": float(info.mip_gap), "feasible": False,
                "ncol": n_col, "nrow": len(rs[0]), "nnz": len(rs[2])}
    served = float(sol[y0:y0+n_e].sum())
    capex = float(FIXED_SITE_RUB * sol[x0:x0+n_j].sum() + UNIT_CAPEX_RUB * sol[u0:u0+n_j].sum())
    return {"status": status, "elapsed": elapsed, "gap": float(info.mip_gap), "bound": float(info.mip_dual_bound),
            "nodes": int(info.mip_node_count), "feasible": True, "ncol": n_col, "nrow": len(rs[0]),
            "nnz": len(rs[2]), "served": served, "service": served / p["total"], "capex": capex,
            "x": sol[x0:x0+n_j], "u": sol[u0:u0+n_j], "y": sol[y0:y0+n_e], "z": sol[z0:z0+n_i],
            "col": sol}


def greedy_warm(p, target_service=None, max_units=None):
    """Deterministic feasible capacity-aware start; MILP still supplies bounds/certificates."""
    n_i, n_j, n_e = len(p["demand"]), len(p["sites"]), len(p["edge_i"])
    residual = p["demand"].copy()
    units = np.zeros(n_j)
    alloc = np.zeros(n_e)
    by_j = [[] for _ in range(n_j)]
    grid_used = defaultdict(float)
    for e, j in enumerate(p["edge_j"]):
        by_j[int(j)].append(e)
    target = p["total"] * target_service if target_service is not None else INF
    served = 0.0
    unit_limit = max_units if max_units is not None else int(math.ceil(target / Q_UNIT)) + n_j
    for _ in range(int(unit_limit)):
        best, best_gain = -1, 0.0
        for j in range(n_j):
            g = int(p["grid"][j]); allowed = p["matched"][g][2]["allowed"] * GRID_SHARE
            if units[j] >= SITE_UNIT_CAP or grid_used[g] + MVA_PER_UNIT > allowed + 1e-9:
                continue
            gain = min(Q_UNIT, sum(residual[int(p["edge_i"][e])] for e in by_j[j]))
            if gain > best_gain + 1e-12:
                best, best_gain = j, gain
        if best < 0 or best_gain <= 1e-12 or served >= target - 1e-8:
            break
        units[best] += 1; grid_used[int(p["grid"][best])] += MVA_PER_UNIT
        left = Q_UNIT
        # Largest residual first is deterministic and avoids stranding big TAZ demands.
        for e in sorted(by_j[best], key=lambda q: (-residual[int(p["edge_i"][q])], q)):
            i = int(p["edge_i"][e]); take = min(left, residual[i])
            alloc[e] += take; residual[i] -= take; served += take; left -= take
            if left <= 1e-12:
                break
    x = (units > 0).astype(float)
    return np.concatenate([x, units, alloc, residual])


def audit_solution(p, r):
    """Independent post-solve residual checks on every constraint family."""
    if not r.get("feasible"):
        return
    n_i, n_j = len(p["demand"]), len(p["sites"])
    allocated_i = np.bincount(p["edge_i"], weights=r["y"], minlength=n_i)
    allocated_j = np.bincount(p["edge_j"], weights=r["y"], minlength=n_j)
    grid_mva = defaultdict(float)
    for j, g in enumerate(p["grid"]):
        grid_mva[int(g)] += MVA_PER_UNIT * r["u"][j]
    r["max_demand_residual"] = float(np.max(np.abs(allocated_i + r["z"] - p["demand"])))
    r["max_site_capacity_violation"] = float(max(0.0, np.max(allocated_j - Q_UNIT * r["u"])))
    r["max_grid_capacity_violation"] = float(max([0.0] + [
        used - p["matched"][g][2]["allowed"] * GRID_SHARE for g, used in grid_mva.items()]))
    r["max_integrality_residual"] = float(max(np.max(np.abs(r["x"] - np.rint(r["x"]))),
                                                   np.max(np.abs(r["u"] - np.rint(r["u"])))))
    r["max_edge_distance_km"] = float(np.max(p["edge_dist"][r["y"] > 1e-9])) if np.any(r["y"] > 1e-9) else 0.0


def record(kind, label, result, **extra):
    r = {"record_type": kind, "label": label, "solver_status": result.get("status", ""),
         "solve_seconds": round(result.get("elapsed", 0), 3), "mip_gap": result.get("gap", ""),
         "service_pct": round(100 * result.get("service", 0), 5) if result.get("feasible") else "",
         "served_MWh_d": round(result.get("served", 0), 6) if result.get("feasible") else "",
         "unserved_MWh_d": "", "capex_MRUB": round(result.get("capex", 0) / 1e6, 3) if result.get("feasible") else ""}
    r.update(extra)
    return r


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--time-limit", type=float, default=60.0, help="seconds per main MILP")
    ap.add_argument("--analysis-time-limit", type=float, default=30.0, help="seconds per comparison/frontier MILP")
    args = ap.parse_args()
    np.random.seed(SEED)
    p = load_problem()
    print(f"TAZ={len(p['demand'])}, raw candidates={p['raw_sites']}, active candidates={len(p['sites'])}, "
          f"screened={p['screened_sites']}, K={K_NEAR}, edges={len(p['edge_i'])}, matched grids={len(p['matched'])}")
    print(f"Capacity={Q_UNIT:.3f} MWh/day/unit; costs F={FIXED_SITE_RUB/1e6:.1f}, C={UNIT_CAPEX_RUB/1e6:.1f} MRUB")

    primary = solve(p, "service", time_limit=args.time_limit, mip_gap=1e-8)
    if not primary["feasible"]:
        raise RuntimeError(f"Primary maximum-service MILP failed: {primary['status']}")
    same_service = solve(p, "cost", target=GREEDY_SERVICE, time_limit=args.analysis_time_limit,
                         warm=greedy_warm(p, target_service=GREEDY_SERVICE))
    same_budget = solve(p, "service", budget=GREEDY_COST_RUB, time_limit=args.analysis_time_limit,
                        warm=greedy_warm(p, max_units=int(GREEDY_COST_RUB // UNIT_CAPEX_RUB)))
    frontier = []
    max_pct = 100 * primary["service"]
    for pct in range(50, 101, 5):
        if pct > max_pct + 1e-7:
            break
        res = solve(p, "cost", target=pct / 100.0, time_limit=args.analysis_time_limit,
                    warm=greedy_warm(p, target_service=pct / 100.0))
        frontier.append((pct, res))
    # A 99% bridge supplies a much better MIP start for the near-maximum epsilon pass.
    bridge = solve(p, "cost", target=min(0.99, primary["service"] - 2e-4),
                   time_limit=args.analysis_time_limit,
                   warm=greedy_warm(p, target_service=min(0.99, primary["service"] - 2e-4)))
    # Epsilon-constraint lexicography: at most 0.01 percentage point below stage-1 maximum.
    service_floor = max(0.0, primary["served"] - p["total"] * 1e-4)
    lex = solve(p, "cost", served_floor=service_floor, time_limit=args.time_limit,
                warm=greedy_warm(p, target_service=service_floor / p["total"]))
    if not lex["feasible"]:
        raise RuntimeError(f"Secondary minimum-cost MILP failed: {lex['status']}")
    for result in [primary, same_service, same_budget, lex] + [r for _, r in frontier]:
        audit_solution(p, result)

    output = []
    output.append(record("summary", "epsilon_lexicographic_incumbent", lex,
                         unserved_MWh_d=round(p["total"] - lex["served"], 6),
                         stations=int(np.sum(lex["x"] > 0.5)), units=int(round(lex["u"].sum())),
                         primary_status=primary["status"], primary_gap=primary["gap"],
                         primary_service_pct=round(100 * primary["service"], 5),
                         primary_served_MWh_d=round(primary["served"], 6),
                         variables=lex["ncol"], constraints=lex["nrow"], nonzeros=lex["nnz"],
                         K_near=K_NEAR, max_km=MAX_KM, q_unit_MWh_d=Q_UNIT,
                         spatial_thin_km=SPATIAL_THIN_KM,
                         fixed_site_MRUB=FIXED_SITE_RUB/1e6, unit_capex_MRUB=UNIT_CAPEX_RUB/1e6,
                         seed=SEED, grid_share=GRID_SHARE,
                         max_demand_residual=lex["max_demand_residual"],
                         max_site_capacity_violation=lex["max_site_capacity_violation"],
                         max_grid_capacity_violation=lex["max_grid_capacity_violation"],
                         max_integrality_residual=lex["max_integrality_residual"],
                         max_used_edge_distance_km=lex["max_edge_distance_km"]))
    output.append(record("comparison", "min_cost_at_greedy_51.70pct", same_service,
                         stations=int(np.sum(same_service["x"] > 0.5)) if same_service.get("feasible") else "",
                         units=int(round(same_service["u"].sum())) if same_service.get("feasible") else "",
                         cost_saving_vs_greedy_MRUB=(round((GREEDY_COST_RUB - same_service["capex"])/1e6, 3)
                                                    if same_service.get("feasible") else "")))
    output.append(record("comparison", "max_service_at_greedy_1188MRUB", same_budget,
                         stations=int(np.sum(same_budget["x"] > 0.5)) if same_budget.get("feasible") else "",
                         units=int(round(same_budget["u"].sum())) if same_budget.get("feasible") else "",
                         service_gain_vs_greedy_pp=(round(100*(same_budget["service"]-GREEDY_SERVICE), 5)
                                                    if same_budget.get("feasible") else "")))
    previous = None
    for pct, res in frontier:
        marginal = "" if previous is None or not res["feasible"] else round((res["capex"] - previous) / 1e6, 3)
        output.append(record("frontier", f"target_{pct}pct", res, target_service_pct=pct,
                             marginal_5pp_MRUB=marginal))
        if res["feasible"]:
            previous = res["capex"]

    by_site_edges = defaultdict(list)
    for e, j in enumerate(p["edge_j"]):
        by_site_edges[int(j)].append(e)
    for j in np.flatnonzero(lex["x"] > 0.5):
        g = int(p["grid"][j]); gd = p["matched"][g][2]
        allocated = float(sum(lex["y"][e] for e in by_site_edges[int(j)]))
        output.append(record("station", p["sites"][j]["uid"], lex,
                             site_uid=p["sites"][j]["uid"], lon=p["sites"][j]["lon"], lat=p["sites"][j]["lat"],
                             tier=p["sites"][j]["tier"], source_type=p["sites"][j]["type"],
                             units=int(round(lex["u"][j])), ports=2*int(round(lex["u"][j])),
                             allocated_MWh_d=round(allocated, 6), capacity_MWh_d=round(Q_UNIT*lex["u"][j], 6),
                             grid_name=gd["name"], grid_status=gd["status"], grid_allowed_MVA=gd["allowed"],
                             grid_distance_km=round(float(p["grid_dist"][j]), 4)))
    fields = []
    for r in output:
        for key in r:
            if key not in fields:
                fields.append(key)
    RESULT.parent.mkdir(parents=True, exist_ok=True)
    with RESULT.open("w", encoding="utf-8-sig", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fields, extrasaction="ignore")
        w.writeheader(); w.writerows(output)
    print(f"Primary: {primary['status']}, service={100*primary['service']:.5f}%, gap={primary['gap']:.6g}, {primary['elapsed']:.2f}s")
    print(f"Lexicographic: {lex['status']}, stations={int(np.sum(lex['x']>.5))}, units={int(round(lex['u'].sum()))}, "
          f"cost={lex['capex']/1e6:.1f} MRUB, gap={lex['gap']:.6g}, {lex['elapsed']:.2f}s")
    print(f"Output: {RESULT}")


if __name__ == "__main__":
    main()
