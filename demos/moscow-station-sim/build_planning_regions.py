"""Build a reproducible adjacency-constrained regionalisation for native UE5.

Five demand-balanced recursive tree partitions on the main component; every
other component is retained separately. This is a heuristic on a fixed MST,
not global optimal regionalisation and not the old latitude display bands.
"""
import argparse
from collections import deque
import csv
import hashlib
import json
import math
from pathlib import Path

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components, minimum_spanning_tree
from scipy.spatial import Voronoi
from shapely.geometry import Polygon, box
from shapely.ops import unary_union

ROOT=Path(__file__).resolve().parents[2]
INPUT=ROOT/'data/moscow/模型输入'


def rows(path):
    with path.open(encoding='utf-8-sig',newline='') as f:return list(csv.DictReader(f))


def build(destination):
    nodes=rows(INPUT/'MOS_taz_node.csv');links=rows(INPUT/'MOS_taz_link.csv')
    pop={int(r['taz_id']):float(r['pop_300m_radius']) for r in rows(INPUT/'MOS_taz_population.csv')}
    ids=[int(r['taz_id']) for r in nodes];lookup={v:i for i,v in enumerate(ids)}
    assert len(ids)==len(set(ids)) and set(ids)==set(pop)
    weights=np.array([pop[i] for i in ids]);assert np.isfinite(weights).all() and (weights>=0).all()
    params=json.loads((INPUT/'MOS_params.json').read_text('utf-8'))
    total=1000*sum(params['demand'][k] for k in ('private_MWh_d','taxi_MWh_d'))
    demand=weights/weights.sum()*total
    xy=np.array([[(float(n['x'])-37.6)*111320*math.cos(math.radians(55.75)),(float(n['y'])-55.75)*110574] for n in nodes])
    features=np.array([[math.log1p(demand[i]),math.log1p(float(n['total_length_m'])),float(n['avg_lanes'])] for i,n in enumerate(nodes)])
    scale=features.std(axis=0);scale[scale<1e-9]=1
    z=(features-features.mean(axis=0))/scale
    edges=sorted({tuple(sorted((lookup[int(r['from_taz_id'])],lookup[int(r['to_taz_id'])]))) for r in links})
    edge_weights=np.array([1e-6+float(np.linalg.norm(z[a]-z[b]))+.15*np.linalg.norm(xy[a]-xy[b])/1000 for a,b in edges])
    a=np.array([e[0] for e in edges]);b=np.array([e[1] for e in edges]);n=len(nodes)
    graph=coo_matrix((np.r_[edge_weights,edge_weights],(np.r_[a,b],np.r_[b,a])),shape=(n,n)).tocsr()
    count,component=connected_components(graph)
    comps=sorted([set(np.flatnonzero(component==k).tolist()) for k in range(count)],key=lambda p:(-len(p),min(p)))
    tree=minimum_spanning_tree(graph).tocoo();tree_edges=[(int(a),int(b)) for a,b in zip(tree.row,tree.col)]
    neighbours=[set() for _ in nodes]
    for a,b in tree_edges:neighbours[a].add(b);neighbours[b].add(a)
    parts=[comps[0]];cuts=[]
    while len(parts)<5:
        parts.sort(key=lambda p:(-sum(demand[i] for i in p),min(p)));part=parts.pop(0)
        root=min(part);parent={root:-1};order=[root]
        for u in order:
            for v in sorted(neighbours[u]&part):
                if v not in parent:parent[v]=u;order.append(v)
        sums={u:float(demand[u]) for u in part};sizes={u:1 for u in part}
        for u in reversed(order[1:]):sums[parent[u]]+=sums[u];sizes[parent[u]]+=sizes[u]
        amount=sum(demand[i] for i in part);choices=[]
        for u in order[1:]:
            if min(sizes[u],len(part)-sizes[u])<40:continue
            score=abs(sums[u]/max(amount,1e-9)-.5)+.08*abs(sizes[u]/len(part)-.5)
            choices.append((score,ids[u],u))
        assert choices,'No admissible connected split'
        _,_,cut=min(choices);other=parent[cut];sub=set();queue=[cut]
        for u in queue:
            sub.add(u)
            queue.extend(v for v in sorted(neighbours[u]&part) if parent.get(v)==u)
        cuts.append({'a':ids[cut],'b':ids[other],'left_kwh':sum(demand[i] for i in sub),'right_kwh':sum(demand[i] for i in part-sub)})
        parts.extend([sub,part-sub])
    parts.sort(key=lambda p:float(xy[list(p),0].mean()))
    parts.extend(comps[1:])
    membership={i:r for r,p in enumerate(parts) for i in p}
    # Voronoi faces are display footprints, not surveyed/admin/archived TAZ boundaries.
    envelope=box(-19000,-23000,19000,23000)
    # Add remote guard points so every original point has a finite face.
    points=np.vstack([xy,[[-100000,-100000],[-100000,100000],[100000,-100000],[100000,100000]]])
    vor=Voronoi(points);faces=[]
    for i in range(n):
        region=vor.regions[vor.point_region[i]];assert -1 not in region
        face=Polygon(vor.vertices[region]).intersection(envelope)
        assert not face.is_empty
        faces.append(face)
    ranks={};regions=[]
    actual_graph=[set() for _ in nodes]
    for a,b in edges:actual_graph[a].add(b);actual_graph[b].add(a)
    for r,part in enumerate(parts):
        seed=max(part,key=lambda i:(demand[i],-ids[i]));queue=[seed];visited={seed}
        for u in queue:
            for v in sorted(actual_graph[u]&part,key=lambda v:(-demand[v],ids[v])):
                if v not in visited:visited.add(v);queue.append(v)
        assert visited==part,'Region disconnected'
        for rank,i in enumerate(queue):ranks[i]=rank/max(1,len(queue)-1)
        shape=unary_union([faces[i] for i in part]);polys=list(shape.geoms) if shape.geom_type=='MultiPolygon' else [shape]
        rings=[]
        for poly in polys:
            rings.append([[round(x,2),round(y,2)] for x,y in poly.exterior.coords])
            rings.extend([[[round(x,2),round(y,2)] for x,y in ring.coords] for ring in poly.interiors])
        center=np.average(xy[list(part)],axis=0,weights=demand[list(part)]+1e-6)
        regions.append({'id':r,'name':f'大区 {chr(65+r)}','count':len(part),'demand_kwh':float(demand[list(part)].sum()),'centre':center.round(2).tolist(),'isolated_component':r>=5,'rings':rings})
    cells=[{'id':ids[i],'xy':xy[i].round(2).tolist(),'demand_kwh':float(demand[i]),'region':membership[i],'rank':ranks[i],'heat':float(math.log1p(demand[i])/math.log1p(demand.max()))} for i in range(n)]
    paths=[INPUT/f for f in ('MOS_taz_node.csv','MOS_taz_link.csv','MOS_taz_population.csv','MOS_params.json')]
    hashes={str(p.relative_to(ROOT)):hashlib.sha256(p.read_bytes()).hexdigest() for p in paths}
    result={'schema':'mos-planning-regions-1','total_kwh':total,'cells':cells,'regions':regions,'tree_edges':[[ids[a],ids[b]] for a,b in tree_edges],'cuts':cuts,
      'method':'standardised log demand + log road length + lanes; attribute MST; recursive balanced tree cuts',
      'component_sizes':[len(p) for p in comps],'source_hashes':hashes,
      'scope':'Heuristic connected partition; display Voronoi boundaries, not administrative boundaries. Demand uses population proxy for private/taxi. Membership reveal is explanatory BFS, not solver iteration.',
      'checks':{'complete':len(membership)==n,'unique':sum(map(len,parts))==n,'connected':True,'conservation_error_kwh':abs(sum(r['demand_kwh'] for r in regions)-total)}}
    assert result['checks']['conservation_error_kwh']<1e-7
    destination.parent.mkdir(parents=True,exist_ok=True);destination.write_text(json.dumps(result,ensure_ascii=False,separators=(',',':')),encoding='utf-8')
    print(json.dumps({'file':str(destination),'cells':n,'regions':[(r['count'],round(r['demand_kwh'],2)) for r in regions],'checks':result['checks']},ensure_ascii=False))
    return result


if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--output',type=Path,required=True);build(p.parse_args().output)
