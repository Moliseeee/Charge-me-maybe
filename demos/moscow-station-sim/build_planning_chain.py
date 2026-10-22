"""Export inspectable planning/operations links without altering archived decisions.

Reproduces the archived candidate screen, keeps the LP-reconstructed OD labelled,
and pairs operating comparisons by original request inputs, never by outcomes.
"""
import argparse,csv,hashlib,json,math,re
from pathlib import Path
import numpy as np

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[1]
INPUT=ROOT/'data/moscow/模型输入'
RESULT=ROOT/'docs/moscow-charging-plan/04_计算结果'
def rows(p):
 with p.open(encoding='utf-8-sig',newline='') as f:return list(csv.DictReader(f))
def read(p):return json.loads(p.read_text('utf-8'))
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def xy(lon,lat):return [round((lon-37.6)*111320*math.cos(math.radians(55.75)),3),round((lat-55.75)*110574,3)]
def number(s):
 m=re.search(r'-?\d+(?:[.,]\d+)?',str(s).replace(' ',''));return float(m[0].replace(',','.')) if m else None
def build(destination,runtime):
 regions=read(HERE/'data/planning_regions.json');case=read(runtime/'mos_case.json')
 cells=regions['cells'];index={c['id']:i for i,c in enumerate(cells)}
 pop={int(r['taz_id']):float(r['pop_300m_radius']) for r in rows(INPUT/'MOS_taz_population.csv')}
 archived=rows(RESULT/'MOS_milp_v3.0.0.csv');summary=next(r for r in archived if r['record_type']=='summary')
 candidates=[];seen=set()
 for name in ('MOS_M1b_parking_grid.csv','MOS_M2_extended.csv'):
  for r in rows(INPUT/name):
   uid=r['osm_id'] if '/' in r['osm_id'] else 'node/'+r['osm_id']
   if uid not in seen:
    seen.add(uid);candidates.append(dict(uid=uid,lon=float(r['lon']),lat=float(r['lat']),tier=r.get('tier','B') or 'B'))
 lookup={r['uid']:j for j,r in enumerate(candidates)}
 cap={}
 for r in rows(ROOT/'data/moscow/清洗/MOS_PS_capacity.csv'):
  n=number(r.get('allowed_MVA'));status=(r.get('status') or '').lower()
  if 'Москва' in r.get('location','') and n is not None:
   key=re.sub(r'^ПС\s+[\d/,\s]+кВ\s*','',r.get('name',''),flags=re.I).strip().lower()
   cap[key]=dict(name=r.get('name',''),allowed=n,status='red' if 'красн' in status else 'yellow' if 'желт' in status else 'green' if 'зелен' in status else 'unknown')
 grids=[]
 for r in rows(INPUT/'MOS_substations.csv'):
  key=r.get('name','').strip().lower();lon,lat=number(r.get('lon')),number(r.get('lat'))
  if key in cap and lon is not None and lat is not None:grids.append(dict(cap[key],lon=lon,lat=lat))
 assert grids
 kmx=111.32*math.cos(math.radians(55.75));screen={}
 for j,c in enumerate(candidates):
  distances=[math.hypot((c['lon']-g['lon'])*kmx,(c['lat']-g['lat'])*110.57) for g in grids]
  gi=int(np.argmin(distances));g=grids[gi]
  c.update(grid=gi,grid_km=distances[gi],xy=xy(c['lon'],c['lat']),eligible=g['status']!='red' and g['allowed']>0,screened=False,active=False,station=-1)
  if c['eligible']:
   key=(math.floor(c['lon']*kmx),math.floor(c['lat']*110.57));rank=(0 if c['tier']=='A' else 1,c['uid'])
   if key not in screen or rank<screen[key][0]:screen[key]=(rank,j)
 screened=sorted(v[1] for v in screen.values())
 for j in screened:candidates[j]['screened']=True
 with np.load(RESULT/'MOS_travel_matrix.npz',allow_pickle=False) as z:T=np.asarray(z['T'])
 assert T.shape==(len(cells),len(candidates))
 reach=[];fixed=[];station_lookup={s['id']:j for j,s in enumerate(case['sites'])}
 for i,c in enumerate(cells):
  near=[j for j in screened if T[i,j]<=18]
  if len(near)>8:near=sorted(near,key=lambda j:(T[i,j],j))[:8]
  for j in near:reach.append([i,j,float(T[i,j])]);candidates[j]['active']=True
  for uid,s in station_lookup.items():
   j=lookup[uid]
   if T[i,j]<=18:fixed.append([i,s,float(T[i,j])])
 allocation=[];stations=[];served=np.zeros(len(cells))
 for s,site in enumerate(case['sites']):
  j=lookup[site['id']];candidates[j]['station']=s
  for oid,mwh in site['origins']:
   i=index[int(oid)];energy=float(mwh)*1000;served[i]+=energy
   allocation.append([i,s,energy,float(T[i,j])])
  stations.append(dict(id=f's{s}',uid=site['id'],candidate=j,label=site['label'],xy=xy(site['lon'],site['lat']),units=site['units'],ports=site['units']*2,unit_kw=150,daily_capacity_kwh=site['units']*270,daily_allocated_kwh=site['daily_dc_kwh'],grid=site['grid'],allowed_mva=site['allowed_mva'],grid_status=site['grid_status'],grid_km=site['grid_distance_km']))
 for i,c in enumerate(cells):
  c.update(population_proxy=pop[c['id']],allocated_kwh=float(served[i]),unassigned_kwh=max(0,c['demand_kwh']-served[i]),private_kwh=c['demand_kwh']*case['private_energy_share'],taxi_kwh=c['demand_kwh']*(1-case['private_energy_share']))
  assert served[i]<=c['demand_kwh']+1e-5
 scenarios=[];fingerprints={}
 request_keys=['id','category','connector','origin','primary','base_kwh','depart','primary_arrival','deadline','patience','capacity_kwh','origin_battery_kwh','target_battery_kwh','travel_kwh_min','max_kw','plug_min','hold_min']
 for ident in ('baseline','peak_fixed','peak_balanced','outage'):
  raw=read(HERE/f'results/{ident}.json');replay=read(runtime/f'replay_{ident}_root.json')
  assert replay['checks']['passed'] and raw['checks']['passed']
  assert raw['case_sha256']==replay['case_sha256']==sha(runtime/'mos_case.json')
  fingerprint=hashlib.sha256(json.dumps([{k:v[k] for k in request_keys} for v in raw['vehicles']],sort_keys=True,separators=(',',':')).encode()).hexdigest();fingerprints[ident]=fingerprint
  stats=[]
  for s,site in enumerate(case['sites']):
   vehicles=[v for v in raw['vehicles'] if v['site']==site['id']];failed=[v for v in vehicles if v['outcome']!='completed']
   stats.append(dict(station=s,requests=len(vehicles),failed=len(failed),unserved_kwh=sum(max(0,v['requested_kwh']-v['delivered_kwh']) for v in vehicles),wait_over10=sum((v.get('wait_min') or 0)>10 for v in vehicles),worst_wait=max([(v.get('wait_min') or 0) for v in vehicles],default=0),issue_min=next((float(v.get('arrival') or v['primary_arrival']) for v in failed),float(max(vehicles,key=lambda v:v.get('wait_min') or 0)['arrival']) if vehicles else 0)))
  scenarios.append(dict(id=ident,summary=replay['mos_summary'],stations=stats,requests_sha256=fingerprint,base_case_sha256=raw['case_sha256'],engine_sha256=raw['engine_sha256'],replay_sha256=sha(runtime/f'replay_{ident}_root.json'),fault_site=raw.get('fault_site'),seed=raw['seed']))
 assert fingerprints['peak_fixed']==fingerprints['peak_balanced'],'Comparison must use identical original requests'
 assert len(candidates)==int(summary['raw_candidates']) and len(screened)==int(summary['screened_candidates'])
 assert sum(c['active'] for c in candidates)==int(summary['active_candidates']) and len(reach)==int(summary['allocation_edges'])
 assert sum(s['units'] for s in stations)==347 and len(stations)==199
 assert abs(sum(c['unassigned_kwh'] for c in cells)-case['planning_unassigned_kwh'])<1e-4
 sources=[HERE/'data/planning_regions.json',runtime/'mos_case.json',RESULT/'MOS_milp_v3.0.0.csv',RESULT/'MOS_travel_matrix.npz',INPUT/'MOS_params.json',ROOT/'data/moscow/清洗/MOS_PS_capacity.csv',INPUT/'MOS_substations.csv',INPUT/'MOS_M1b_parking_grid.csv',INPUT/'MOS_M2_extended.csv']
 output=dict(schema='mos-planning-chain-1',cells=cells,candidates=candidates,grids=grids,stations=stations,candidate_edges=reach,fixed_edges=fixed,allocation=allocation,scenarios=scenarios,profile=case['profile'],private_share=case['private_energy_share'],total_kwh=case['total_daily_dc_kwh'],allocated_kwh=float(served.sum()),unassigned_kwh=case['planning_unassigned_kwh'],solver=dict(status=summary['solver_status'],gap=float(summary['mip_gap']),capex_mrub=float(summary['capex_MRUB']),capacity_per_unit_kwh=270,threshold_min=18,k=8),paired_peak_requests=True,case_sha256=sha(runtime/'mos_case.json'),regions_sha256=sha(HERE/'data/planning_regions.json'),input_sha256={str(p.relative_to(ROOT)).replace('\\','/'):sha(p) for p in sources if p.is_relative_to(ROOT)},scope=dict(allocation='LP reconstruction of archived station totals; all selected-site edges <=18 min, not original MILP edge assignment',candidate_edges='reproduced archived grid qualification, 1km screen and nearest8 road-time graph',regions='aggregation only; not a constraint in archived siting',roads='OD service links only; no driving paths',missing=['bus duties and SOC constraints','compatible multi-year assets','same-source road paths','original MILP edge allocation','interactive planning solver']))
 destination.parent.mkdir(parents=True,exist_ok=True);destination.write_text(json.dumps(output,ensure_ascii=False,separators=(',',':'),allow_nan=False),encoding='utf-8')
 manifest=dict(file=destination.name,sha256=sha(destination),candidates=len(candidates),stations=len(stations),allocation_edges=len(allocation),reach_edges=len(reach))
 destination.with_name('planning_chain_manifest.json').write_text(json.dumps(manifest,indent=2),encoding='utf-8')
 print(json.dumps(dict(manifest,allocated_kwh=output['allocated_kwh'],unassigned_kwh=output['unassigned_kwh'])))
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--runtime',type=Path,required=True);p.add_argument('--output',type=Path,default=HERE/'data/planning_chain.json');a=p.parse_args();build(a.output,a.runtime)
