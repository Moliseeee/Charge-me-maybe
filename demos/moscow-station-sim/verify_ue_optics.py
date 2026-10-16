"""Pixel checks of native captures: lensing on/off and actual hover feedback.

Run the same executable with -LabBackdropQA, then with -LabNoLensing added.
Requires Pillow/NumPy in the developer environment. Does not edit any image.
"""
import argparse
import hashlib
import json
from pathlib import Path

import numpy as np
from PIL import Image

from verify_ue_native import read


def averaged(folder, block):
    total=None;hashes=[];reference=None
    for index in range(8):
        path=folder/f'backdrop-{block}-{index:02d}.png';v=read(path.with_suffix('.json'))
        pose=[v['camera'][k] for k in ('rendered_distance_cm','rendered_focus_cm','rendered_yaw_deg','rendered_pitch_deg')]
        if reference is None:reference=pose
        assert pose==reference and v['minute']==1110 and not v['playing']
        image=np.asarray(Image.open(path).convert('RGB'),dtype=np.float32)
        total=image if total is None else total+image
        hashes.append(hashlib.sha256(path.read_bytes()).hexdigest())
    return total/8,v,reference,hashes


def masks(shape, layout):
    height,width=shape[:2];scale=width/layout['design_width']
    y,x=np.mgrid[:height,:width];x=x+.5;y=y+.5
    edge=np.zeros((height,width),bool);core=edge.copy()
    for name in ('topbar','directory','inspector','player'):
        left,top,right,bottom=np.asarray(layout[name])*scale
        radius=22*scale;half=np.array([(right-left)/2,(bottom-top)/2])
        qx=np.abs(x-(left+right)/2)-(half[0]-radius)
        qy=np.abs(y-(top+bottom)/2)-(half[1]-radius)
        signed=np.sqrt(np.maximum(qx,0)**2+np.maximum(qy,0)**2)+np.minimum(np.maximum(qx,qy),0)-radius
        edge|=(signed<-.8*scale)&(signed>-8*scale)
        core|=signed<-24*scale
    # Interactive controls may independently hover; isolate the large surfaces.
    for control in layout['controls']:
        left,top,right,bottom=np.asarray(control['rect'])*scale
        rect=(x>=left-3)&(x<=right+3)&(y>=top-3)&(y<=bottom+3)
        edge&=~rect;core&=~rect
    return edge,core


def main():
    p=argparse.ArgumentParser();p.add_argument('on',type=Path);p.add_argument('off',type=Path)
    p.add_argument('--exe',type=Path,required=True);p.add_argument('--interaction-dir',type=Path,required=True);p.add_argument('--report',type=Path,required=True);a=p.parse_args()
    observations=[]
    for block in range(3):
        on,v,pose,hashes_on=averaged(a.on,block);off,other,pose_off,hashes_off=averaged(a.off,block)
        assert pose==pose_off and on.shape==off.shape and v['build_id']==other['build_id']=='moscow-liquid-20261016'
        edge,core=masks(on.shape,v['layout']);delta=np.abs(on-off).max(axis=2)
        values=dict(distance_km=pose[0]/100000,edge_mean_rgb_delta=float(delta[edge].mean()),core_mean_rgb_delta=float(delta[core].mean()),
                    edge_changed_fraction=float((delta[edge]>1).mean()),on_sha256=hashes_on,off_sha256=hashes_off)
        observations.append(values)
    # The UV switch must measurably change background pixels near the lens rim.
    assert max(row['edge_mean_rgb_delta'] for row in observations)>.1,observations
    before=read(a.interaction_dir/'mos-final.json');hover=read(a.interaction_dir/'mos-glass-hover.json')
    assert before['minute']==hover['minute'] and hover['ui_hover']['dispatched'] and hover['ui_hover']['key']=='play'
    base=np.asarray(Image.open(a.interaction_dir/'mos-final.png').convert('RGB'),dtype=np.float32)
    active=np.asarray(Image.open(a.interaction_dir/'mos-glass-hover.png').convert('RGB'),dtype=np.float32)
    scale=base.shape[1]/hover['layout']['design_width'];rect=np.asarray(hover['ui_hover']['target_rect'])*scale
    left,top,right,bottom=np.rint(rect).astype(int);change=np.abs(active[top:bottom,left:right]-base[top:bottom,left:right]).mean()
    assert change>.8,('Hover must change the actual rendered button',change)
    report=dict(passed=True,method='Average eight static native frames with/without UV lensing. Same binary, camera and frozen clock; controls excluded from surface masks.',
                executable_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),lensing_observations=observations,hover_mean_rgb_delta=float(change),
                limitation='Demonstrates rendered optical and hover changes; does not establish pixel identity with Apple system materials.')
    a.report.parent.mkdir(parents=True,exist_ok=True);a.report.write_text(json.dumps(report,indent=2),encoding='utf-8')
    for row in observations:print(row['distance_km'],'km: lens-rim pixel delta',round(row['edge_mean_rgb_delta'],3))
    print('Actual hover pixel delta:',round(float(change),3))


if __name__=='__main__':main()
