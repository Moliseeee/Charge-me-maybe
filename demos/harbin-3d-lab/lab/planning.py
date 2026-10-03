"""Georeferenced scenario adapter for the existing audited construction MILP.

No old synthetic coordinates or integer public-vehicle samples enter this case.
The existing mathematical kernel is imported read-only; its source hash is saved.
"""
import copy
import math
import time
from pathlib import Path
from collections import defaultdict
import numpy as np
from .common import OUT, read, save, sha256
from .kernel import core
from .kernel.regional import regionise
from .kernel.validation import audit
from .temporal import spread_requests


def prepare_arcs(case, scene):
    core.prepare_case(case)
    arcs = []
    for r in case['requests']:
        for s in case['sites']:
            route = scene['routes'][f"{r['zone']}:{s['id']}"]
            tau = route['minutes']
            if tau > r['max_minutes']:
                continue
            arrival = r['arr'] + int(math.ceil(tau/30 - 1e-10))
            for k in case['charger_types']:
                if r['g'] in ('taxi','fleet') and k['id'] != 'fast':
                    continue
                for start in range(arrival, min(r['dep'], arrival+r['wait_slots'])+1):
                    power, end = core._profile(start,r['e'],k['power'])
                    if end > r['dep']:
                        continue
                    release = r['dep'] if r['g']=='private' else end
                    arcs.append({'id':f'a{len(arcs)}','request':r['id'],'node':r['node'],
                       'site':s['id'],'k':k['id'],'start':start,'end':end,'release':release,
                       'occupancy':[h%336 for h in range(start,release)],'power_profile':power,
                       'distance_minutes':tau,'site_arrival':arrival,
                       'actual_charge_end':start*.5+r['e']/k['power']})
    case['arcs'] = arcs
    menus=[]
    for trip in case['bus_trips']:
        menus.append({'id':f'b{len(menus)}','node':trip['node'],'q':trip['q'],'site':None,'k':None,
            'start':trip['end'],'end':trip['end'],'e':0.,'out_kwh':0.,'back_kwh':0.,'dir_kwh':trip['dir_kwh'],
            'out_minutes':0.,'back_minutes':0.,'actual_charge_end':trip['end']*.5,'occupancy':[],'power_profile':[]})
        # Real-road round-trip service starts/ends at s0. Only the declared depot
        # supplies guaranteed bus reservations; other parking is not assumed bus accessible.
        for sid in ('s0',):
            e = trip['night_e']/4 if trip['q']%4<3 else trip['night_e']
            start=trip['end']+1
            power,end=core._profile(start,e,30.)
            if end+1>trip['next_start']:
                continue
            menus.append({'id':f'b{len(menus)}','node':trip['node'],'q':trip['q'],'site':sid,'k':'fast',
                'start':start,'end':end,'e':e,'out_kwh':trip['out_kwh'],'back_kwh':trip['back_kwh'],
                'dir_kwh':0.,'out_minutes':2.,'back_minutes':2.,'occupancy':[h%336 for h in range(start,end)],
                'power_profile':power,'actual_charge_end':start*.5+e/30.})
    case['menus']=menus
    boundaries=defaultdict(set)
    for action in arcs+[m for m in menus if m['site']]:
        peak=30. if action['k']=='fast' else 7.
        for h,p in action['power_profile']:
            length=p*.5/peak
            if 1e-10<length<.5-1e-10:
                boundaries[(action['node'],h)].add(length)
    case['power_atoms']=[]
    for (nid,h),ends in boundaries.items():
        points=[0.]+sorted(ends)+[.5]
        case['power_atoms'] += [{'node':nid,'h':h,'lo':a,'hi':b} for a,b in zip(points[:-1],points[1:])]


