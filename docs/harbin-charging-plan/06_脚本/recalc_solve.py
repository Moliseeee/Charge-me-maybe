"""Portable single-year fluid-capacity rerun, not the full multi-year model.

Default: required-service tests for parking / expanded pools, then an explicitly
labelled maximum-service diagnostic for the expanded pool. No demand is dropped.
The 4-hour workload approximation does NOT certify within-bin queues/dwell times.
"""
from __future__ import annotations
import argparse
from collections import defaultdict
import gzip
import hashlib
import json
import math
import multiprocessing as mp
from pathlib import Path
import time
import numpy as np
import scipy
from scipy.optimize import Bounds, LinearConstraint, OptimizeResult, milp
from scipy.sparse import coo_matrix

BASE = Path(__file__).resolve().parents[1]
KINDS = ("fast", "slow")
POWER = {"fast": 60., "slow": 7.}
ETA = {"fast": .95, "slow": .9}
COST = {"fast": 45000., "slow": 6000.}
SITE_COST, GRID_PER_KW = 300000., 400.


def _milp_worker(connection, kwargs):
    """A process boundary enforces wall time even if native presolve overruns."""
    try:
        connection.send(milp(**kwargs))
    except Exception as exc:
        connection.send(OptimizeResult(status=4, message=repr(exc), x=None))
    finally:
        connection.close()


def bounded_milp(kwargs, wall_seconds):
    receive, send = mp.get_context("spawn").Pipe(duplex=False)
    process = mp.get_context("spawn").Process(target=_milp_worker, args=(send, kwargs))
    process.start()
    send.close()
    try:
        if receive.poll(wall_seconds):
            try:
                return receive.recv()
            except EOFError:
                return OptimizeResult(status=4, message="Solver worker exited without a result", x=None)
        return OptimizeResult(status=1, x=None,
            message=f"Wall-clock watchdog expired after {wall_seconds:g}s; no incumbent returned by worker")
    finally:
        receive.close()
        process.join(timeout=1)
        if process.is_alive():
            process.terminate()
            process.join(timeout=5)


def read(path):
    with gzip.open(path, "rt", encoding="utf-8") as stream:
        return json.load(stream)


def write(path, obj):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(obj, ensure_ascii=False, indent=2, allow_nan=False), encoding="utf-8")


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def thresholds(data):
    th = data["params"]["service_thresholds"]
    return {g: th[{"taxi": "theta_taxi", "municipal": "theta_municipal",
                  "corporate": "theta_corporate"}.get(g, "theta_N")]
            for g in data["groups"]}


def cases(data, pool, nearest=5):
    """Exact aggregation for this workload model: same region and candidate set.

    Members retain their original demand and are never removed when arcs=[];
    there are no per-origin travel costs or within-bin deadlines in this model.
    """
    buckets = {}
    for zi, zone in enumerate(data["zones"]):
        arcs = [j for j, mins in data["reach_all"][zi]
                if mins <= data["metadata"]["max_minutes"] and
                (pool == "expanded" or data["sites"][j]["base_parking"])]
        if nearest:
            arcs = arcs[:nearest]
        key = (zone["region"], tuple(sorted(arcs)))
        if key not in buckets:
            buckets[key] = {"region": zone["region"], "sites": list(key[1]),
                            "zone_ids": [], "daily": defaultdict(float)}
        b = buckets[key]
        b["zone_ids"].append(zone["id"])
        for g, count in zone["daily_requests"].items():
            b["daily"][g] += count
    batches = []
    for b in buckets.values():
        for g, daily in b["daily"].items():
            for h, weight in enumerate(data["groups"][g]["profile"]):
                if daily * weight <= 0:
                    continue
                batches.append({"region": b["region"], "sites": b["sites"],
                    "zone_ids": b["zone_ids"], "g": g, "h": h,
                    "D": daily * weight, "e": data["groups"][g]["kwh_per_request"]})
    return batches


