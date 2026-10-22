"""Lock cinematic objects and compatible reachability to the same fixed-plan OD.

This is an explanatory presentation of the archived installation and reconstructed
allocation, not an exported optimisation trace or simulated road trajectories.
"""
from pathlib import Path
import argparse,hashlib,json,math
import numpy as np
HERE=Path(__file__).resolve().parent;ROOT=HERE.parents[1]
def read(p):return json.loads(p.read_text('utf-8'))
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def build(runtime,destination):
 chain=read(runtime/'planning_chain.json');cells=chain['cells'];sites=chain['stations'];candidates=chain['candidates']
 source=next(i for i,c in enumerate(cells) if c['id']==627)
 hero=next(i for i,s in enumerate(sites) if s['uid']=='way/381338981');region=cells[source]['region']
 matrix=ROOT/'docs/moscow-charging-plan/04_计算结果/MOS_travel_matrix.npz'
 with np.load(matrix,allow_pickle=False) as z:times=z['T']
 selected={s['candidate'] for s in sites};source_edges=[i for i,e in enumerate(chain['allocation']) if e[0]==source]
 source_destinations={sites[chain['allocation'][i][1]]['candidate'] for i in source_edges}
 compatible=[j for j,c in enumerate(candidates) if c['screened'] and times[source,j]<=18]
 assert source_destinations<=set(compatible)
 # The illustration uses all screened candidates within 18 minutes, not the
 # original nearest8 variable graph: this is compatible with reconstructed OD.
 others=sorted((j for j in compatible if j not in selected),key=lambda j:(times[source,j],j))
 choices=sorted(source_destinations)+others[:max(0,8-len(source_destinations))]
 assert len(choices)==8
 x=[c['xy'][0] for c in cells if c['region']==region];y=[c['xy'][1] for c in cells if c['region']==region]
 regional=[j for j,c in enumerate(candidates) if c['screened'] and min(x)-1000<=c['xy'][0]<=max(x)+1000 and min(y)-1000<=c['xy'][1]<=max(y)+1000]
 # Stratify background markers, keeping the eight inspectable choices exact.
 background=regional[::max(1,math.ceil(len(regional)/160))]
 hero_edges=[i for i,e in enumerate(chain['allocation']) if e[1]==hero]
 destinations={hero}|{chain['allocation'][i][1] for i in source_edges}
 totals={}
 for i,s,amount,t in chain['allocation']:
  if cells[i]['region']==region:totals[s]=totals.get(s,0)+amount
 destinations.update(s for s,_ in sorted(totals.items(),key=lambda v:-v[1])[:4])
 focus_edges=source_edges+hero_edges+[i for i,e in enumerate(chain['allocation']) if cells[e[0]]['region']==region and e[1] in destinations]
 focus_edges=list(dict.fromkeys(focus_edges))
 assert all(candidates[sites[chain['allocation'][e][1]]['candidate']]['screened'] and chain['allocation'][e][3]<=18 for e in focus_edges)
 replay=read(runtime/'replay_peak_fixed_root.json');station=replay['station_pack']['stations'][sites[hero]['id']]
 car=next(v for v in station['vehicles'] if v['id']=='V03838');assert car['bay_id'].endswith('_u5_p1') and car['wait_min']>0
 raw=read(HERE/'results/peak_fixed.json');vehicle=next(v for v in raw['vehicles'] if v['id']==car['id'])
 assert vehicle['origin']==str(cells[source]['id']) and vehicle['site']==sites[hero]['uid']
 output=dict(schema='mos-five-story-1',durations=[25,35,40,60,60],source_cell=source,hero_station=hero,region=region,source_edges=source_edges,hero_edges=hero_edges,focus_edges=focus_edges,candidate_choices=choices,candidate_times=[float(times[source,j]) for j in choices],candidate_background=background,candidate_eligible_count=len(compatible),reach_rule='screened candidates, all road times <=18min; no nearest8 truncation; compatible with reconstructed fixed-plan allocation',operation=dict(plan='peak_fixed',vehicle=car['id'],origin=str(cells[source]['id']),bay=car['bay_id'],arrival=car['arrival_min'],enter=car['enter_min'],start=car['start_min'],end=car['end_min'],leave=car['leave_min'],segments=car['segments'],requested_dc_kwh=vehicle['requested_kwh'],received_battery_kwh=car['delivered_kwh'],initial_soc=car['initial_kwh']/car['battery_kwh']),input_sha256={name:sha(runtime/name) for name in ('planning_chain.json','planning_regions.json','mos_case.json','replay_peak_fixed_root.json','station_placements.json')},matrix_sha256=sha(matrix),scope='Explanatory demand-to-station reveal; regions aggregate sources, not new siting constraints; fixed 199/347/694 assets; synthetic private/taxi events')
 destination.parent.mkdir(parents=True,exist_ok=True);destination.write_text(json.dumps(output,ensure_ascii=False,separators=(',',':')),encoding='utf-8')
 manifest=dict(file=destination.name,sha256=sha(destination),hero='MOS 147',origin=627,units=sites[hero]['units'],ports=sites[hero]['ports'])
 destination.with_name('five_step_story_manifest.json').write_text(json.dumps(manifest,indent=2),encoding='utf-8')
 print(json.dumps(dict(manifest,choices=len(choices),focus_edges=len(focus_edges),hero_sources=len(hero_edges))))
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--runtime',type=Path,required=True);p.add_argument('--output',type=Path,default=HERE/'data/five_step_story.json');a=p.parse_args();build(a.runtime,a.output)
