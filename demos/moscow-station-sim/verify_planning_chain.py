"""Independent numerical and native interaction acceptance for the UE5 chain."""
import argparse,hashlib,json,struct
from pathlib import Path
import numpy as np
from verify_ue_native import read,power

ROOT=Path(__file__).resolve().parents[2]
def verify_data(path,runtime):
 d=read(path);cells=d['cells'];sites=d['stations'];candidates=d['candidates'];n=len(cells)
 assert n==2503 and len(candidates)==3305 and len(sites)==199
 assert sum(s['units'] for s in sites)==347 and sum(s['ports'] for s in sites)==694
 for s in sites:assert s['ports']==s['units']*2 and s['unit_kw']==150 and abs(s['daily_capacity_kwh']-s['units']*270)<1e-8
 assert abs(sum(c['demand_kwh'] for c in cells)-91580)<1e-6
 for name,sha in d['input_sha256'].items():assert hashlib.sha256((ROOT/name).read_bytes()).hexdigest()==sha,name
 with np.load(ROOT/'docs/moscow-charging-plan/04_计算结果/MOS_travel_matrix.npz',allow_pickle=False) as z:times=z['T']
 assert times.shape==(n,len(candidates))
 origin=np.zeros(n);station=np.zeros(len(sites));seen=set()
 for i,s,energy,minutes in d['allocation']:
  assert (i,s) not in seen;seen.add((i,s));assert energy>0 and 0<=minutes<=18
  assert abs(minutes-float(times[i,sites[s]['candidate']]))<1e-6
  origin[i]+=energy;station[s]+=energy
 for i,c in enumerate(cells):
  assert abs(origin[i]-c['allocated_kwh'])<1e-7 and origin[i]<=c['demand_kwh']+1e-5
  assert abs(c['demand_kwh']-origin[i]-c['unassigned_kwh'])<1e-5
  assert abs(c['private_kwh']+c['taxi_kwh']-c['demand_kwh'])<1e-8
 for s,amount in zip(sites,station):assert abs(s['daily_allocated_kwh']-amount)<1e-6 and amount<=s['daily_capacity_kwh']+1e-4
 assert abs(origin.sum()-d['allocated_kwh'])<1e-6 and abs(sum(c['unassigned_kwh'] for c in cells)-d['unassigned_kwh'])<1e-4
 screened=[i for i,c in enumerate(candidates) if c['screened']];expected=set()
 for i in range(n):
  reach=[j for j in screened if times[i,j]<=18]
  if len(reach)>8:reach=sorted(reach,key=lambda j:(times[i,j],j))[:8]
  expected.update((i,j) for j in reach)
 assert expected=={(i,j) for i,j,_ in d['candidate_edges']}
 for i,j,t in d['candidate_edges']:assert abs(t-float(times[i,j]))<1e-6
 assert len(d['candidate_edges'])==18370
 assert sum(c['active'] for c in candidates)==1108 and len(screened)==1128
 case=read(runtime/'mos_case.json');assert hashlib.sha256((runtime/'mos_case.json').read_bytes()).hexdigest()==d['case_sha256']
 for scenario in d['scenarios']:
  p=runtime/f'replay_{scenario["id"]}_root.json';r=read(p)
  assert hashlib.sha256(p.read_bytes()).hexdigest()==scenario['replay_sha256']
  assert r['case_sha256']==scenario['base_case_sha256']==d['case_sha256'] and r['engine_sha256']==scenario['engine_sha256']
  assert r['mos_summary']==scenario['summary'] and r['checks']['passed']
 assert d['scenarios'][1]['requests_sha256']==d['scenarios'][2]['requests_sha256']
 assert d['scenarios'][1]['summary']['base_demand_kwh']==d['scenarios'][2]['summary']['base_demand_kwh']
 return d