class Model:
    def __init__(self, data, batches, mode):
        self.data, self.batches, self.mode = data, batches, mode
        self.keys, self.lo, self.up, self.integrality, self.cost, self.objective = {}, [], [], [], [], []
        self.rows, self.rlo, self.rup, self.names = [], [], [], []
        self.x, self.u = {}, {}
        self.sites = sorted({j for b in batches for j in b["sites"]})
        self.hours = data["metadata"]["bin_hours"]
        for j in self.sites:
            y = self.var(("y", j), 1, True, SITE_COST)
            z = self.var(("z", j), 1, True)
            self.row({y: 1, z: -1}, 0, 0, "site_connection_link")
            n = [self.var(("n", j, k), 20, True, COST[k] + GRID_PER_KW*POWER[k]/ETA[k]) for k in KINDS]
            self.row({n[0]: 1, n[1]: 1, y: -20}, ub=0, name="space_and_opening")
            self.row({n[0]: POWER['fast']/ETA['fast'], n[1]: POWER['slow']/ETA['slow'], z: -400},
                     ub=0, name="site_input_kw")
        workload, by_group, by_group_energy = defaultdict(dict), defaultdict(dict), defaultdict(dict)
        for r, b in enumerate(batches):
            terms = {}
            for j in b["sites"]:
                for k in KINDS:
                    if b["g"] in ("taxi", "corporate") and POWER[k] < data["params"]["p_min_taxi"]:
                        continue
                    v = self.var(("x", r, j, k), b["D"])
                    self.x[(r, j, k)] = v
                    terms[v] = 1
                    workload[(j, k, b["h"])][v] = b["e"] / POWER[k]
            u = self.var(("u", r), b["D"])
            self.u[r] = u
            terms[u] = 1
            self.row(terms, b["D"], b["D"], "demand_conservation")
            by_group[b["g"]][u] = 1
            by_group_energy[b["g"]][u] = b["e"]
            if mode == "diagnostic":
                self.objective[u] = 1.
        if mode == "required":
            for g, target in thresholds(data).items():
                total = sum(b["D"] for b in batches if b["g"] == g)
                energy = sum(b["D"]*b["e"] for b in batches if b["g"] == g)
                self.row(by_group[g], ub=(1-target)*total, name="class_request_target")
                self.row(by_group_energy[g], ub=(1-data["params"]["service_thresholds"]["theta_E"])*energy,
                         name="class_energy_target")
        for (j, k, h), terms in workload.items():
            terms[self.keys[("n", j, k)]] = -self.hours
            self.row(terms, ub=0, name="typed_gun_hours")
        for f in range(4):
            self.row({self.keys[("n", j, k)]: POWER[k]/ETA[k]
                      for j in self.sites if data["sites"][j]["feeder"] == f for k in KINDS},
                     ub=6000, name="synthetic_feeder_input_kw")
        share = data["params"]["high_power_share_min"]
        self.row({self.keys[("n", j, k)]: POWER[k]*((1-share) if k == "fast" else -share)
                  for j in self.sites for k in KINDS}, lb=0, name="declared_fast_power_share")
        if mode == "required":
            self.objective = list(self.cost)
        self.A = self.matrix()

    def var(self, key, ub=math.inf, integer=False, cost=0):
        i = len(self.lo)
        self.keys[key] = i
        self.lo.append(0.); self.up.append(ub); self.integrality.append(int(integer))
        self.cost.append(cost); self.objective.append(0.)
        return i

    def row(self, terms, lb=-math.inf, ub=math.inf, name=""):
        self.rows.append(terms); self.rlo.append(lb); self.rup.append(ub); self.names.append(name)

    def matrix(self):
        rr, cc, vv = [], [], []
        for i, row in enumerate(self.rows):
            for j, v in row.items():
                rr.append(i); cc.append(j); vv.append(v)
        return coo_matrix((vv, (rr, cc)), shape=(len(self.rows), len(self.lo))).tocsc()

    def solve(self, seconds=120, min_cost=False, service_floor=None):
        if service_floor is not None:
            total = sum(b["D"] for b in self.batches)
            self.row({u: 1 for u in self.u.values()}, ub=total-service_floor, name="diagnostic_incumbent_service_floor")
            self.A = self.matrix()
        objective = self.cost if min_cost else self.objective
        started = time.perf_counter()
        kwargs = dict(c=np.array(objective), integrality=np.array(self.integrality),
            bounds=Bounds(self.lo, self.up), constraints=LinearConstraint(self.A, self.rlo, self.rup),
            options={"time_limit": seconds, "mip_rel_gap": 0.01, "presolve": True})
        result = bounded_milp(kwargs, seconds+20) if len(self.lo)>1000 else milp(**kwargs)
        log = {"status": int(result.status), "message": result.message,
               "seconds": time.perf_counter()-started, "n_var": len(self.lo), "n_row": len(self.rows),
               "objective_name": "investment_CNY" if min_cost or self.mode == "required" else "unserved_requests_per_day",
               "has_incumbent": result.x is not None, "solver_time_limit_s": seconds,
               "wall_watchdog_s": seconds+20 if len(self.lo)>1000 else None}
        for k in ("fun", "mip_gap", "mip_dual_bound", "mip_node_count"):
            v = getattr(result, k, None)
            log[k] = float(v) if v is not None and np.isfinite(v) else None
        return result, log


