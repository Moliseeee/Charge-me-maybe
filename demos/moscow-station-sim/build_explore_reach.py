"""Export complete screened <=18 minute reachability for native object inspection."""
from pathlib import Path
import argparse,hashlib,json,struct
import numpy as np
HERE=Path(__file__).resolve().parent;ROOT=HERE.parents[1]
def main():
 p=argparse.ArgumentParser();p.add_argument('--runtime',type=Path);a=p.parse_args()
 matrix=ROOT/'docs/moscow-charging-plan/04_计算结果/MOS_travel_matrix.npz'
 chain=json.loads((HERE/'data/planning_chain.json').read_text('utf-8'));screened=np.array([c['screened'] for c in chain['candidates']])
 with np.load(matrix,allow_pickle=False) as z:times=z['T']
 offsets=[0];records=[]
 for row in times:
  indices=np.flatnonzero(screened & (row<=18));records.extend((int(j),float(row[j])) for j in indices);offsets.append(len(records))
 blob=b'MOSRCH01'+struct.pack('<II',len(times),len(records))+struct.pack('<'+'I'*len(offsets),*offsets)+b''.join(struct.pack('<If',j,t) for j,t in records)
 dest=HERE/'data/explore_reach.bin';dest.write_bytes(blob)
 manifest={'file':dest.name,'sha256':hashlib.sha256(blob).hexdigest(),'matrix_sha256':hashlib.sha256(matrix.read_bytes()).hexdigest(),'cells':len(times),'edges':len(records),'rule':'screened and road time <=18min, no nearest8 truncation','source_627_count':offsets[627]-offsets[626]}
 raw=HERE/'results/peak_fixed.json';r=json.loads(raw.read_text('utf-8'))
 context={'schema':'mos-explore-1','reach_sha256':manifest['sha256'],'events_sha256':hashlib.sha256(raw.read_bytes()).hexdigest(),'vehicle_origins':{v['id']:int(v['origin']) for v in r['vehicles']}}
 context_path=HERE/'data/explore_context.json';context_path.write_text(json.dumps(context,separators=(',',':')),'utf-8')
 context_path.with_name('explore_context_manifest.json').write_text(json.dumps({'file':context_path.name,'sha256':hashlib.sha256(context_path.read_bytes()).hexdigest()},indent=2),'utf-8')
 dest.with_name('explore_reach_manifest.json').write_text(json.dumps(manifest,indent=2),'utf-8')
 if a.runtime:(a.runtime/dest.name).write_bytes(blob);(a.runtime/context_path.name).write_bytes(context_path.read_bytes())
 print(json.dumps(manifest))
if __name__=='__main__':main()
