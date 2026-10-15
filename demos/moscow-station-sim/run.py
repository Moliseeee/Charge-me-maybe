"""Recompute operations and export replay, vehicle/station CSVs and provenance."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import time
from simulation import SCENARIOS, simulate

HERE=Path(__file__).resolve().parent


def save_json(path,data):
    path=Path(path);path.parent.mkdir(parents=True,exist_ok=True)
    temp=path.with_suffix(path.suffix+'.tmp')
    temp.write_text(json.dumps(data,ensure_ascii=False,allow_nan=False,separators=(',',':')),encoding='utf-8')
    temp.replace(path)


def write_csv(path,rows):
    if not rows:return
    keys=list(rows[0])
    with path.open('w',encoding='utf-8-sig',newline='') as f:
        writer=csv.DictWriter(f,fieldnames=keys);writer.writeheader();writer.writerows(rows)


def export(case,result,output):
    output=Path(output);output.mkdir(parents=True,exist_ok=True)
    engine_file=HERE/'simulation.py'
    if engine_file.is_file():result.setdefault('engine_sha256',hashlib.sha256(engine_file.read_bytes()).hexdigest())
    ident=result['scenario']['id']
    save_json(output/f'{ident}.json',result)
    write_csv(output/f'{ident}_stations.csv',result['sites'])
    keys=['id','category','connector','origin','primary','site','port','base_kwh','requested_kwh',
          'depart','arrival','start','finished','release','wait_min','delivered_kwh','outcome','detour_min']
    write_csv(output/f'{ident}_vehicles.csv',[{k:c.get(k) for k in keys} for c in result['vehicles']])
    return {'id':ident,'label':result['scenario']['label'],'seed':result['seed'],
            'summary':result['summary'],'checks':result['checks'],
            'sha256':hashlib.sha256((output/f'{ident}.json').read_bytes()).hexdigest()}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--scenario',default='all',choices=['all']+[s.id for s in SCENARIOS])
    p.add_argument('--seed',type=int,default=20261015)
    p.add_argument('--output',type=Path,default=HERE/'results')
    p.add_argument('--repetitions',type=int,default=1)
    args=p.parse_args()
    if not 1<=args.repetitions<=100:raise ValueError('Repetitions must be 1..100')
    case=json.loads((HERE/'data/case.json').read_text(encoding='utf-8'))
    selected=[s for s in SCENARIOS if args.scenario in ('all',s.id)]
    summaries=[];ensemble=[]
    for rep in range(args.repetitions):
        for scenario in selected:
            started=time.perf_counter()
            result=simulate(case,scenario,args.seed+rep)
            result['source_commit']=case['source_commit']
            result['case_sha256']=hashlib.sha256((HERE/'data/case.json').read_bytes()).hexdigest()
            result['runtime_seconds']=round(time.perf_counter()-started,4)
            if rep==0:summaries.append(export(case,result,args.output))
            ensemble.append({'rep':rep,'seed':args.seed+rep,'scenario':scenario.id,
                'passed':result['checks']['passed'],**result['summary']})
            print(f'{scenario.id} seed={args.seed+rep}: {result["summary"]["completed"]}/{result["summary"]["requests"]} completed; '
                  f'wait P95={result["summary"]["wait_p95_min"]:.2f} min; checks={result["checks"]["passed"]}',flush=True)
    save_json(args.output/'index.json',{'source_commit':case['source_commit'],
        'case_sha256':hashlib.sha256((HERE/'data/case.json').read_bytes()).hexdigest(),
        'assumptions':case['assumptions'],'results':summaries})
    save_json(args.output/'ensemble.json',ensemble)
    return summaries


if __name__=='__main__':main()
