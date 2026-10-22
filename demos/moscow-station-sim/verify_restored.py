"""Native rollback acceptance: previous gathering view, restored inspector, unchanged station motion."""
from pathlib import Path
import argparse,json,math,struct
import numpy as np
from verify_explore import data
from verify_ue_native import read,power

CUES=[3,9.9,10.1,17,23.9,24.1,30,35,39.9,40.1,45,51,59,63,68,73,75.9,76.1,82,87,94,102,114,119.2,125,134,141,146.5,148,151.8]
NAMES=['需求热力','大区划分','可达候选','选址定容','站内运行']

def verify(runtime,captures,log,width,height):
    chain,offsets,replay,context=data(runtime)
    expected={i:[] for i in range(len(chain['grids']))}
    for i,s in enumerate(chain['stations']):expected[chain['candidates'][s['candidate']]['grid']].append(i)
    observed={};stages=set();hero_positions=[];continuity=[]
    for path in sorted(captures.glob('visual-*.json')):
        v=read(path);observed[path.stem]=v;f=v['visual'];layout=v['layout']
        assert v['build_id']=='moscow-restored-20261022'
        assert layout['variant'] in ('continuous-object-inspector','visual-with-restored-inspector') and layout['main_steps']==5 and layout['panels']==1
        assert any('正在发生什么' in t['text'] or '返回连续演示' in t['text'] for t in layout['rendered_text']), 'missing inspector'
        for t in layout['rendered_text']:
            assert t['x']>=0 and t['y']>=0 and t['x']+t.get('width',0)<=layout['design_width']+.5 and t['y']+t.get('height',0)<=layout['design_height']+.5, ('offscreen text',path.name,t)
        assert layout['map_right']==layout['design_width']-344 and layout['map_targets']>0
        if f['step']==3:assert layout['variant']=='continuous-object-inspector'
        png=path.with_suffix('.png').read_bytes();assert png[:8]==b'\x89PNG\r\n\x1a\n' and struct.unpack('>II',png[16:24])==(width,height)
        assert v['city_context']['roads_visible'] and v['city_context']['buildings_visible']
        for g in f['grids']:
            i=g['index'];assert g['stations']==expected[i]
            final=sum(chain['stations'][s]['units'] for s in expected[i])*.15/.9
            assert abs(g['final_mva']-final)<1e-7
            assert abs(g['allowed_mva']-chain['grids'][i]['allowed'])<1e-7
            assert -1e-8<=g['displayed_mva']<=final+1e-7
            assert g['displayed_mva']<=g['allowed_mva']+1e-7
        if v['station_interior']:
            motion=f['motion'];assert motion['enabled'] and motion['visible_text_components']==0
            rows={r['id']:r for r in replay['station_pack']['stations'][v['selected_site']]['vehicles']}
            ids=[c['id'] for c in motion['vehicles']];assert len(ids)==len(set(ids))
            for car in motion['vehicles']:
                assert all(math.isfinite(x) for x in car['local_cm']) and math.isfinite(car['yaw'])
                assert car['id'] in rows
                assert abs(car['power_kw']-power(rows[car['id']],v['minute']))<.05,(path.name,car['id'],car['power_kw'],v['minute'],motion['minute'])
                assert -.0001<=car['soc']<=1.0001
                if car['id']=='V03838':
                    stages.add(car['stage']);hero_positions.append((path.stem,car['stage'],car['local_cm']))
            audit=motion['continuity_audit'];assert audit['event_seam_probes']>0
            assert abs(motion['minute']-v['minute'])<.001,('stale model clock',path.name,motion['minute'],v['minute'])
            assert audit['hero_displacement_over_0_12sec_cm']<15,audit
            assert audit['hero_yaw_over_0_12sec_deg']<2,audit
            continuity.append(audit)
            assert abs(v['stations'][v['selected_site']]['ev']-sum(power(r,v['minute']) for r in rows.values()))<.05
    assert len(observed)==43,('missing native views',len(observed))
    for i,t in enumerate(CUES):
        v=observed[f'visual-story-{i:02d}'];bounds=[0,10,24,40,76];step=max(j for j,b in enumerate(bounds) if b<=t)
        assert v['visual']['step']==step and abs(v['visual']['seconds']-(t-bounds[step]))<.02
    for a,b in [(1,2),(4,5),(8,9),(16,17)]:
        x,y=[observed[f'visual-story-{i:02d}']['camera'] for i in (a,b)]
        assert abs(math.log(x['rendered_distance_cm']/y['rendered_distance_cm']))<.06,('camera cut',a,b)
        assert np.linalg.norm(np.array(x['rendered_focus_cm'])-y['rendered_focus_cm'])<x['rendered_distance_cm']*.06
    assert observed['visual-story-10']['explore']['flow_edges']==2
    assert observed['visual-story-11']['explore']['flow_edges']>2
    assert abs(observed['visual-story-13']['explore']['hero_gathered_kwh']-chain['stations'][146]['daily_allocated_kwh'])<.01
    gidx=chain['candidates'][chain['stations'][146]['candidate']]['grid']
    assert observed['visual-story-11']['visual']['grids'][gidx]['displayed_mva']<observed['visual-story-12']['visual']['grids'][gidx]['displayed_mva']
    assert abs(observed['visual-story-13']['visual']['grids'][gidx]['displayed_mva']-8*.15/.9)<1e-7
    assert observed['visual-story-16']['visual']['equipment_revealed']==5
    assert {'approach','queue-arrival','queue','parking','connecting','charging','complete-hold','disconnecting','departing'}<=stages,stages
    for name,kind in [('grid','grid'),('station','interior'),('charger','charger'),('second-port','charger'),('vehicle','vehicle'),('cell','cell'),('region','region'),('edge','edge')]:
        v=observed['visual-'+name];assert v['explore']['inspect'] and v['explore']['kind']==kind,(name,v['explore'])
        assert v['ui_click']['dispatched'],(name,v['ui_click'])
    assert observed['visual-charger']['explore']['object']=='s146_u5_p1'
    assert observed['visual-second-port']['explore']['object']=='s146_u5_p2'
    assert not observed['visual-resumed']['explore']['inspect'] and not observed['visual-resumed-flow']['explore']['inspect']
    assert observed['visual-other-station']['selected_site']=='s135' and observed['visual-other-station']['ui_click']['dispatched']
    assert observed['visual-main-after-inspect']['visual']['hero']==146 and observed['visual-main-after-inspect']['explore']['source']==626
    assert not observed['visual-main-after-inspect']['explore']['inspect']
    text=log.read_text('utf-8',errors='replace');assert 'Visual native QA complete' in text
    for bad in ['Visual QA click failed','Fatal error','Assertion failed','Interactive reach data missing']:assert bad not in text,bad
    return {'status':'passed','native_views':len(observed),'resolution':[width,height],'main_steps':5,'panels':1,'restored_step':'previous demand split, gathering, equipment reveal and approach camera','data_reach_edges':416652,'grid_nodes':len(chain['grids']),'grid_sharing':'matches archived candidate mapping and installed unit sums','hero_stages':sorted(stages),'hero_positions':hero_positions,'hero_max_event_seam_cm':max(x['hero_displacement_over_0_12sec_cm'] for x in continuity),'full_station_max_event_seam_cm':max(x['max_displacement_over_0_12sec_cm'] for x in continuity)}

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('runtime',type=Path);p.add_argument('--captures',type=Path,required=True);p.add_argument('--log',type=Path,required=True);p.add_argument('--width',type=int,default=1280);p.add_argument('--height',type=int,default=720);p.add_argument('--report',type=Path,required=True);a=p.parse_args()
    r=verify(a.runtime,a.captures,a.log,a.width,a.height);a.report.write_text(json.dumps(r,ensure_ascii=False,indent=2)+'\n','utf-8');print('Native visual acceptance passed:',r['native_views'],'views;',r['hero_stages'])