def precheck(data, batches):
    missing = defaultdict(float)
    totals = defaultdict(float)
    for b in batches:
        totals[b["g"]] += b["D"]
        if not b["sites"]:
            missing[b["g"]] += b["D"]
    certificate = []
    for g, target in thresholds(data).items():
        permitted = (1-target)*totals[g]
        if missing[g] > permitted+1e-7:
            certificate.append({"constraint": "unreachable_demand_exceeds_allowed_unserved",
                "group": g, "demand": totals[g], "unreachable": missing[g],
                "allowed_unserved": permitted, "shortfall_requests": missing[g]-permitted})
    hourly = defaultdict(float)
    # Required lower bound over the day (not sufficient for feasibility).
    min_kwh = sum(b["D"] * b["e"] * max(thresholds(data)[b["g"]],
                  data["params"]["service_thresholds"]["theta_E"]) for b in batches)
    max_kwh = 4*6000*24*max(ETA.values())
    if min_kwh > max_kwh+1e-7:
        certificate.append({"constraint": "daily_energy_exceeds_optimistic_feeder_output",
                            "required_kwh": min_kwh, "upper_bound_kwh": max_kwh})
    return {"requests_by_class": dict(totals), "unreachable_requests_by_class": dict(missing),
            "infeasibility_certificates": certificate,
            "reachable_request_fraction": 1-sum(missing.values())/sum(totals.values())}


