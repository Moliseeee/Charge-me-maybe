"""Independently check input conservation, graph partitions and native replay."""
import argparse
from collections import defaultdict
import csv
import hashlib
import json
from pathlib import Path
import struct

from verify_ue_native import read


def validate_data(data,repo):
    inputs=repo/'data/moscow/模型输入'
    def rows(name):
        with (inputs/name).open(encoding='utf-8-sig',newline='') as f:return list(csv.DictReader(f))
    nodes=rows('MOS_taz_node.csv');ids={int(n['taz_id']) for n in nodes}
    cells={c['id']:c for c in data['cells']};assert len(cells)==len(data['cells'])==len(nodes) and cells.keys()==ids
    population={int(r['taz_id']):float(r['pop_300m_radius']) for r in rows('MOS_taz_population.csv')}
    total=sum(population.values());graph=defaultdict(set)
    edges=set()
    for e in rows('MOS_taz_link.csv'):
        a,b=int(e['from_taz_id']),int(e['to_taz_id']);graph[a].add(b);edges.add(tuple(sorted((a,b))))
    assert abs(sum(c['demand_kwh'] for c in cells.values())-data['total_kwh'])<1e-6
    for i,c in cells.items():assert abs(c['demand_kwh']-population[i]/total*data['total_kwh'])<1e-8
    cut_edges={tuple(sorted((c['a'],c['b']))) for c in data['cuts']}
    forest=defaultdict(set)
    for edge in data['tree_edges']:
        a,b=edge;assert tuple(sorted(edge)) in edges
        if tuple(sorted(edge)) not in cut_edges:forest[a].add(b);forest[b].add(a)
    regions=[]
    for r in data['regions']:
        members={i for i,c in cells.items() if c['region']==r['id']}
        assert len(members)==r['count']
        todo=[min(members)];seen=set(todo)
        for u in todo:
            for v in graph[u]&members:
                if v not in seen:todo.append(v);seen.add(v)
        assert seen==members
        todo=[min(members)];seen=set(todo)
        for u in todo:
            for v in forest[u]:
                if v not in seen:todo.append(v);seen.add(v)
        assert seen==members,'Cut forest does not reproduce membership'
        amount=sum(cells[i]['demand_kwh'] for i in members)
        assert abs(amount-r['demand_kwh'])<1e-6
        assert r['rings'] and all(len(ring)>=4 for ring in r['rings'])
        regions.append({'id':r['id'],'count':len(members),'demand_kwh':amount})
    for rel,digest in data['source_hashes'].items():assert hashlib.sha256((repo/rel).read_bytes()).hexdigest()==digest
    return regions


