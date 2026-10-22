"""Audit the cinematic against numerical sources and native Slate/world captures."""
import argparse, hashlib, json, math, struct
from pathlib import Path
import numpy as np
from verify_ue_native import read, power

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[1]

def data(runtime):
    story=read(runtime/'five_step_story.json');chain=read(runtime/'planning_chain.json')
    for name,sha in story['input_sha256'].items():
        assert hashlib.sha256((runtime/name).read_bytes()).hexdigest()==sha,name
    matrix=ROOT/'docs/moscow-charging-plan/04_计算结果/MOS_travel_matrix.npz'
    assert hashlib.sha256(matrix.read_bytes()).hexdigest()==story['matrix_sha256']
    with np.load(matrix,allow_pickle=False) as z:times=z['T']
    cells,sites,candidates=chain['cells'],chain['stations'],chain['candidates']
    source,hero=story['source_cell'],story['hero_station'];site=sites[hero]
    assert cells[source]['id']==627 and site['id']=='s146' and (site['units'],site['ports'])==(5,10)
    expected={j for j,c in enumerate(candidates) if c['screened'] and times[source,j]<=18}
    assert story['candidate_eligible_count']==len(expected)
    assert len(set(story['candidate_choices']))==8 and set(story['candidate_choices'])<=expected
    for j,t in zip(story['candidate_choices'],story['candidate_times']):assert abs(times[source,j]-t)<1e-8
    edges=chain['allocation'];assert story['source_edges']==[i for i,e in enumerate(edges) if e[0]==source]
    assert {sites[edges[i][1]]['candidate'] for i in story['source_edges']}<=set(story['candidate_choices'])
    assert abs(sum(edges[i][2] for i in story['source_edges'])-cells[source]['allocated_kwh'])<1e-6
    assert story['hero_edges']==[i for i,e in enumerate(edges) if e[1]==hero]
    assert len(story['hero_edges'])==19 and abs(sum(edges[i][2] for i in story['hero_edges'])-1350)<1e-6
    assert {cells[edges[i][0]]['region'] for i in story['hero_edges']}=={0,2}
    for i in story['focus_edges']:
        a,b,energy,t=edges[i];j=sites[b]['candidate']
        assert candidates[j]['screened'] and abs(t-times[a,j])<1e-6 and t<=18 and energy>0
    replay=read(runtime/'replay_peak_fixed_root.json');rows=replay['station_pack']['stations'][site['id']]['vehicles']
    op=story['operation'];car=next(v for v in rows if v['id']==op['vehicle'])
    raw=read(HERE/'results/peak_fixed.json');vehicle=next(v for v in raw['vehicles'] if v['id']==op['vehicle'])
    assert vehicle['origin']=='627' and vehicle['site']==site['uid'] and car['bay_id']==op['bay']
    assert car['wait_min']>4 and car['segments']==op['segments']
    p1=next(v for v in rows if v['id']=='V03838');p2=next(v for v in rows if v['id']=='V03873')
    assert p1['bay_id'].endswith('_u5_p1') and p2['bay_id'].endswith('_u5_p2')
    assert power(p1,1140)==power(p2,1140)==75
    return story,chain,replay