def audit(model, vector):
    """Physical accounting from actions; does not use the matrix to derive it."""
    if vector is None or not np.isfinite(vector).all():
        return {"passed": False, "reason": "missing_or_nonfinite_solution"}, {}, []
    tol = 1e-6
    data, batches = model.data, model.batches
    served_r = np.zeros(len(batches))
    occupancy, energy_at_site, delivered, group_served = defaultdict(float), defaultdict(float), defaultdict(float), defaultdict(float)
    cross, allocations = defaultdict(float), []
    errors = []
    max_residual = 0.
    for (r, j, k), idx in model.x.items():
        count = float(vector[idx]); b = batches[r]
        if count < -tol:
            errors.append("negative_flow")
        served_r[r] += count
        occupancy[(j,k,b["h"])] += count*b["e"]/POWER[k]
        energy_at_site[(j,b["h"])] += count*b["e"]/ETA[k]
        delivered[j] += count*b["e"]
        group_served[b["g"]] += count
        cross[(b["region"], data["sites"][j]["region"])] += count
        if count > tol:
            if j not in b["sites"] or (b["g"] in ("taxi", "corporate") and k != "fast"):
                errors.append("invalid_assignment")
            allocations.append([r, j, k, count])
    for r, b in enumerate(batches):
        unserved = float(vector[model.u[r]])
        res = abs(served_r[r] + unserved - b["D"])
        max_residual = max(max_residual, res)
        if res > 1e-6 * max(1,b["D"]) or unserved < -tol:
            errors.append("demand_conservation")
    feeder_kw, gun_counts, site_plan = defaultdict(float), defaultdict(float), []
    capex = 0.
    for j in model.sites:
        y, z = float(vector[model.keys[("y",j)]]), float(vector[model.keys[("z",j)]])
        ns = {k: float(vector[model.keys[("n",j,k)]]) for k in KINDS}
        if any(abs(v-round(v)) > tol for v in [y,z,*ns.values()]):
            errors.append("noninteger_construction")
        if sum(ns.values()) > 20*y+tol or abs(y-z)>tol:
            errors.append("space_open_connection")
        kw = sum(ns[k]*POWER[k]/ETA[k] for k in KINDS)
        if kw > 400*z+tol:
            errors.append("site_kw")
        feeder_kw[data["sites"][j]["feeder"]] += kw
        for k in KINDS:
            gun_counts[k] += ns[k]
            for h in range(6):
                if occupancy[j,k,h] > model.hours*ns[k]+tol:
                    errors.append("typed_capacity")
        for h in range(6):
            if energy_at_site[j,h] > kw*model.hours+tol:
                errors.append("physical_input_energy")
        site_cost = SITE_COST*y + sum(COST[k]*ns[k] for k in KINDS) + GRID_PER_KW*kw
        capex += site_cost
        if sum(ns.values()) > tol:
            site_plan.append({**data["sites"][j], "site_index": j,
                "fast": round(ns["fast"]), "slow": round(ns["slow"]), "input_kw": kw,
                "delivered_kwh_per_day": delivered[j], "capex_CNY": site_cost})
    if any(v > 6000+tol for v in feeder_kw.values()):
        errors.append("feeder_kw")
    ratio = gun_counts["fast"]*60 / max(gun_counts["fast"]*60+gun_counts["slow"]*7,1e-12)
    if ratio + tol < data["params"]["high_power_share_min"] and sum(gun_counts.values()) > tol:
        errors.append("fast_share")
    demand = defaultdict(float)
    group_energy = defaultdict(float)
    served_energy = defaultdict(float)
    for r,b in enumerate(batches):
        demand[b["g"]] += b["D"]
        group_energy[b["g"]] += b["D"]*b["e"]
        served_energy[b["g"]] += served_r[r]*b["e"]
    rates = {g: group_served[g]/demand[g] for g in demand}
    energy_rates = {g: served_energy[g]/group_energy[g] for g in group_energy}
    meets_original = (all(rates[g]+tol >= thresholds(data)[g] for g in rates)
        and all(v+tol >= data["params"]["service_thresholds"]["theta_E"] for v in energy_rates.values()))
    if model.mode == "required" and not meets_original:
        errors.append("service_target")
    # Algebraic check is supplementary, not the physical check above.
    ax = model.A @ vector
    matrix_violation = float(max(np.max(np.maximum(np.array(model.rlo)-ax,0)),
                                 np.max(np.maximum(ax-np.array(model.rup),0))))
    bound_error = float(max(np.max(np.maximum(np.array(model.lo)-vector,0)),
                            np.max(np.maximum(vector-np.array(model.up),0))))
    if matrix_violation > tol or bound_error > tol:
        errors.append("matrix_or_bound_residual")
    plan = {"sites": site_plan, "guns": dict(gun_counts), "capex_CNY": capex,
        "served_requests_per_day": float(served_r.sum()), "requests_per_day": sum(demand.values()),
        "request_service_rate": float(served_r.sum())/sum(demand.values()),
        "delivered_kwh_per_day": sum(served_energy.values()), "requested_kwh_per_day": sum(group_energy.values()),
        "energy_service_rate": sum(served_energy.values())/sum(group_energy.values()),
        "class_request_service_rates": rates, "class_energy_service_rates": energy_rates,
        "meets_original_service_targets": meets_original,
        "opened_sites": sum(round(vector[model.keys["y",j]]) for j in model.sites),
        "sites_with_guns": len(site_plan),
        "installed_feeder_input_kw": dict(feeder_kw),
        "cross_region_requests_per_day": {f"{a}->{b}": v for (a,b),v in cross.items()},
        "fast_output_power_share": ratio}
    return {"passed": not errors, "errors": sorted(set(errors)), "max_demand_residual": max_residual,
        "max_matrix_violation": matrix_violation, "max_bound_error": bound_error,
        "tolerance": tol, "scope": "fluid_workload_capacity_only_not_queue_validation"}, plan, allocations


