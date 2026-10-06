"""Reload published vectors and independently recompute physical accounting."""
import argparse
import hashlib
import json
from pathlib import Path
import unittest
import numpy as np
from recalc_solve import BASE, Model, audit, cases, precheck, read, sha, write
from test_recalc import CapacityTests, RoutingTests


def verify(input_path, results):
    data = read(input_path)
    summary = json.loads((results/"summary.json").read_text(encoding="utf-8"))
    failures = []
    checks = {}
    if summary["input_sha256"] != sha(input_path):
        failures.append("input_hash_changed")
    # Git may check out the same text as LF or CRLF; allow only that conversion.
    source=Path(__file__).with_name("recalc_solve.py").read_bytes()
    normalized=source.replace(b"\r\n",b"\n")
    source_hashes={hashlib.sha256(b).hexdigest() for b in
                   (source,normalized,normalized.replace(b"\n",b"\r\n"))}
    if summary["solver_source_sha256"] not in source_hashes:
        failures.append("solver_source_hash_changed")
    totals = {g: sum(z["daily_requests"][g] for z in data["zones"]) for g in data["groups"]}
    for g, n in totals.items():
        if not np.isclose(n, data["groups"][g]["daily_requests"], rtol=1e-10):
            failures.append("full_city_demand_total:"+g)
    if len({z["id"] for z in data["zones"]}) != len(data["zones"]):
        failures.append("duplicate_zone_id")
    for name, run in summary["runs"].items():
        pool = "parking" if name.startswith("parking") else "expanded"
        mode = "required" if name.endswith("required") else "diagnostic"
        batches = cases(data,pool,summary["nearest_candidate_limit"])
        if not np.isclose(sum(b["D"] for b in batches),sum(totals.values()),rtol=1e-10):
            failures.append("denominator_changed:"+name)
        if not run["solve"]["has_incumbent"]:
            cert = precheck(data,batches)
            certified = run["solve"]["status"] == 2 and bool(cert["infeasibility_certificates"])
            checks[name] = {"returned_solution": False, "infeasible_certificate": certified,
                            "certificates": cert["infeasibility_certificates"] if certified else [],
                            "retained": run.get("retained")}
            if mode=="required" and not certified:
                failures.append("required_no_independent_certificate:"+name)
            continue
        model = Model(data,batches,mode)
        if "service_floor_from_incumbent" in run:
            model.row({u:1 for u in model.u.values()},
                      ub=sum(totals.values())-run["service_floor_from_incumbent"])
            model.A = model.matrix()
        with np.load(results/name/"solution.npz", allow_pickle=False) as saved:
            x = saved["x"]
        check,plan,allocations = audit(model,x)
        checks[name] = check
        if not check["passed"]:
            failures.append("physical_audit:"+name)
        published = json.loads((results/name/"plan.json").read_text(encoding="utf-8"))
        for field in ("capex_CNY","served_requests_per_day","delivered_kwh_per_day",
                      "request_service_rate","energy_service_rate"):
            if not np.isclose(plan[field],published[field],rtol=1e-9,atol=1e-6):
                failures.append("published_value:"+name+":"+field)
        if abs(sum(plan["cross_region_requests_per_day"].values())-plan["served_requests_per_day"])>1e-6:
            failures.append("cross_region_sum:"+name)
        if run["solve"]["objective_name"]=="unserved_requests_per_day":
            measured=plan["requests_per_day"]-plan["served_requests_per_day"]
        else:
            measured=plan["capex_CNY"]
        if not np.isclose(measured,run["solve"]["fun"],rtol=1e-9,atol=1e-5):
            failures.append("objective_accounting:"+name)
        published_allocation=read(results/name/"allocation.json.gz")
        if published_allocation["batches"] != batches or published_allocation["allocations"] != allocations:
            failures.append("allocation_changed:"+name)
    suite=unittest.TestSuite()
    for cls in (CapacityTests,RoutingTests):
        suite.addTests(unittest.defaultTestLoader.loadTestsFromTestCase(cls))
    result=unittest.TextTestRunner(verbosity=1).run(suite)
    if not result.wasSuccessful():
        failures.append("regression_tests")
    report={"passed":not failures,"failures":failures,"checks":checks,
            "regression_tests_run":result.testsRun,"regression_failures":len(result.failures),
            "regression_errors":len(result.errors),"input_sha256":sha(input_path),
            "validator_sha256":sha(Path(__file__)),
            "solver_source_hash_policy":"byte hash; allow equivalent LF/CRLF checkout",
            "scope":"single_year_fluid_capacity; not a queue, bus, storage or real-city validation"}
    write(results/"verification.json",report)
    print(json.dumps(report,ensure_ascii=False,indent=2))
    if failures:
        raise SystemExit(1)


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--input",type=Path,default=BASE/"07_数据/recalc_20261006.json.gz")
    parser.add_argument("--results",type=Path,default=BASE/"04_计算结果/recalc_20261006")
    args=parser.parse_args()
    verify(args.input,args.results)
