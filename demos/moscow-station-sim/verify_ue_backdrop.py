"""Measure successive native frames with and without the background-only fix.

Capture each directory with -LabBackdropQA (add -LabLegacyBackdrop for before).
Requires Pillow and NumPy in the developer environment, not in the game.
"""
import argparse
import hashlib
import json
from pathlib import Path

import numpy as np
from PIL import Image

from verify_ue_native import read


def sample(folder, block, stable):
    frames=[]; hashes=[]; distance=None
    for index in range(8):
        path=folder/f'backdrop-{block}-{index:02d}.png'
        evidence=read(path.with_suffix('.json'))
        camera=evidence['camera'];assert camera['stable_backdrop']==stable
        assert not evidence['playing'] and evidence['minute']==1110
        pose=[camera[k] for k in ('rendered_distance_cm','rendered_focus_cm','rendered_yaw_deg','rendered_pitch_deg')]
        if distance is None:distance=pose
        assert pose==distance
        image=np.asarray(Image.open(path).convert('RGB'))
        height,width=image.shape[:2]
        # Only compare the unobstructed map, excluding labels in the UI margins.
        crop=image[round(height*140/720):round(height*580/720),round(width*270/1280):round(width*980/1280)]
        frames.append(crop.astype(np.int16));hashes.append(hashlib.sha256(path.read_bytes()).hexdigest())
    differences=[np.abs(b-a).max(axis=2) for a,b in zip(frames,frames[1:])]
    return dict(camera=distance,mean_channel_delta=float(np.mean([d.mean() for d in differences])),
                changed_pixel_fraction=float(np.mean([(d>8).mean() for d in differences])),screenshot_sha256=hashes)


def main():
    p=argparse.ArgumentParser();p.add_argument('before',type=Path);p.add_argument('after',type=Path)
    p.add_argument('--exe',type=Path,required=True);p.add_argument('--report',type=Path,required=True);a=p.parse_args()
    rows=[]
    for block in range(3):
        before,after=sample(a.before,block,False),sample(a.after,block,True)
        assert before['camera']==after['camera']
        if block:
            assert after['changed_pixel_fraction']<before['changed_pixel_fraction']*.2,(block,before,after)
            assert after['mean_channel_delta']<before['mean_channel_delta']*.2,(block,before,after)
        rows.append(dict(distance_km=after['camera'][0]/100000,before=before,after=after))
    report=dict(passed=True,method='Eight static frames per distance; max RGB difference >8 between adjacent captures; unobstructed map crop',
                executable_sha256=hashlib.sha256(a.exe.read_bytes()).hexdigest(),observations=rows,
                limitation='Residual fine-geometry/TAA variation is measured, not assumed to be zero. One machine and renderer only.')
    a.report.parent.mkdir(parents=True,exist_ok=True);a.report.write_text(json.dumps(report,indent=2),encoding='utf-8')
    for row in rows:print(row['distance_km'],'km:',row['before']['changed_pixel_fraction'],'->',row['after']['changed_pixel_fraction'])


if __name__=='__main__':main()
