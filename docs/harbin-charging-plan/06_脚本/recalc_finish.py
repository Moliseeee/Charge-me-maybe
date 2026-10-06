"""Remove cost-free empty opening flags from the service-only diagnostic.

This is a feasible-solution cleanup, NOT an investment optimization. Keep the
original solver vector untouched and retain its valid service objective bound.
"""
import argparse
import json
from pathlib import Path
import numpy as np
from scipy.optimize import OptimizeResult
from recalc_solve import BASE, Model, cases, read, save_solution, write


def finish(input_path, results):
    data=read(input_path)
    summary=json.loads((results/"summary.json").read_text(encoding="utf-8"))
    name="expanded_diagnostic"
    entry=summary["runs"][name]
    if not entry["solve"]["has_incumbent"]:
        print("No service-diagnostic incumbent; nothing to clean.")
        return
    model=Model(data,cases(data,"expanded",summary["nearest_candidate_limit"]),"diagnostic")
    with np.load(results/name/"solution.npz",allow_pickle=False) as saved:
        vector=saved["x"].copy()
    removed=[]
    for j in model.sites:
        if sum(abs(vector[model.keys["n",j,k]]) for k in ("fast","slow")) <= 1e-8:
            if vector[model.keys["y",j]]>0.5:
                removed.append(j)
            vector[model.keys["y",j]]=0
            vector[model.keys["z",j]]=0
    # Flow, guns, physical loads and the primary objective are unchanged.
    log={**entry["solve"],"postprocessing":"remove_empty_site_open_flags_no_new_solve",
         "removed_empty_site_count":len(removed),"source_run":name,
         "cost_optimality":"NOT_established; service-objective bound only"}
    cleaned="expanded_diagnostic_clean"
    check,plan=save_solution(results/cleaned,model,OptimizeResult(x=vector,status=entry["solve"]["status"]),log)
    summary["runs"][cleaned]={"solve":log,"check":check,
        "plan_summary":{k:v for k,v in plan.items() if k!="sites"}}
    write(results/"summary.json",summary)
    print(json.dumps({"removed_empty_sites":len(removed),"remaining_sites":plan["opened_sites"],
        "capex_CNY":plan["capex_CNY"],"passed":check["passed"]},ensure_ascii=False))


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--input",type=Path,default=BASE/"07_数据/recalc_20261006.json.gz")
    parser.add_argument("--results",type=Path,default=BASE/"04_计算结果/recalc_20261006")
    args=parser.parse_args()
    finish(args.input,args.results)