def make_case(scene):
    case=core.generate_case(20261001)
    case['nodes']=[{'id':'root','year':0,'parent':None,'prob':1.,'growth':1.},
                  {'id':'y27','year':1,'parent':'root','prob':1.,'growth':1.55},
                  {'id':'y28','year':2,'parent':'y27','prob':1.,'growth':2.15}]
    case['calendar_years']={'root':2026,'y27':2027,'y28':2028}
    case['scenario_label']='declared growth path; no calibrated prediction or adaptive scenario-tree claim'
    case['public_model']='continuous batch flow'
    case['cost_unit']='synthetic investment units (not RMB or RUB)'
    case['geography_source']='real OSM roads and parking geometry; all operating assets are scenarios'
    case['zones']=[{'id':z['id'],'features':[],'demand_total':0.} for z in scene['zones']]
    case['adjacency']=scene['adjacency']
    # This matrix only seeds the legacy preprocessor. Actual public arcs below
    # always use directed origin-to-entrance routes stored in the scene.
    case['roads']=[{'u':a,'v':b,'minutes':3.} for a,b in scene['adjacency'] for a,b in ((a,b),(b,a))]
    for s,geo in zip(case['sites'],scene['sites']):
        s['zone']=geo['zone']; s['queue_space']=6.; s['bus_access']=s['id']=='s0'
        s['faults']={n['id']:{'fast':{},'slow':{}} for n in case['nodes']}
        s['firm']={n['id']:{'fast':{str(h):1. for h in range(336)},'slow':{str(h):0. for h in range(336)}} for n in case['nodes']}
        if s['owner']=='E':
            s['max_guns']=6; s['space']=6
        s['ess_max']=int(s['id']=='s5'); s['pv_max']=int(s['id']=='s5')
    pops=np.array([z['population_2020'] for z in scene['zones']])
    relative=np.clip((pops+300)/(pops.mean()+300),.5,1.5)
    requests=[]
    for node in case['nodes']:
        for day in range(7):
            for z in scene['zones']:
                boundary=.12 if z['boundary'] else 0.
                weight=float(relative[z['id']])*(1+boundary)*node['growth']*(1.2 if day==4 else 1.)
                for label,arr,dep,count,e,g,wait in [
                    ('day',18,30,.23,18.,'private',3),
                    ('night',42,60,.16,20.,'private',3),
                    ('taxi',34,39,.12,12.,'taxi',2)]:
                    requests.append({'id':f"{node['id']}_{z['id']}_{day}_{label}",'node':node['id'],
                         'zone':z['id'],'g':g,'day':day,'arr':day*48+arr,'dep':day*48+dep,
                         'count':count*weight,'e':e,'integer':False,'peak':day==4,
                         'wait_slots':wait,'max_minutes':18.,'external_share':boundary/(1+boundary),
                         'source':'synthetic temporal profile weighted by 2020 population'})
            requests.append({'id':f"{node['id']}_fleet_{day}",'node':node['id'],
                'zone':case['sites'][0]['zone'],'g':'fleet','day':day,'arr':day*48+10,'dep':day*48+14,
                'count':.4*node['growth'],'e':10.,'integer':False,'peak':day==4,'wait_slots':2,'max_minutes':18.,'external_share':0.})
    requests=spread_requests(requests)
    case['requests']=requests
    case['temporal_profile']={'id':'hourly-exhibition-v2','observed':False,
        'description':'Normalized hourly private day/night, taxi and fleet profiles; every original daily batch count and kWh preserved; dwell durations unchanged'}
    route_m=sum(math.dist(a,b) for a,b in zip(scene['bus_route']['points'][:-1],scene['bus_route']['points'][1:]))
    route_kwh=max(4.,route_m/1000*1.1)
    if route_kwh*4+2>65:
        raise ValueError('Bus route needs a larger declared battery or changed timetable; not silently adjusted.')
    original=[q for q in case['bus_trips'] if q['node']=='root']
    case['bus_trips']=[]
    for node in case['nodes']:
        for item in original:
            trip=dict(item,node=node['id'],route_kwh=route_kwh,night_e=(route_kwh*4+2)/.98)
            case['bus_trips'].append(trip)
    case['witness']={'construction':[]}
    for s in case['sites']:
        if s['owner']=='N':
            case['witness']['construction'] += [{'key':['y',s['id'],'root'],'value':1},
                {'key':['z',s['id']+'_basic','root'],'value':1},{'key':['n',s['id'],'fast','root'],'value':1}]
    case['witness']['construction'] += [{'key':['ne','s5','root'],'value':1},{'key':['np','s5','root'],'value':1}]
    case['budget']={n['id']:2000. for n in case['nodes']}
    for z in case['zones']:
        rr=[r for r in requests if r['node']=='root' and r['zone']==z['id']]
        z['features']=[sum(r['count']*r['e'] for r in rr if int(r['arr']*.5%24)//6==q) for q in range(4)]
        z['features'] += [sum(r['count'] for r in rr if r['g']==g) for g in ('private','taxi','fleet')]
        z['demand_total']=sum(r['count']*r['e'] for r in rr)*52
    regionise(case)
    prepare_arcs(case,scene)
    case['kernel_sha256']=sha256(Path(__file__).parent/'kernel/core.py')
    save(OUT/'case.json',case)
    for z in scene['zones']:
        z['region']=case['regions'][z['id']]
    scene['regions']=case['regionalisation']
    save(OUT/'scene.json',scene)
    return case


def solve_all(case):
    summaries=[]
    for name,theta,kwargs in [('existing',0.,{'_fixed_build':[],'_objective':'service'}),
            ('joint',.9,{}),('energy',.9,{'_fixed_build':case['witness']['construction']})]:
        start=time.perf_counter()
        print('Solving',name,'requests',len(case['requests']),'arcs',len(case['arcs']),flush=True)
        result=core.solve_case(case,theta,time_limit=120,**kwargs)
        capex = result.get('objective') if name!='existing' else 0.
        initial_status = {k:result.get(k) for k in ('status','objective','bound','gap','seconds')}
        if name!='existing' and result.get('solution'):
            potential=core.solve_capacity(case,result,theta,time_limit=120)
            if potential.get('solution'):
                result=potential
        if name=='energy' and result.get('solution'):
            chosen={tuple(v['key']):v['value'] for v in result['solution']['values']}
            fixed={('x',a['id']):chosen.get(('x',a['id']),0.) for a in case['arcs']}
            fixed.update({('xi',m['id']):chosen.get(('xi',m['id']),0.) for m in case['menus']})
            dispatch=core.solve_case(case,theta,time_limit=120,_fixed_build=result['solution']['construction'],
                         _fixed_ops=fixed,_objective='energy')
            if dispatch.get('solution'):
                result=dispatch
        result['investment']=capex
        result['construction_solve']=initial_status
        result['plan_id']=name
        result['label']={'existing':'现网诊断','joint':'联合新扩建','energy':'能源示范策略（固定建设）'}[name]
        result['target']=theta
        check=audit(case,result,theta)
        save(OUT/f'plan_{name}.json',result); save(OUT/f'audit_{name}.json',check)
        print(name,result['status'],result.get('objective'),'audit',check['passed'],flush=True)
        if not check['passed']:
            print(check.get('violations',[])[:5],flush=True)
        summaries.append({'id':name,'status':result['status'],'investment':capex,'objective':result.get('objective'),
                          'gap':result.get('gap'),'seconds':time.perf_counter()-start,'audit_passed':check['passed']})
    save(OUT/'planning_summary.json',summaries)
    return summaries


if __name__=='__main__':
    case=make_case(read(OUT/'scene.json'))
    solve_all(case)
