"""Compare actual native UE screenshot/JSON captures with event input records."""
import argparse
import hashlib
import json
from pathlib import Path
import struct


def read(path):
    blob=Path(path).read_bytes()
    return json.loads(blob.decode('utf-16' if blob.startswith((b'\xff\xfe',b'\xfe\xff')) else 'utf-8-sig'))


def power(row,t):
    return sum(s[2] for s in row['segments'] if s[0]<=t<s[1])


def main():
    p=argparse.ArgumentParser();p.add_argument('captures',type=Path);p.add_argument('data',type=Path);p.add_argument('exe',type=Path);p.add_argument('--report',type=Path,required=True);p.add_argument('--width',type=int,default=1920);p.add_argument('--height',type=int,default=1080);p.add_argument('--build-id',default='moscow-energyfix-20261016');a=p.parse_args()
    names=['overview','station','charger','vehicle','rewind','balanced','outage','baseline','final']
    if (a.captures/'mos-glass-hover.json').exists():names+=['glass-hover','glass-playing','glass-seek']
    observations=[]
    for name in names:
        f=a.captures/('mos-'+name+'.json');v=read(f);t=v['minute']
        assert v['build_id']==a.build_id
        image=f.with_suffix('.png').read_bytes();assert image[:8]==b'\x89PNG\r\n\x1a\n'
        assert struct.unpack('>II',image[16:24])==(a.width,a.height)
        if a.build_id in ('moscow-perimeter-20261016','moscow-liquid-20261016','moscow-bilingual-20261016','moscow-energyfix-20261016'):
            layout=v['layout'];assert layout['layout_variant']=='permanent-perimeter'
            assert layout['surface_material']==('liquid-lens-custom' if a.build_id in ('moscow-liquid-20261016','moscow-bilingual-20261016','moscow-energyfix-20261016') else 'dark-frosted-glass')
            assert layout['directory_open'] and layout['inspector_visible']
            # All four permanent panels must leave a nonempty, unobscured map.
            left,top,right,bottom=layout['map'];assert right-left>=600 and bottom-top>=400
            assert layout['directory'][2]<left and layout['inspector'][0]>right
            assert layout['topbar'][3]<top and layout['player'][1]>bottom
            assert layout['player'][2]-layout['player'][0]>=layout['design_width']*.9
        result=read(a.data/f'replay_{v["plan"]}_root.json');assert len(v['stations'])==199
        for sid,station in result['station_pack']['stations'].items():
            expected=sum(power(row,t) for row in station['vehicles'])
            assert abs(v['stations'][sid]['ev']-expected)<.01,(name,sid,'power')
            waiting=sum(row['arrival_min']<=t<row['enter_min'] for row in station['vehicles'])
            assert v['stations'][sid]['waiting']==waiting,(name,sid,'waiting')
        if v['station_interior']:
            sid=v['selected_site'];rows=result['station_pack']['stations'][sid]['vehicles'];m=v['interior_metrics']
            assert abs(m.get('power_kw',0)-v['stations'][sid]['ev'])<.01
            assert m.get('waiting',0)==v['stations'][sid]['waiting']
            assert len(v['interior_bays'])==result['sites'][sid]['assets']['guns']['fast']
            assert v['city_context']['roads_visible'] and v['city_context']['buildings_visible']
            assert v['station_placement']['embedded']
        if name=='charger':assert v['interior_selection'].endswith('_u1_p1') and v['ui_click']['dispatched']
        if name=='vehicle':
            assert v['pick_evidence']['success'] and v['pick_evidence']['key'].startswith('interior:vehicle:')
            if a.build_id in ('moscow-perimeter-20261016','moscow-liquid-20261016','moscow-bilingual-20261016','moscow-energyfix-20261016'):assert v['ui_click']['dispatched'] and v['ui_click']['key'].startswith('model:interior:vehicle:')
        if name=='glass-hover':
            assert v['ui_hover']['dispatched'] and v['ui_hover']['key']=='play'
            assert any(c['key']=='play' and c.get('hovered') and c.get('glass_hover',0)>.8 for c in v['layout']['controls'])
        if name=='glass-playing':assert v['playing'] and v['ui_click']['dispatched'] and v['ui_click']['key']=='play'
        if name=='glass-seek':
            assert not v['playing'] and v['ui_drag']['dispatched']
            assert abs(v['minute']-.75*1799.99)<.1
        observations.append(dict(view=name,plan=v['plan'],minute=t,sites=199,screenshot_sha256=hashlib.sha256(image).hexdigest()))
    placement=read(a.data/'station_placements.json')
    assert not placement['verification']['blocked_sites']
    assert placement['verification']['placed_count']==199
    assert placement['verification']['all_placed_sites_independently_clear']
    report=dict(passed=True,dimensions=[a.width,a.height],views=observations,native_executable_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),all_station_power_and_queue_values_match_events=True,charger_real_slate_click=True,vehicle_model_ray_hit=True,placements=placement['verification'])
    a.report.parent.mkdir(parents=True,exist_ok=True);a.report.write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
    print('Native UE captures verified:',len(names),'views;',199,'station powers and queues per view; actual charger click / vehicle ray hit')


if __name__=='__main__':main()
