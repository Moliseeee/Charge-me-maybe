"""Independent data, continuity, native object-picking and layout acceptance."""
from pathlib import Path
import argparse,hashlib,json,struct
import numpy as np
from PIL import Image
from verify_ue_native import read,power

HERE=Path(__file__).resolve().parent;ROOT=HERE.parents[1]
CUES=[3,9.9,10.1,17,21.9,22.1,28,33.9,34.1,38,43,49,54,57,59.9,60.1,66,74,84,94,99]
def data(runtime):
    blob=(runtime/'explore_reach.bin').read_bytes();assert blob[:8]==b'MOSRCH01'
    n,e=struct.unpack_from('<II',blob,8);offsets=np.frombuffer(blob,dtype='<u4',count=n+1,offset=16)
    records=np.frombuffer(blob,dtype=[('candidate','<u4'),('time','<f4')],offset=16+(n+1)*4)
    chain=read(runtime/'planning_chain.json');screened=np.array([c['screened'] for c in chain['candidates']])
    with np.load(ROOT/'docs/moscow-charging-plan/04_计算结果/MOS_travel_matrix.npz',allow_pickle=False) as z:t=z['T']
    assert n==2503 and e==416652 and len(records)==e and offsets[-1]==e
    for i in range(n):
        r=records[offsets[i]:offsets[i+1]];expected=np.flatnonzero(screened&(t[i]<=18))
        assert np.array_equal(r['candidate'],expected)
        assert np.allclose(r['time'],t[i,expected],atol=1e-6,rtol=1e-7)
    context=read(runtime/'explore_context.json');raw=read(HERE/'results/peak_fixed.json')
    assert context['reach_sha256']==hashlib.sha256(blob).hexdigest()
    assert context['vehicle_origins']=={v['id']:int(v['origin']) for v in raw['vehicles']}
    return chain,offsets,read(runtime/'replay_peak_fixed_root.json'),context