def validate_captures(folder,data,width,height,log):
    names=['heat','tree','membership','paused-a','paused-b','reverse','reverse-stop','selected','local-start','local-mid','local-done','all','en','operations','reenter']
    frames={};observations=[]
    for name in names:
        path=folder/f'planning-{name}.json';v=read(path);state=v['planning'];frames[name]=v
        assert state['heat_instances']==2503
        assert v['build_id'] in ('moscow-regions-20261022','moscow-chain-20261022')
        image=path.with_suffix('.png').read_bytes();assert image[:8]==bytes([137,80,78,71,13,10,26,10]) and struct.unpack('>II',image[16:24])==(width,height)
        if name=='operations':
            assert not state['view'] and len(v['stations'])==199
            assert v['ui_click']['key']=='planning:close' and v['ui_click']['dispatched']
            observations.append({'view':name,'operations_sites':199,'sha256':hashlib.sha256(image).hexdigest()})
            continue
        assert state['view']
        assert abs(state['total_kwh']-data['total_kwh'])<1e-6
        for r in state['regions']:
            source=data['regions'][r['id']];assert r['count']==source['count'] and abs(r['demand_kwh']-source['demand_kwh'])<.01
            expected_count=0;expected_amount=0
            for c in data['cells']:
                if c['region']!=r['id']:continue
                t=1 if state['local'] and c['region']!=state['selected'] else state['progress']
                reveal=max(0,min(1,((t-.38)/.42-c['rank']*.85)*8))
                if reveal>.999:expected_count+=1;expected_amount+=c['demand_kwh']
            assert r['revealed_count']==expected_count,(name,r['id'],'membership')
            assert abs(r['revealed_kwh']-expected_amount)<.03,(name,r['id'],'demand')
        by_id={c['id']:c for c in data['cells']}
        assert len(state['world_heat_samples'])>=10
        for sample in state['world_heat_samples']:
            c=by_id[sample['id']]
            t=1 if state['local'] and c['region']!=state['selected'] else state['progress']
            growth=max(0,min(1,t/.18));heat_height=8+growth*(40+220*c['heat'])
            assert sample['visible'] and abs(sample['scale_z']-heat_height)<.01
            assert abs(sample['z_cm']-(1000+heat_height*50))<.1
            assert abs(sample['scale_x']-330*(.2+.8*growth))<.02
        image=path.with_suffix('.png').read_bytes();assert image[:8]==b'\x89PNG\r\n\x1a\n' and struct.unpack('>II',image[16:24])==(width,height)
        observations.append({'view':name,'progress':state['progress'],'selected':state['selected'],'local':state['local'],'sha256':hashlib.sha256(image).hexdigest()})
    a,b=frames['paused-a']['planning'],frames['paused-b']['planning'];assert not a['running'] and a==b,'Pause drift'
    assert frames['reverse']['planning']['progress']<a['progress']
    assert not frames['reverse-stop']['planning']['running']
    selected=frames['selected'];assert selected['planning']['selected']==1 and selected['ui_click']['key']=='planning:map:1' and selected['ui_click']['dispatched']
    assert frames['local-start']['planning']['local'] and frames['local-start']['ui_click']['key']=='planning:local'
    for name in ('local-start','local-mid','local-done'):
        state=frames[name]['planning'];assert state['selected']==1 and state['local']
        for region in state['regions']:
            if region['id']!=1:assert region['revealed_count']==region['count']
    assert frames['local-mid']['planning']['regions'][1]['revealed_count']<data['regions'][1]['count']
    assert all(r['revealed_count']==r['count'] for r in frames['local-done']['planning']['regions'])
    assert not frames['all']['planning']['local'] and frames['all']['planning']['selected']==-1
    assert frames['en']['layout']['language']=='en'
    assert frames['reenter']['ui_click']['key']=='planning:open' and frames['reenter']['ui_click']['dispatched']
    text=log.read_text('utf-8',errors='replace')
    for forbidden in ('Fatal error','Assertion failed','Array index out of bounds','Planning QA click failed'):
        assert forbidden not in text,forbidden
    assert 'Planning real Slate pointer: planning:seek handled=1' in text
    return observations


def main():
    p=argparse.ArgumentParser();p.add_argument('data',type=Path);p.add_argument('--captures',type=Path);p.add_argument('--log',type=Path);p.add_argument('--width',type=int,default=1280);p.add_argument('--height',type=int,default=720);p.add_argument('--report',type=Path,required=True);a=p.parse_args()
    repo=Path(__file__).resolve().parents[2];data=json.loads(a.data.read_text('utf-8'));regions=validate_data(data,repo)
    report={'passed':True,'regions':regions,'cells':len(data['cells']),'graph_connected_and_cut_trace_matches':True,'demand_conserved':True,'data_sha256':hashlib.sha256(a.data.read_bytes()).hexdigest()}
    if a.captures:report['native_views']=validate_captures(a.captures,data,a.width,a.height,a.log)
    a.report.parent.mkdir(parents=True,exist_ok=True);a.report.write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
    print('Planning verified:',len(regions),'regions;',len(report.get('native_views',[])),'native views')


if __name__=='__main__':main()
