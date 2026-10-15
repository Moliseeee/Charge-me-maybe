"""Use the existing UE placement validator for full-size Moscow display plots."""
import argparse
import importlib.util
import json
import math
from pathlib import Path
import sys


def main():
    p=argparse.ArgumentParser();p.add_argument('lab',type=Path);a=p.parse_args()
    spec=importlib.util.spec_from_file_location('placement',a.lab/'scripts/build_station_placements.py')
    m=importlib.util.module_from_spec(spec);sys.modules[spec.name]=m;spec.loader.exec_module(m)
    from shapely.geometry import LineString,Polygon
    from shapely.strtree import STRtree
    trees={}
    def search(source,angles,hx,hy,obstacles,maximum,parking):
        if id(obstacles) not in trees:
            objects=[Polygon(poly).buffer(.25) for _,poly,_ in obstacles.buildings]
            objects.extend(LineString([u,v]).buffer(radius,quad_segs=8) for _,u,v,radius,_ in obstacles.roads)
            trees[id(obstacles)]=STRtree(objects)
        tree=trees[id(obstacles)];tested=0
        for radius in range(0,int(maximum)+1,4):
            count=max(1,math.ceil(2*math.pi*radius/4))
            for i in range(count):
                t=2*math.pi*i/count;center=(source[0]+radius*math.cos(t),source[1]+radius*math.sin(t))
                for theta in angles:
                    tested+=1;poly=m.rectangle(center,theta,hx,hy)
                    if len(tree.query(Polygon(poly),predicate='intersects')):continue
                    # The inherited independent exact road-capsule and building
                    # validator is decisive, not the polygon-buffer shortcut.
                    if not obstacles.clear(poly):continue
                    return (center,theta),tested
        return None,tested
    m.search=search
    out=a.lab/'output';scene=json.loads((out/'scene.json').read_text('utf-8'))
    replay=json.loads((out/'replay_peak_fixed_root.json').read_text('utf-8'))
    result=m.build(scene,[(out/'replay_peak_fixed_root.json',replay['station_pack'])],1.,200.)
    result['constraints']['search']='4m radial and maximum 4m chord sampling; independently validated exact clear footprint'
    (out/'station_placements.json').write_text(json.dumps(result,ensure_ascii=False,separators=(',',':')),encoding='utf-8')
    print(result['verification'])


if __name__=='__main__':main()