def captures(folder,log,w,h,chain,offsets,replay,context):
    observed={};summary=[]
    for p in sorted(folder.glob('explore-*.json')):
        v=read(p);observed[p.stem]=v;f=v['explore'];layout=v['layout']
        b=p.with_suffix('.png').read_bytes();assert b[:8]==b'\x89PNG\r\n\x1a\n' and struct.unpack('>II',b[16:24])==(w,h)
        assert v['build_id']=='moscow-interactive-20261022' and f['continuous']
        assert layout['variant']=='continuous-object-inspector' and layout['main_steps']==5 and layout['panels']==1
        assert f['heat_vertices']>20000 and layout['map_targets']>0
        assert f['reachable']==int(offsets[f['source']+1]-offsets[f['source']])
        for t in layout['rendered_text']:
            assert t['x']>=0 and t['y']>=0
            assert t['x']+t['width']<=layout['design_width']-10,(p.name,'horizontal text overflow',t)
            assert t['y']+t['height']<=layout['design_height'],(p.name,'vertical text overflow',t)
        assert v['city_context']['roads_visible'] and v['city_context']['buildings_visible']
        if v['station_interior']:
            sid=v['selected_site'];station=replay['station_pack']['stations'][sid];t=v['minute']
            assert len(v['interior_bays'])==chain['stations'][int(sid[1:])]['ports']
            assert abs(v['stations'][sid]['ev']-sum(power(row,t) for row in station['vehicles']))<.05
            assert abs(v['interior_metrics'].get('power_kw',0)-v['stations'][sid]['ev'])<.05
            assert v['five']['equipment_scene']['cabinet_bodies']==chain['stations'][int(sid[1:])]['units']
        summary.append({'view':p.stem,'step':f['step'],'inspect':f['kind'],'source':f['source'],'reachable':f['reachable'],'station':v['selected_site']})
    for i,time in enumerate(CUES):
        v=observed[f'explore-story-{i:02d}'];f=v['explore'];bounds=[0,10,22,34,60]
        step=max(j for j,t in enumerate(bounds) if t<=time);assert f['step']==step and abs(f['seconds']-(time-bounds[step]))<.015
        assert not f['inspect'] and f['source']==626
    for a,b in [(1,2),(4,5),(7,8),(14,15)]:
        x,y=(observed[f'explore-story-{i:02d}']['camera'] for i in (a,b))
        assert abs(np.log(x['rendered_distance_cm']/y['rendered_distance_cm']))<.06,('camera cut',a,b)
        assert np.linalg.norm(np.array(x['rendered_focus_cm'])-np.array(y['rendered_focus_cm']))<x['rendered_distance_cm']*.06,('focus cut',a,b)
    # This check catches an invisible/black field even if its mesh exists.
    image=np.array(Image.open(folder/'explore-story-01.png').convert('RGB'))
    crop=image[int(h*.16):int(h*.84),:int(w*.72)].astype(float)
    warm=(crop[:,:,0]>crop[:,:,1]*1.15)&(crop[:,:,0]>70)
    assert warm.sum()>2000*w/1280,('demand field not visibly rendered',warm.sum())
    assert observed['explore-story-09']['explore']['flow_edges']>=2
    assert abs(observed['explore-story-11']['explore']['hero_gathered_kwh']-1350)<1e-5
    assert observed['explore-story-14']['five']['visible_equipment']==5
    for i in (12,13,14):
        v=observed[f'explore-story-{i:02d}']
        assert v['layout']['primary_value']=='1350',('capacity counter lost during zoom',i,v['layout'])
        assert int(v['layout']['secondary_value'])==v['five']['visible_equipment']
    assert observed['explore-story-15']['station_interior']
    assert observed['explore-live']['explore']['operation_clock']>observed['explore-story-20']['explore']['operation_clock']
    expected={'cell':'cell','region':'region','other-cell':'cell','unselected':'candidate','candidate':'candidate','other-station':'interior','charger':'charger','vehicle':'vehicle','edge':'edge'}
    for name,kind in expected.items():
        v=observed['explore-'+name];assert v['explore']['inspect'] and v['explore']['kind']==kind,(name,v['explore'])
        assert v['ui_click']['dispatched'],(name,v['ui_click'])
    assert observed['explore-cell']['ui_click']['surface']=='map'
    assert observed['explore-other-cell']['explore']['source']!=626
    assert observed['explore-unselected']['explore']['selected_station']==-1
    assert observed['explore-other-station']['selected_site']=='s135'
    assert observed['explore-other-station']['five']['equipment_scene']['cabinet_bodies']==1
    car=observed['explore-vehicle'];vid=car['explore']['object'];assert str(context['vehicle_origins'][vid]) in car['explore']['description']
    edge=observed['explore-edge'];e=chain['allocation'][edge['explore']['selected_edge']]
    assert str(chain['cells'][e[0]]['id']) in edge['explore']['description'] and chain['stations'][e[1]]['label'] in edge['explore']['description']
    assert not observed['explore-resumed']['explore']['inspect']
    for name in ('capacity','operation'):
        v=observed[f'explore-unallocated-{name}'];source=v['explore']['source']
        assert chain['cells'][source]['allocated_kwh']<1e-5
        # The legacy 'five' snapshot retains the last hidden interior actor's
        # mesh reveal count. The active inspector and station visibility are
        # the display contract for this mode, not that cached actor snapshot.
        assert not v['station_interior']
        assert v['explore']['flow_edges']==0
    assert observed['explore-unallocated-capacity']['layout']['primary_value']=='0'
    assert observed['explore-unallocated-capacity']['layout']['secondary_value']=='0'
    text=log.read_text('utf-8',errors='replace');assert 'Explore native QA complete' in text
    for bad in ('Explore QA click failed','Assertion failed','Fatal error','Interactive reach data missing','Interactive context missing'):assert bad not in text,bad
    return summary

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('runtime',type=Path);p.add_argument('--captures',type=Path);p.add_argument('--log',type=Path);p.add_argument('--width',type=int,default=1280);p.add_argument('--height',type=int,default=720);p.add_argument('--report',type=Path,required=True);a=p.parse_args()
    chain,offsets,replay,context=data(a.runtime);r={'data':'passed','reach_edges':416652,'vehicle_origin_records':len(context['vehicle_origins'])}
    if a.captures:r['native_views']=captures(a.captures,a.log,a.width,a.height,chain,offsets,replay,context)
    a.report.write_text(json.dumps(r,ensure_ascii=False,indent=2),'utf-8');print('Interactive acceptance passed; native views:',len(r.get('native_views',[])))
