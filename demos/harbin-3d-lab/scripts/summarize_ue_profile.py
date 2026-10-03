"""Summarize actual UE CSV frames; do not confuse this short sample with a stability soak."""
import csv
import json
import argparse
from pathlib import Path
import numpy as np
from PIL import Image

root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser()
parser.add_argument('--package',type=Path,default=root/'dist/HarbinExhibit/Windows')
parser.add_argument('--output',type=Path,default=root/'output/ue-performance.json')
parser.add_argument('--scope',default='Short 1080p overview replay sample; not 30-minute offline acceptance or all-camera guarantee')
args=parser.parse_args()
saved=args.package/'HarbinCharge/Saved'
source=max((saved/'Profiling/CSV').glob('*.csv'),key=lambda p:p.stat().st_mtime)
with source.open(encoding='utf-8-sig',newline='') as stream:
    rows=list(csv.DictReader(stream))
values=[]
for row in rows:
    try:
        value=float(row['FrameTime'])
        if value>0: values.append(value)
    except (TypeError,ValueError,KeyError): pass
raw=np.asarray(values)
frames=raw[2:]  # screenshot and first capture transition are explicitly excluded
shot=saved/'Screenshots/Harbin-packaged.png'
summary={
    'source':source.name,'resolution':list(Image.open(shot).size),
    'captured_frames':len(raw),'excluded_initial_frames':2,'analysed_frames':len(frames),
    'duration_seconds':float(frames.sum()/1000),'mean_fps':float(1000/frames.mean()),
    'median_frame_ms':float(np.median(frames)), 'p95_frame_ms':float(np.percentile(frames,95)),
    'p99_frame_ms':float(np.percentile(frames,99)), 'max_frame_ms':float(frames.max()),
    'frames_within_33_333ms_percent':float(100*np.mean(frames<=1000/30)),
    'scope':args.scope,
    'thirty_minute_offline_soak_passed':False
}
args.output.write_text(json.dumps(summary,indent=2),encoding='utf-8')
print(json.dumps(summary,indent=2))
