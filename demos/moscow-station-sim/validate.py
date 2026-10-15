"""Independent replay checks and paired repeated runs; save small reproducible evidence."""
import argparse
from collections import defaultdict
from concurrent.futures import ProcessPoolExecutor, as_completed
import hashlib
import json
from pathlib import Path
import time
from run import export,save_json
from simulation import SCENARIOS,simulate

HERE=Path(__file__).resolve().parent


def check_replay(case,result):
    """Reconstruct energy and simultaneous cabinet powers from exported segments."""
    events=defaultdict(lambda:defaultdict(float));ports=defaultdict(list)
    energy=0.;max_vehicle_error=0.;max_soc_error=0.
    for car in result['vehicles']:
        delivered=0.
        for a,b,p,soc0,soc1 in car['segments']:
            if b<a or p<0:raise AssertionError('Invalid segment')
            e=(b-a)/60*p;delivered+=e
            max_soc_error=max(max_soc_error,abs((soc1-soc0)*car['capacity_kwh']-e*.95))
            unit=car['port'].rsplit(':P',1)[0]
            events[unit][a]+=p;events[unit][b]-=p
        energy+=delivered;max_vehicle_error=max(max_vehicle_error,abs(delivered-car['delivered_kwh']))
        intervals=[s for s in car['timeline'] if s[1]=='connecting']
        if intervals:ports[car['port']].append((intervals[0][0],car['release']))
    max_power=0.;overlap=0.
    for series in events.values():
        power=0.
        for t,delta in sorted(series.items()):power+=delta;max_power=max(max_power,power)
    for values in ports.values():
        ordered=sorted(values)
        for a,b in zip(ordered,ordered[1:]):overlap=max(overlap,a[1]-b[0])
    conservation=abs(result['summary']['route_adjusted_demand_kwh']-sum(c['delivered_kwh']+max(0,c['requested_kwh']-c['delivered_kwh']) for c in result['vehicles']))
    test={'segment_energy_error_kwh':abs(energy-result['summary']['delivered_dc_kwh']),
        'max_vehicle_segment_error_kwh':max_vehicle_error,'max_battery_segment_error_kwh':max_soc_error,
        'max_exported_cabinet_kw':max_power,'port_overlap_min':overlap,'request_energy_residual_kwh':conservation}
    test['passed']=(test['segment_energy_error_kwh']<.05 and max_vehicle_error<.001 and max_soc_error<.001
                    and max_power<=150.001 and overlap<1e-5 and conservation<1e-5 and result['checks']['passed'])
    if not test['passed']:raise AssertionError(test)
    return test


def worker(task):
    rep,ident,seed=task
    case=json.loads((HERE/'data/case.json').read_text(encoding='utf-8'))
    scenario=next(s for s in SCENARIOS if s.id==ident)
    started=time.perf_counter();result=simulate(case,scenario,seed)
    result['runtime_seconds']=round(time.perf_counter()-started,4)
    result['source_commit']=case['source_commit']
    result['case_sha256']=hashlib.sha256((HERE/'data/case.json').read_bytes()).hexdigest()
    result['engine_sha256']=hashlib.sha256((HERE/'simulation.py').read_bytes()).hexdigest()
    checks=check_replay(case,result)
    record=export(case,result,HERE/'results') if rep==0 else None
    return {'rep':rep,'seed':seed,'scenario':ident,'summary':result['summary'],
            'independent_checks':checks,'record':record,'runtime_seconds':result['runtime_seconds']}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--repetitions',type=int,default=5)
    p.add_argument('--workers',type=int,default=2)
    args=p.parse_args()
    if not 1<=args.repetitions<=100 or not 1<=args.workers<=4:raise ValueError('Invalid repetitions/workers')
    tasks=[(r,s.id,20261015+r) for r in range(args.repetitions) for s in SCENARIOS]
    records=[]
    with ProcessPoolExecutor(max_workers=args.workers) as pool:
        jobs={pool.submit(worker,t):t for t in tasks}
        for job in as_completed(jobs):
            r=job.result();records.append(r)
            print(f'{len(records)}/{len(tasks)} {r["scenario"]} seed={r["seed"]} checks passed',flush=True)
    records.sort(key=lambda r:(r['rep'],r['scenario']))
    paired=[]
    for rep in range(args.repetitions):
        group={r['scenario']:r for r in records if r['rep']==rep}
        a,b=group['peak_fixed']['summary'],group['peak_balanced']['summary']
        if abs(a['base_demand_kwh']-b['base_demand_kwh'])>1e-5:raise AssertionError('Paired demand differs')
        paired.append({'seed':20261015+rep,'completed_gain':b['completed']-a['completed'],
            'wait_p95_change_min':b['wait_p95_min']-a['wait_p95_min'],
            'dc_delivery_gain_kwh':b['delivered_dc_kwh']-a['delivered_dc_kwh']})
    case=json.loads((HERE/'data/case.json').read_text(encoding='utf-8'))
    save_json(HERE/'results/index.json',{'source_commit':case['source_commit'],
        'case_sha256':hashlib.sha256((HERE/'data/case.json').read_bytes()).hexdigest(),
        'engine_sha256':hashlib.sha256((HERE/'simulation.py').read_bytes()).hexdigest(),
        'assumptions':case['assumptions'],
        'results':[next(r['record'] for r in records if r['rep']==0 and r['scenario']==s.id) for s in SCENARIOS]})
    save_json(HERE/'results/validation.json',{'passed':True,'runs':len(records),'repetitions':args.repetitions,
        'source_commit':case['source_commit'],'paired_comparisons':paired,'records':records,
        'scope':'Conditional synthetic operations; no claim of field calibration, real grid topology or complete contest coverage.'})
    print('All independent replay checks passed',flush=True)


if __name__=='__main__':main()
