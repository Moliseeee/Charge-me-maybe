"""Verify causal OD demand against departure events captured from native UE5."""
import argparse
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import struct

from verify_ue_native import read


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('captures',type=Path)
    p.add_argument('data',type=Path)
    p.add_argument('--report',type=Path,required=True)
    a=p.parse_args();observations=[];views=[]
    for i in range(10):
        path=a.captures/f'od-{i:02d}.json';v=read(path);t=v['minute']
        result=read(a.data/f'replay_{v["plan"]}_root.json')
        expected=defaultdict(lambda:[0,0])
        for f in result['flows']:
            age=t-f['start']
            if 0<=age<15:
                expected[f['route']][0]+=f['amount']
                expected[f['route']][1]+=f['amount']*(1-age/15)
        actual={f['route']:[f['amount'],f['strength']] for f in v['map_flows']}
        assert v['od_window_minutes']==15 and actual.keys()==expected.keys(),i
        for route,(count,strength) in expected.items():
            assert abs(actual[route][0]-count)<1e-5,(i,route,'count')
            assert abs(actual[route][1]-strength)<2e-5,(i,route,'fade')
        weights=[f['strength'] for f in v['map_flows']]
        assert weights==sorted(weights,reverse=True)
        assert not v['playing'] and abs(v['flow_clock']-t*.15)<.001
        image=path.with_suffix('.png').read_bytes()
        assert image[:8]==b'\x89PNG\r\n\x1a\n' and struct.unpack('>II',image[16:24])==(1280,720)
        observations.append(dict(minute=t,routes=len(actual),requests=sum(x[0] for x in actual.values()),strength=sum(x[1] for x in actual.values()),image_sha256=hashlib.sha256(image).hexdigest()))
        views.append(v)
    # Some early arrivals depart before minute zero; those are valid past events.
    assert not views[8]['map_flows']
    assert views[3]['map_flows']==views[9]['map_flows'] and not views[3]['daily'] and views[9]['daily']
    assert views[3]['map_flows']!=views[4]['map_flows']
    assert len({o['requests'] for o in observations})>3
    a.report.write_text(json.dumps(dict(passed=True,views=observations,causal_window=True,rewind_and_daily_switch_preserve_od=True),indent=2),encoding='utf-8')
    print('Verified 10 native OD views: causal events, counts, fading, rewind and day switch.')


if __name__=='__main__':main()