def verify_captures(folder,d,w,h,log,runtime):
 names=['reach','cell','allocation','hour','local-start','paused-a','paused-b','reverse','edge','capacity','capacity-local','feedback','balanced','inputs','en','interior','return','guide-reach','guide-allocation','guide-capacity','guide-feedback'];frames={}
 for name in names:
  path=folder/('chain-'+name+'.json');v=read(path);frames[name]=v
  assert v['build_id']=='moscow-chain-20261022'
  blob=path.with_suffix('.png').read_bytes();assert blob[:8]==b'\x89PNG\r\n\x1a\n' and struct.unpack('>II',blob[16:24])==(w,h)
  p=v['planning'];c=p['chain'];assert c['available'] and c['case_sha256']==d['case_sha256']
  assert abs(c['total_kwh']-91580)<1e-5 and abs(c['allocated_kwh']+c['unassigned_kwh']-91580)<1e-4
  scope=[i for i,cell in enumerate(d['cells']) if i==c['cell']] if c['cell']>=0 else [i for i,cell in enumerate(d['cells']) if p['selected']<0 or cell['region']==p['selected']]
  assert c['scope_cells']==len(scope)
  assert abs(c['scope_kwh']-sum(d['cells'][i]['demand_kwh'] for i in scope))<.05
  assert abs(c['scope_allocated_kwh']-sum(d['cells'][i]['allocated_kwh'] for i in scope))<.05
  assert abs(c['scope_unassigned_kwh']-sum(d['cells'][i]['unassigned_kwh'] for i in scope))<.05
  expected=0
  for rank,(i,s,kwh,_) in enumerate(d['allocation']):
   if i not in scope or (c['station']>=0 and s!=c['station']):continue
   t=1 if p['local'] and i not in scope else p['progress']
   expected+=kwh*max(0,min(1,(t-rank/len(d['allocation'])*.7)*4))
  assert abs(c['revealed_allocation_kwh']-expected)<.1,(name,'revealed amount')
  if c['chapter']==3 and p['view']:
   for sample in c['capacity_samples']:
    i=sample['station'];s=d['stations'][i];t=1 if p['local'] and c['station']>=0 and i!=c['station'] else p['progress']
    height=1+s['units']*150*max(0,min(1,(t-i/len(d['stations'])*.6)*3))
    assert sample['visible'] and abs(sample['scale_z']-height)<.02,(name,i,'actual mesh capacity')
  elif c['chapter']!=3 or not p['view']:assert all(not b['visible'] for b in c['capacity_samples'])
  if p['view'] and c['chapter']>0:
   for sample in p['world_heat_samples']:assert sample['visible']
 for a,b in [('paused-a','paused-b')]:assert frames[a]['planning']==frames[b]['planning'],'Pause drift'
 assert frames['reverse']['planning']['progress']<frames['paused-a']['planning']['progress']
 assert frames['cell']['planning']['chain']['cell']>=0 and frames['cell']['ui_click']['key']=='chain:mapcell'
 assert frames['hour']['planning']['chain']['hour']==8
 edge=frames['edge']['planning']['chain'];assert edge['edge']>=0 and edge['cell']>=0 and edge['station']>=0
 row=d['allocation'][edge['edge']];assert row[0]==edge['cell'] and row[1]==edge['station']
 assert frames['local-start']['planning']['local'] and frames['capacity-local']['planning']['local']
 assert frames['capacity']['planning']['chain']['station']>=0 and frames['capacity']['ui_click']['key']=='chain:mapstation'
 assert frames['feedback']['planning']['chain']['chapter']==4 and frames['balanced']['planning']['chain']['scenario']==2
 assert frames['inputs']['planning']['chain']['chapter']==5 and frames['en']['layout']['language']=='en'
 v=frames['interior'];assert not v['planning']['view'] and v['station_interior']
 s=v['planning']['chain']['station'];assert v['selected_site']==d['stations'][s]['id'] and v['plan']=='peak_balanced'
 replay=read(runtime/f'replay_{v["plan"]}_root.json');t=v['minute'];rows=replay['station_pack']['stations'][v['selected_site']]['vehicles']
 assert len(v['interior_bays'])==d['stations'][s]['ports']
 assert abs(v['interior_metrics'].get('power_kw',0)-sum(power(row,t) for row in rows))<.01
 assert frames['return']['planning']['view'] and frames['return']['planning']['chain']['station']==s
 for i,name in enumerate(('guide-reach','guide-allocation','guide-capacity','guide-feedback'),1):
  c=frames[name]['planning']['chain'];assert c['chapter']==i and c['guide'] and c['cell']==c['station']==-1
 # Numeric state alone cannot prove text reached the framebuffer. These quiet
 # panel regions contain no bright geometry; check actual glyph pixels after
 # switching language and after reusing the same labels in another chapter.
 from PIL import Image
 scale=w/1280
 for name in ('en','guide-feedback'):
  pixels=np.asarray(Image.open(folder/('chain-'+name+'.png')).convert('RGB'))
  for label,rect,minimum in [('daily',(1017,135,1245,165),80),('fullscreen',(1195,21,1255,53),25),('regions-tab',(270,22,374,52),60),('region-row',(32,140,236,164),60)]:
   x0,y0,x1,y1=(round(v*scale) for v in rect);crop=pixels[y0:y1,x0:x1].astype(float)
   ink=(crop[:,:,0]>145)&(crop[:,:,1]>155)&(crop[:,:,2]>155)
   assert ink.sum()>minimum*scale*scale,(name,label,'native English glyphs missing')
 text=log.read_text('utf-8',errors='replace')
 for forbidden in ('Fatal error','Assertion failed','Array index out of bounds','Chain QA click failed'):assert forbidden not in text,forbidden
 return [dict(view=name,sha256=hashlib.sha256((folder/('chain-'+name+'.png')).read_bytes()).hexdigest()) for name in names]

if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('data',type=Path);p.add_argument('--runtime',type=Path,required=True);p.add_argument('--captures',type=Path);p.add_argument('--log',type=Path);p.add_argument('--width',type=int,default=1280);p.add_argument('--height',type=int,default=720);p.add_argument('--report',type=Path,required=True);a=p.parse_args()
 data=verify_data(a.data,a.runtime);report={'passed':True,'candidate_edges':18370,'allocation_edges':len(data['allocation']),'fixed_assets':[199,347,694],'daily_conservation':True,'paired_peak_inputs':True}
 if a.captures:
  report['native_views']=verify_captures(a.captures,data,a.width,a.height,a.log,a.runtime)
  report['english_glyph_pixels_verified']=True
 a.report.parent.mkdir(parents=True,exist_ok=True);a.report.write_text(json.dumps(report,indent=2),encoding='utf-8');print('Chain verified:',len(report.get('native_views',[])),'native views')
