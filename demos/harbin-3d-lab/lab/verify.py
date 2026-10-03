"""Independent action/result validation and recorded interactive experiments."""
import copy
import math
import time
import numpy as np
import networkx as nx
from shapely.geometry import Polygon,Point
from .common import OUT,read,save
from .flow import run
from .kernel.validation import audit
from .kernel.simulation import radial_power_flow


def check_result(case,plan,result):
    """Recompute totals from actions; do not trust UI or summary values."""
    errors=[]
    def check(name,actual,expected,tol=1e-5):
        if not math.isfinite(actual) or abs(actual-expected)>tol*max(1.,abs(expected)):
            errors.append({'check':name,'actual':actual,'expected':expected})
    requests={r['id']:r for r in case['requests'] if r['node']==result['node']}
    served={rid:0. for rid in requests}
    e=0.
    for action in result['sessions']:
        served[action['request']]+=action['amount']; r=requests[action['request']]
        power=next(k['power'] for k in case['charger_types'] if k['id']==action['k'])
        check('session_output_kwh',(action['end']-action['start'])/60*power,r['e'])
        if action['release']+1e-6<action['end']: errors.append({'check':'release_before_complete'})
        if r['g']=='private': check('parking_release',action['release'],r['dep']*30)
        e+=action['amount']*r['e']
    for rid,o in result['by_request'].items():
        check('served_actions',o['served'],served[rid]); check('request_conservation',o['demand'],o['served']+o['unserved'])
    check('summary_service',result['summary']['served'],sum(served.values()))
    check('cross_region_total',sum(v for _,_,v in result['cross_region']),sum(served.values()))
    check('output_energy_total',result['summary']['served_kwh'],e)
    for sid,row in result['sites'].items():
        s=next(s for s in case['sites'] if s['id']==sid)
        power=np.array(row['ev'])+np.array(row['charge'])-np.array(row['discharge'])-np.array(row['pv'])
        check('power_balance',float(np.max(np.abs(power-np.array(row['grid'])))),0.)
        check('import_kwh',row['import_kwh'],sum(row['grid'])*.5)
        charge=np.array(row['charge']); discharge=np.array(row['discharge']); soc=np.array(row['soc'])
        check('soc_transition',float(np.max(np.abs(soc[1:]-soc[:-1]-.5*(s['ess_eta_c']*charge[:-1]-discharge[:-1]/s['ess_eta_d'])))),0.)
        if np.min(soc)<-1e-5 or np.max(soc)>row['assets']['ess']*s['ess_unit_kwh']+1e-5:
            errors.append({'check':'ess_bound','site':sid})
        if not row['assets']['grid_ready'] and max(row['ev'])>1e-5: errors.append({'check':'commissioning','site':sid})
        if not result['parameters']['pv_on']: check('pv_off',sum(row['pv']),0.)
        if not result['parameters']['ess_on']: check('ess_off',sum(row['charge'])+sum(row['discharge']),0.)
    if result['mode']=='coordinated':
        arc={a['id']:a for a in case['arcs'] if a['node']==result['node']}
        expected=sum(a['count'] for a in plan['solution']['assignments'] if a['arc'] in arc)
        check('replay_matches_planning',result['summary']['served'],expected)
        check('bus_cycle',result['bus']['periodic_residual'],0.)
    errors+=result['checks']['violations']
    return {'passed':not errors,'errors':errors}


def main():
    case,scene=read(OUT/'case.json'),read(OUT/'scene.json')
    checks=[]; experiments=[]
    graph=nx.Graph(); graph.add_nodes_from(z['id'] for z in scene['zones']); graph.add_edges_from(scene['adjacency'])
    assert len(scene['zones'])==12 and len(scene['sites'])==6 and nx.is_connected(graph)
    for region in range(3):
        members=[z['id'] for z in scene['zones'] if z['region']==region]
        assert members and nx.is_connected(graph.subgraph(members))
    for a,z in enumerate(scene['zones']):
        assert abs(Polygon(z['polygon']).area-640000)<.1
        for zz in scene['zones'][a+1:]: assert Polygon(z['polygon']).intersection(Polygon(zz['polygon'])).area<.01
    for site in scene['sites']:
        assert Point(site['centre']).distance(Polygon(scene['zones'][site['zone']]['polygon']))<1
    for pid in ('existing','joint','energy'):
        plan=read(OUT/f'plan_{pid}.json'); check=audit(case,plan,plan['target'])
        checks.append({'name':f'{pid}/planning','passed':check['passed'],'errors':check.get('violations',[])})
        for node in case['nodes']:
            result=read(OUT/f"replay_{pid}_{node['id']}.json")
            checks.append({'name':f"{pid}/{node['id']}/replay",**check_result(case,plan,result)})
    plan=read(OUT/'plan_energy.json')
    scenarios=[('baseline',{}),('demand_half',{'multiplier':.5}),('demand_high',{'multiplier':1.5}),
        ('close_public',{'closed':'s1'}),('close_bus',{'closed':'s0'}),('pv_off',{'pv_on':False}),
        ('ess_off',{'ess_on':False}),('all_energy_off',{'pv_on':False,'ess_on':False})]
    for name,options in scenarios:
        result=run(case,plan,scene,nid='y28',mode='experiment',**options)
        check=check_result(case,plan,result)
        checks.append({'name':name,**check})
        # A single-year synthetic radial network at half-hour peak envelopes.
        # This is not a verified physical real-city topology or an instantaneous
        # voltage time series. The minute-level capacity audit remains separate.
        network=copy.deepcopy(case); network['nodes']=[next(n for n in case['nodes'] if n['id']=='y28')]
        for f in network['feeders']: f['thermal_kw']=result['feeders'][f['id']]['capacity_kw']
        pf=radial_power_flow(network,{('y28',s):np.array(v['peak'])+np.array(v['charge'])-np.array(v['discharge'])-np.array(v['pv']) for s,v in result['sites'].items()})
        result['network_check']=pf
        save(OUT/f'experiment_{name}.json',result)
        experiments.append({'id':name,'seconds':result['seconds'],'service_rate':result['summary']['request_service_rate'],
            'import_kwh':sum(s['import_kwh'] for s in result['sites'].values()),'bus_feasible':result['bus']['feasible'],
            'passed':check['passed'],'network_passed':pf['passed']})
        print(name,experiments[-1],check['errors'][:2],flush=True)
    # Positive/negative assertions establish that switches affect computation.
    lookup={v['id']:v for v in experiments}
    assert not lookup['close_bus']['bus_feasible']
    assert lookup['all_energy_off']['import_kwh']>=lookup['baseline']['import_kwh']-1e-5
    assert lookup['demand_high']['service_rate']<=lookup['demand_half']['service_rate']+1e-5
    energy=read(OUT/'replay_energy_y28.json')['sites']['s5']
    assert sum(energy['charge'])>0 and sum(energy['discharge'])>0 and sum(energy['pv'])>0
    payload={'checks':checks,'passed':all(c['passed'] for c in checks),'experiments':experiments,
             'synthetic':True,'ue_compile_tested':False,'ue_1080p_30fps_tested':False,'offline_30min_tested':False}
    save(OUT/'verification.json',payload)
    print('ALL_CHECKS',payload['passed'],flush=True)


if __name__=='__main__': main()