def captures(folder,w,h,log,story,chain,replay):
    cues={0:[3,15,25],1:[9,23,35],2:[12,28,40],3:[12,23,35,43,50,55,60],4:[6,14,21,28,38,44,49,53,60]}
    frames={};records=[]
    for run,step in [(0,0),(1,1),(2,2),(3,3),(4,4),(6,3),(7,0)]:
        for cue,seconds in enumerate(cues[step]):
            name=f'five-{run}-{step}-{cue:02d}';p=folder/(name+'.json');v=read(p);frames[name]=v
            blob=p.with_suffix('.png').read_bytes();assert blob[:8]==b'\x89PNG\r\n\x1a\n' and struct.unpack('>II',blob[16:24])==(w,h)
            assert v['build_id']=='moscow-five-20261022'
            f=v['five'];assert f['step']==step and abs(f['seconds']-seconds)<.002
            assert f['source_taz']==627 and f['station']=='s146' and f['units']==5 and f['ports']==10
            assert not v['planning']['view'] and not v['playing']
            layout=v['layout'];assert layout['variant']=='five-button-cinematic'
            assert layout['interactive_count']==5 and layout['sliders']==layout['panels']==layout['narration']==0
            controls=layout['controls'];assert len(controls)==5 and len({c['key'] for c in controls})==5
            assert all(c['width']>90 and c['height']>35 and c['top']>h*.85 for c in controls)
            assert all(controls[i]['left']+controls[i]['width']<=controls[i+1]['left']+1 for i in range(4))
            assert v['ui_click']['dispatched'] and v['ui_click']['key']==f'five:{step}' and v['last_action']==f'five:{step}'
            assert v['city_context']['roads_visible'] and v['city_context']['buildings_visible']
            if step<3:assert f['particles_count']==0 and not v['station_interior']
            if step==2:assert f['links_count']>=200 and f['markers_count']>100
            if step==3 and seconds<=35:assert f['particles_count']>=5 and f['links_count']>0
            if step==3 and seconds>=50:
                expected=min(5,math.floor((seconds-49)/1.8)+1);s=f['equipment_scene']
                assert s['cabinet_bodies']==s['equipment_groups']==5 and s['ports']==10
                assert s['visible_bodies']==f['visible_equipment']==expected
                assert v['station_interior'] and v['station_placement']['embedded']
            if step==4:
                t=v['minute'];rows=replay['station_pack']['stations']['s146']['vehicles']
                for sid,station in replay['station_pack']['stations'].items():
                    assert abs(v['stations'][sid]['ev']-sum(power(row,t) for row in station['vehicles']))<.05,(name,sid)
                assert v['station_interior'] and f['equipment_scene']['visible_bodies']==5
                screens={r['id']:r for r in f['equipment_scene']['screens']}
                for row in rows:
                    if row['start_min']<=t<row['end_min']:
                        screen=screens[row['bay_id']];assert screen['cable_visible']
                        assert f'{power(row,t):.0f} kW' in screen['screen'],(name,row['bay_id'],screen)
                if seconds==38:
                    assert '75 kW' in screens['s146_u5_p1']['screen'] and '75 kW' in screens['s146_u5_p2']['screen']
            records.append({'view':name,'seconds':seconds,'distance_cm':v['camera']['rendered_distance_cm'],'particles':f['particles_count'],'minute':v['minute']})
    # The same source flow really moves between native world snapshots.
    a=frames['five-3-3-00']['five']['particles_samples'];b=frames['five-3-3-01']['five']['particles_samples']
    assert a!=b
    assert abs(frames['five-3-3-03']['five']['hero_gathered_kwh']-1350)<1e-6
    assert frames['five-3-3-00']['five']['hero_gathered_kwh']<frames['five-3-3-02']['five']['hero_gathered_kwh']<1350
    assert frames['five-0-0-02']['camera']['rendered_distance_cm']>frames['five-2-2-02']['camera']['rendered_distance_cm']*2
    assert frames['five-3-3-02']['camera']['rendered_distance_cm']>frames['five-3-3-06']['camera']['rendered_distance_cm']*50
    assert frames['five-4-4-04']['camera']['rendered_distance_cm']<1200
    assert frames['five-4-4-08']['camera']['rendered_distance_cm']>100000
    hold=read(folder/'five-hold.json');end=frames['five-4-4-08']
    assert hold['five']['seconds']==end['five']['seconds']==60 and not hold['five']['running']
    assert hold['camera']==end['camera'] and hold['minute']==end['minute']
    # Replaying from the later stage must reproduce the same absolute cue state.
    for i in range(7):
        a,b=frames[f'five-3-3-{i:02d}'],frames[f'five-6-3-{i:02d}']
        for key in ('particles_count','links_count','markers_count','particles_samples'):
            assert a['five'][key]==b['five'][key],('replay drift',key,i)
    text=log.read_text('utf-8',errors='replace');assert 'Five native QA complete' in text
    for bad in ('Fatal error','Assertion failed','Five-step story data missing'):assert bad not in text
    return records

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('runtime',type=Path);p.add_argument('--captures',type=Path);p.add_argument('--log',type=Path);p.add_argument('--width',type=int,default=1280);p.add_argument('--height',type=int,default=720);p.add_argument('--report',type=Path,required=True);a=p.parse_args()
    story,chain,replay=data(a.runtime);report={'data':'passed','scope':story['scope']}
    if a.captures:report['native_views']=captures(a.captures,a.width,a.height,a.log,story,chain,replay)
    a.report.write_text(json.dumps(report,ensure_ascii=False,indent=2),'utf-8');print('Five-step acceptance passed; native views:',len(report.get('native_views',[])))