def save_solution(folder, model, result, run_log):
    check, plan, allocation = audit(model, result.x)
    if result.x is None:
        check = {"passed": None, "status": "not_applicable_no_incumbent",
                 "reason": "infeasible" if result.status == 2 else "no_returned_solution"}
    write(folder / "independent_check.json", check)
    write(folder / "plan.json", {"purpose": model.mode, **plan})
    write(folder / "solve.json", run_log)
    if result.x is not None:
        np.savez_compressed(folder / "solution.npz", x=result.x)
        bundle = {"batches": model.batches, "allocations": allocation,
                  "unserved": [float(result.x[model.u[r]]) for r in range(len(model.batches))]}
        from recalc_prepare import save_gzip
        save_gzip(folder / "allocation.json.gz", bundle)
    if result.x is not None and not check["passed"]:
        raise RuntimeError(f"Independent check failed: {check}")
    return check, plan


def run(input_path, outdir, seconds, nearest):
    data = read(input_path)
    outdir.mkdir(parents=True, exist_ok=True)
    summary = {"input_sha256": sha(input_path), "solver_source_sha256": sha(Path(__file__)),
        "scipy_version": scipy.__version__, "numpy_version": np.__version__,
        "nearest_candidate_limit": nearest,
        "parameters": {"powers_output_kw": POWER, "efficiency": ETA, "equipment_CNY": COST,
                       "site_CNY": SITE_COST, "connection_CNY_per_input_kw": GRID_PER_KW,
                       "max_site_input_kw": 400, "synthetic_feeder_kw": [6000]*4},
        "scope": data["metadata"], "runs": {}}
    for pool in ("parking", "expanded"):
        batches = cases(data, pool, nearest)
        pre = precheck(data, batches)
        folder = outdir / (pool + "_required")
        write(folder / "precheck.json", pre)
        model = Model(data, batches, "required")
        print(f"{pool}: {len(model.lo)} vars / {len(model.rows)} rows; certificates={len(pre['infeasibility_certificates'])}", flush=True)
        result, log = model.solve(seconds)
        check, plan = save_solution(folder, model, result, log)
        summary["runs"][pool + "_required"] = {"solve": log, "precheck": pre, "check": check,
                                                 "plan_summary": {k:v for k,v in plan.items() if k != "sites"}}
        print(json.dumps(log, ensure_ascii=False), flush=True)
        write(outdir / "summary.json", summary)
    # Separate diagnostic: do NOT describe this relaxation as a compliant plan.
    model = Model(data, cases(data, "expanded", nearest), "diagnostic")
    result, log = model.solve(seconds)
    check, plan = save_solution(outdir / "expanded_diagnostic", model, result, log)
    summary["runs"]["expanded_diagnostic"] = {"solve": log, "check": check,
        "plan_summary": {k:v for k,v in plan.items() if k != "sites"}}
    print(json.dumps({"diagnostic": log, "service": plan.get("request_service_rate")}, ensure_ascii=False), flush=True)
    write(outdir / "summary.json", summary)
    if check["passed"]:
        # Keep the attained maximum-service incumbent (not an unproven optimum),
        # then reduce its capex. If the secondary solve fails, retain the prior.
        floor = plan["served_requests_per_day"]-1e-6
        second, second_log = model.solve(seconds, min_cost=True, service_floor=floor)
        if second.x is not None:
            check2, plan2 = save_solution(outdir / "expanded_diagnostic_lowcost", model, second, second_log)
            summary["runs"]["expanded_diagnostic_lowcost"] = {"solve": second_log, "check": check2,
                "service_floor_from_incumbent": floor, "plan_summary": {k:v for k,v in plan2.items() if k != "sites"}}
        else:
            write(outdir / "expanded_diagnostic_lowcost/solve.json", second_log)
            summary["runs"]["expanded_diagnostic_lowcost"] = {"solve": second_log, "retained": "expanded_diagnostic"}
        print(json.dumps(second_log, ensure_ascii=False), flush=True)
    write(outdir / "summary.json", summary)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--input", type=Path, default=BASE / "07_数据/recalc_20261006.json.gz")
    parser.add_argument("--output", type=Path, default=BASE / "04_计算结果/recalc_20261006")
    parser.add_argument("--seconds", type=float, default=120)
    parser.add_argument("--nearest", type=int, default=5, help="0 retains every reachable candidate")
    args = parser.parse_args()
    run(args.input, args.output, args.seconds, args.nearest)
