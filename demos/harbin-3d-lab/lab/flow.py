"""Continuous public-request flow, with deterministic FIFO and physical limits.

There are no sampled/integer private cars. Public batches may split. Bus menus
remain discrete duties. Coordinated playback is distinct from autonomous flow.
Autonomous admission conservatively reserves grid power without depending on
future battery discharge; storage/PV then reduce imported energy. This is an
operating policy, not a claim of maximum controllable throughput.
"""
from collections import defaultdict
import math
import time
import numpy as np
from .common import read, save, OUT
from .kernel.validation import values_map, asset_state, ancestry

WEEK=10080
TAIL=1440
HORIZON=WEEK+TAIL


def _span(a,b,length=HORIZON):
    return max(0,int(math.floor(a+1e-8))), min(length,int(math.ceil(b-1e-8)))


def deposit(array,start,end,value,average=False):
    lo,hi=_span(start,end,len(array))
    if hi<=lo:
        return
    array[lo:hi]+=value
    if average:
        array[lo]-=value*max(0.,start-lo)
        array[hi-1]-=value*max(0.,hi-end)


def initialise(case,result,nid):
    vals=values_map(result)
    sites={s['id']:s for s in case['sites']}
    states={sid:asset_state(case,vals,nid,sid) for sid in sites}
    timeline={sid:{name:np.zeros(HORIZON) for name in
              ('ev','peak','waiting','completed','completed_kwh','arrivals','public_occupied','bus_reserved','grid','pv','charge','discharge','soc')}
              for sid in sites}
    used={(sid,k['id']):np.zeros(HORIZON) for sid in sites for k in case['charger_types']}
    caps={}
    for sid,s in sites.items():
        for k in case['charger_types']:
            caps[sid,k['id']]=np.array([max(0.,states[sid]['guns'][k['id']]-s['faults'].get(nid,{}).get(k['id'],{}).get(str((h//30)%336),0)) for h in range(HORIZON)])
            if s['owner']=='F':
                firm=np.array([s['firm'].get(nid,{}).get(k['id'],{}).get(str((h//30)%336),s['m0'][k['id']]) for h in range(HORIZON)])
                caps[sid,k['id']]=np.minimum(caps[sid,k['id']],firm)
            if not states[sid]['grid_ready'] or next(n['year'] for n in case['nodes'] if n['id']==nid)>s['lease_end']:
                caps[sid,k['id']][:]=0.
    fcap={f['id']:f['capacity']+sum(p['gain_feeder']*vals.get(('z',p['id'],a),0.)
          for p in case['grid_projects'] if p['feeder']==f['id'] for a in ancestry(case,nid)
          if next(n['year'] for n in case['nodes'] if n['id']==a)<=next(n['year'] for n in case['nodes'] if n['id']==nid)-p['lead']) for f in case['feeders']}
    return vals,sites,states,timeline,used,caps,fcap


def apply_action(timeline,used,sid,k,start,end,release,amount,power,eta,public=True):
    deposit(used[sid,k],start,release,amount)
    deposit(timeline[sid]['public_occupied' if public else 'bus_reserved'],start,release,amount)
    deposit(timeline[sid]['ev'],start,end,power/eta*amount,True)
    deposit(timeline[sid]['peak'],start,end,power/eta*amount)


def _bus(case,result,nid,timeline,used,closed):
    menus={m['id']:m for m in case['menus']}
    selected={menus[r['menu']]['q']:menus[r['menu']] for r in result['solution']['selected_bus'] if menus[r['menu']]['node']==nid}
    trips=sorted([q for q in case['bus_trips'] if q['node']==nid],key=lambda q:q['q'])
    battery=trips[0]['initial']; events=[]; conflicts=[]; halted=False
    for trip in trips:
        menu=selected[trip['q']]
        before=battery
        if halted or battery-trip['route_kwh']<trip['soc_min']-1e-6:
            halted=True
            conflicts.append({'q':trip['q'],'reason':'insufficient energy for scheduled departure'})
            events.append({'q':trip['q'],'start':trip['start']*30,'end':trip['end']*30,'soc_before':before,'soc_after':before,'feasible':False})
            continue
        battery-=trip['route_kwh']
        charged=0.
        if menu['site'] and menu['site']!=closed:
            battery-=menu['out_kwh']
            battery+=menu['e']*trip['eta']; charged=menu['e']
            battery-=menu['back_kwh']
            for shift in (-WEEK,0,WEEK):
                a=menu['start']*30+shift; b=menu['actual_charge_end']*60+shift; release=menu['end']*30+shift
                if b>0 and a<HORIZON:
                    apply_action(timeline,used,menu['site'],'fast',a,b,release,1.,30.,.95,False)
        elif closed is not None and menu['site']==closed:
            conflicts.append({'q':trip['q'],'reason':'reserved charging site closed'})
            battery-=trip['dir_kwh']
        else:
            battery-=menu['dir_kwh']
        if battery<trip['soc_min']-1e-6 or battery>trip['soc_max']+1e-6:
            conflicts.append({'q':trip['q'],'reason':'battery bound violation'}); halted=True
        events.append({'q':trip['q'],'start':trip['start']*30,'end':trip['end']*30,
             'soc_before':before,'soc_after':battery,'charging_site':menu['site'],
             'charging_start':menu['start']*30,'charging_end':menu['actual_charge_end']*60,
             'output_kwh':charged,'feasible':not halted and not(closed is not None and menu['site']==closed)})
    return {'events':events,'conflicts':conflicts,'feasible':not conflicts,'initial_kwh':trips[0]['initial'],
            'final_kwh':battery,'periodic_residual':battery-trips[0]['initial']}


def run(case,result,scene,nid='root',mode='coordinated',multiplier=1.,closed=None,pv_on=True,ess_on=True,cancel=None):
    started=time.perf_counter()
    if nid not in {n['id'] for n in case['nodes']}:
        raise ValueError('Unknown year/node')
    if not .5<=multiplier<=1.5:
        raise ValueError('Demand multiplier must lie within 0.5..1.5')
    if not result.get('solution'):
        raise ValueError('No feasible saved construction/operations')
    if mode not in ('coordinated','experiment'):
        raise ValueError('Unknown flow mode')
    if mode=='coordinated' and (multiplier!=1 or closed or not pv_on or not ess_on):
        raise ValueError('Changed parameters require experiment mode')
    vals,sites,states,timeline,used,caps,fcap=initialise(case,result,nid)
    if closed and closed not in sites:
        raise ValueError('Unknown site')
    requests={r['id']:r for r in case['requests'] if r['node']==nid}
    arcs={a['id']:a for a in case['arcs'] if a['node']==nid}
    ks={k['id']:k for k in case['charger_types']}
    outcomes={rid:{'demand':r['count']*multiplier,'served':0.,'unserved':0.,'output_kwh':0.} for rid,r in requests.items()}
    flows=[]; sessions=[]
    bus=_bus(case,result,nid,timeline,used,closed)
    if mode=='coordinated':
        for entry in result['solution']['assignments']:
            if entry['arc'] not in arcs:
                continue
            a=arcs[entry['arc']]; r=requests[a['request']]; amount=entry['count']; k=ks[a['k']]
            for shift in (-WEEK,0,WEEK):
                start=a['start']*30+shift; end=a['actual_charge_end']*60+shift; release=a['release']*30+shift
                if release>0 and start<HORIZON:
                    apply_action(timeline,used,a['site'],a['k'],start,end,release,amount,k['power'],k['eta'])
                    deposit(timeline[a['site']]['waiting'],a['site_arrival']*30+shift,start,amount)
            arrival=r['arr']*30+a['distance_minutes']
            timeline[a['site']]['arrivals'][min(HORIZON-1,int(arrival))]+=amount
            end=a['actual_charge_end']*60
            timeline[a['site']]['completed'][min(HORIZON-1,int(math.ceil(end)))]+=amount
            timeline[a['site']]['completed_kwh'][min(HORIZON-1,int(math.ceil(end)))]+=amount*r['e']
            outcomes[r['id']]['served']+=amount; outcomes[r['id']]['output_kwh']+=amount*r['e']
            flows.append({'request':r['id'],'origin':r['zone'],'site':a['site'],'start':r['arr']*30,
                 'end':arrival,'amount':amount,'route':f"{r['zone']}:{a['site']}"})
            sessions.append({'request':r['id'],'site':a['site'],'k':a['k'],'start':a['start']*30,
                 'end':end,'release':a['release']*30,'amount':amount,'arrival':arrival})
        saved={(e['site'],e['h']):e for e in result['solution']['energy'] if e['node']==nid}
        for sid in sites:
            for minute in range(HORIZON):
                row=saved.get((sid,(minute//30)%336),{})
                for target,key in [('pv','pv'),('charge','c'),('discharge','d')]:
                    timeline[sid][target][minute]=row.get(key,0.)
                timeline[sid]['soc'][minute]=row.get('soc',0.)+(row.get('soc_next',0.)-row.get('soc',0.))*(minute%30)/30
            timeline[sid]['grid']=timeline[sid]['ev']+timeline[sid]['charge']-timeline[sid]['discharge']-timeline[sid]['pv']
    else:
        # Carry only already-running public sessions from the unchanged starting
        # state. They are not counted as this week's newly generated demand.
        for entry in result['solution']['assignments']:
            if entry['arc'] not in arcs:
                continue
            a=arcs[entry['arc']]
            if a['release']*30<=WEEK:
                continue
            k=ks[a['k']]
            apply_action(timeline,used,a['site'],a['k'],a['start']*30-WEEK,
                a['actual_charge_end']*60-WEEK,a['release']*30-WEEK,entry['count'],k['power'],k['eta'])
        arrival_events=defaultdict(list)
        for rid,r in requests.items():
            destinations=[]
            for sid,s in sites.items():
                route=scene['routes'][f"{r['zone']}:{sid}"]
                if sid==closed or not states[sid]['grid_ready'] or route['minutes']>r['max_minutes']:
                    continue
                if not np.any(caps[sid,'fast']+caps[sid,'slow']>0):
                    continue
                destinations.append((sid,route['minutes']))
            if not destinations:
                continue
            weights=np.exp(-.15*(np.array([p[1] for p in destinations])-min(p[1] for p in destinations)))
            weights/=weights.sum()
            for (sid,travel),share in zip(destinations,weights):
                amount=float(outcomes[rid]['demand']*share); arrival=r['arr']*30+travel
                event={'request':rid,'site':sid,'arrival':arrival,'remaining':amount,
                       'expiry':min(r['dep']*30,arrival+r['wait_slots']*30)}
                arrival_events[int(math.ceil(arrival))].append(event)
                flows.append({'request':rid,'origin':r['zone'],'site':sid,'start':r['arr']*30,
                    'end':arrival,'amount':amount,'route':f"{r['zone']}:{sid}"})
        waiting={sid:[] for sid in sites}
        for minute in range(HORIZON):
            if cancel is not None and minute%60==0 and cancel.is_set():
                raise InterruptedError('Experiment cancelled')
            for batch in arrival_events.get(minute,[]):
                sid=batch['site']; amount=batch['remaining']
                timeline[sid]['arrivals'][minute]+=amount
                space=max(0.,sites[sid]['queue_space']-sum(b['remaining'] for b in waiting[sid]))
                batch['remaining']=min(amount,space)
                if batch['remaining']>1e-9:
                    waiting[sid].append(batch)
            # Deterministic rotation prevents the same station always receiving
            # first access to a shared feeder. This is an explicit operating rule.
            order=list(sites); offset=minute%len(order); order=order[offset:]+order[:offset]
            for sid in order:
                s=sites[sid]
                for batch in list(waiting[sid]):
                    rid=batch['request']; r=requests[rid]
                    if minute>batch['expiry']+1e-9:
                        waiting[sid].remove(batch); continue
                    for kid in (('fast',) if r['g']!='private' else ('slow','fast')):
                        k=ks[kid]; end=minute+r['e']/k['power']*60
                        if end>r['dep']*30+1e-8:
                            continue
                        release=r['dep']*30 if r['g']=='private' else end
                        lo,hi=_span(minute,release); a,b=_span(minute,end)
                        if hi<=lo or b<=a:
                            continue
                        amount=min(batch['remaining'],float(np.min(caps[sid,kid][lo:hi]-used[sid,kid][lo:hi])))
                        pin=k['power']/k['eta']
                        amount=min(amount,float(np.min((min(states[sid]['grid_capacity'],s['cabinet_kw'])-timeline[sid]['peak'][a:b])/pin)))
                        feeder=next(f for f in case['feeders'] if f['id']==s['feeder'])
                        others=sum(timeline[j]['peak'][a:b] for j in sites if sites[j]['feeder']==s['feeder'])
                        background=np.array([feeder['background'][(h//30)%336] for h in range(a,b)])
                        amount=max(0.,min(amount,float(np.min((fcap[s['feeder']]-background-others)/pin))))
                        if amount<1e-8:
                            continue
                        apply_action(timeline,used,sid,kid,minute,end,release,amount,k['power'],k['eta'])
                        batch['remaining']-=amount; outcomes[rid]['served']+=amount; outcomes[rid]['output_kwh']+=amount*r['e']
                        completion=min(HORIZON-1,int(math.ceil(end)))
                        timeline[sid]['completed'][completion]+=amount
                        timeline[sid]['completed_kwh'][completion]+=amount*r['e']
                        sessions.append({'request':rid,'site':sid,'k':kid,'start':minute,'end':end,
                                         'release':release,'amount':amount,'arrival':batch['arrival']})
                        if batch['remaining']<1e-8:
                            break
                    if batch['remaining']<1e-8:
                        waiting[sid].remove(batch)
                timeline[sid]['waiting'][minute]=sum(b['remaining'] for b in waiting[sid])
        for sid,s in sites.items():
            # Start with the saved plan's initial energy; do not reset at midnight.
            energy=next((e['soc'] for e in result['solution']['energy'] if e['node']==nid and e['site']==sid and e['h']==0),0.) if ess_on else 0.
            capacity=states[sid]['ess']*s['ess_unit_kwh'] if ess_on else 0.
            pmax=states[sid]['ess']*s['ess_unit_kw'] if ess_on else 0.
            for minute in range(HORIZON):
                load=timeline[sid]['ev'][minute]
                solar=s['pv_profile'][(minute//30)%336]*states[sid]['pv']*s['pv_unit_kw'] if pv_on else 0.
                charge=min(pmax,max(0.,solar-load),max(0.,capacity-energy)*60/s['ess_eta_c'])
                discharge=0. if charge>1e-9 else min(pmax,max(0.,load-solar-.25*states[sid]['grid_capacity']),max(0.,energy)*60*s['ess_eta_d'])
                used_pv=min(solar,max(0.,load+charge-discharge))
                timeline[sid]['soc'][minute]=energy
                energy+=s['ess_eta_c']*charge/60-discharge/60/s['ess_eta_d']
                timeline[sid]['pv'][minute]=used_pv; timeline[sid]['charge'][minute]=charge; timeline[sid]['discharge'][minute]=discharge
                timeline[sid]['grid'][minute]=load+charge-discharge-used_pv
            timeline[sid]['end_soc_kwh']=energy
    for rid,o in outcomes.items():
        o['unserved']=max(0.,o['demand']-o['served'])
    demand=sum(o['demand'] for o in outcomes.values()); served=sum(o['served'] for o in outcomes.values())
    energy_req=sum(outcomes[rid]['demand']*r['e'] for rid,r in requests.items())
    energy_served=sum(o['output_kwh'] for o in outcomes.values())
    zone_stats={str(z['id']):{'demand':0.,'served':0.,'arrivals':[0.]*336,
        'demand_kwh':[0.]*336,'unserved_requests':[0.]*336,'unserved_kwh':[0.]*336,
        'served_requests':[0.]*336,'destinations':{}} for z in scene['zones']}
    for rid,r in requests.items():
        z=zone_stats[str(r['zone'])]; z['demand']+=outcomes[rid]['demand']; z['served']+=outcomes[rid]['served']
        h=int(r['arr'])%336
        z['arrivals'][h]+=outcomes[rid]['demand']
        z['demand_kwh'][h]+=outcomes[rid]['demand']*r['e']
        z['served_requests'][h]+=outcomes[rid]['served']
        z['unserved_requests'][h]+=outcomes[rid]['unserved']
        z['unserved_kwh'][h]+=outcomes[rid]['unserved']*r['e']
    for session in sessions:
        z=zone_stats[str(requests[session['request']]['zone'])]
        z['destinations'][session['site']]=z['destinations'].get(session['site'],0.)+session['amount']
    cross=defaultdict(float)
    for s in sessions:
        r=requests[s['request']]
        a=int(case['regions'].get(str(r['zone']),case['regions'].get(r['zone'])))
        z=sites[s['site']]['zone']; b=int(case['regions'].get(str(z),case['regions'].get(z)))
        cross[a,b]+=s['amount']
    violations=[]
    for (sid,k),occupied in used.items():
        residual=float(np.max(occupied-caps[sid,k]))
        if residual>1e-5: violations.append({'kind':'gun_capacity','site':sid,'type':k,'residual':residual})
    for sid,s in sites.items():
        residual=float(np.max(timeline[sid]['grid'][:WEEK]-states[sid]['grid_capacity']))
        if residual>1e-4: violations.append({'kind':'grid_capacity','site':sid,'residual':residual})
        if np.min(timeline[sid]['grid'][:WEEK]) < -1e-4: violations.append({'kind':'grid_export','site':sid})
        if np.max(timeline[sid]['waiting'])>s['queue_space']+1e-5: violations.append({'kind':'queue_space','site':sid})
    feeder_series={}
    for f in case['feeders']:
        loads=sum(timeline[sid]['grid'][:WEEK] for sid in sites if sites[sid]['feeder']==f['id'])+np.repeat(f['background'],30)
        peak=float(loads.max()); feeder_series[f['id']]={'capacity_kw':fcap[f['id']],'load_kw':loads.reshape(336,30).mean(axis=1).tolist(),'peak_kw':peak}
        if peak>fcap[f['id']]+1e-4: violations.append({'kind':'feeder_capacity','feeder':f['id'],'residual':peak-fcap[f['id']]})
    serial={}
    for sid,series in timeline.items():
        s=sites[sid]; state=states[sid]
        pending=sum(state['ordered'].values())-sum(state['guns'].values())
        serial[sid]={'assets':state,'owner':s['owner'],'construction_state':
             ('扩建中' if s['owner']!='N' else '建设中') if pending>1e-6 else
             ('既有站' if s['owner']!='N' else '已投运新站') if state['grid_ready'] else '候选未建'}
        for key,array in series.items():
            if not isinstance(array,np.ndarray):
                serial[sid][key]=array; continue
            # Half-hour sample time is shared by all scene objects. Rates are
            # means; amounts are sums; SOC is the interval's beginning state.
            matrix=array[:WEEK].reshape(336,30)
            serial[sid][key]=(matrix.sum(axis=1) if key in ('completed','completed_kwh','arrivals') else
                             matrix[:,0] if key=='soc' else matrix.max(axis=1) if key=='peak' else matrix.mean(axis=1)).tolist()
        serial[sid]['import_kwh']=float(np.sum(series['grid'][:WEEK])/60)
        serial[sid]['pv_kwh']=float(np.sum(series['pv'][:WEEK])/60)
    data={'schema_version':2,'plan':result.get('plan_id','legacy'),'node':nid,'mode':mode,
          'temporal_profile':case.get('temporal_profile',{}),
          'heatmap_measurement':'requests by origin and occurrence hour; unserved is the final outcome of that request cohort, not an instantaneous queue',
          'parameters':{'multiplier':multiplier,'closed':closed,'pv_on':pv_on,'ess_on':ess_on},
          'summary':{'demand':demand,'served':served,'unserved':demand-served,
             'request_service_rate':served/demand if demand else None,'requested_kwh':energy_req,
             'served_kwh':energy_served,'energy_service_rate':energy_served/energy_req if energy_req else None},
          'by_request':outcomes,'zones':zone_stats,'cross_region':[[a,b,v] for (a,b),v in sorted(cross.items())],
          'sites':serial,'feeders':feeder_series,'bus':bus,'flows':flows,'sessions':sessions,
          'checks':{'passed':not violations,'violations':violations},'seconds':time.perf_counter()-started,
          'scope':'true geographic scene, synthetic operating parameters; no observed vehicle trajectories',
          'flow_policy':'coordinated saved schedule' if mode=='coordinated' else
              'continuous travel-weighted shares + FIFO; conservative admission without future ESS support',
          'measurement':'requests originating this week followed through their departure; site energy is calendar-week energy',
          'initialisation':'same saved public carry-in and saved initial battery state; no daily resets'}
    return data


if __name__=='__main__':
    case,scene=read(OUT/'case.json'),read(OUT/'scene.json')
    for pid in ('existing','joint','energy'):
        plan=read(OUT/f'plan_{pid}.json')
        if not plan.get('solution'):
            continue
        for node in case['nodes']:
            replay=run(case,plan,scene,node['id'])
            save(OUT/f"replay_{pid}_{node['id']}.json",replay)
            print(pid,node['id'],replay['summary']['request_service_rate'],replay['seconds'],replay['checks'],flush=True)
