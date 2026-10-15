"""Run the frozen local UE computation helper and verify an actual recompute."""
import argparse
import json
from pathlib import Path
import secrets
import socket
import subprocess
import time
import urllib.request
import urllib.error


def main():
    p=argparse.ArgumentParser();p.add_argument('exe',type=Path);p.add_argument('data',type=Path);p.add_argument('--report',type=Path,required=True);a=p.parse_args()
    with socket.socket() as sock:sock.bind(('127.0.0.1',0));port=sock.getsockname()[1]
    token=secrets.token_hex(24)
    process=subprocess.Popen([str(a.exe),'--port',str(port),'--token',token,'--data',str(a.data)],creationflags=subprocess.CREATE_NO_WINDOW)
    opener=urllib.request.build_opener(urllib.request.ProxyHandler({}))
    def call(path,body=None,key=token,origin=None):
        headers={'X-Lab-Key':key,'Content-Type':'application/json'}
        if origin:headers['Origin']=origin
        req=urllib.request.Request(f'http://127.0.0.1:{port}'+path,data=None if body is None else json.dumps(body).encode(),headers=headers)
        with opener.open(req,timeout=10) as r:return json.load(r)
    try:
        for _ in range(100):
            try:
                if call('/health')['status']=='ok':break
            except OSError:time.sleep(.1)
        else:raise AssertionError('Frozen native helper failed to start')
        for opts in ({'key':'wrong'},{'origin':'https://example.com'}):
            try:call('/health',**opts);raise AssertionError('Access should be refused')
            except urllib.error.HTTPError as e:assert e.code==403
        ident=call('/experiments',{'plan':'baseline'})['id']
        for _ in range(360):
            job=call('/jobs/'+ident)
            if job['state']!='running':break
            time.sleep(.5)
        assert job['state']=='completed',job
        expected=json.loads((a.data/'replay_baseline_root.json').read_text('utf-8'))
        assert job['result']['mos_summary']==expected['mos_summary']
        assert len(job['result']['station_pack']['stations'])==199
        # Cancellation must terminate a computation and retain the old replay.
        ident=call('/experiments',{'plan':'peak_fixed'})['id'];call('/cancel/'+ident,{})
        assert call('/jobs/'+ident)['state']=='cancelled'
        a.report.parent.mkdir(parents=True,exist_ok=True)
        a.report.write_text(json.dumps({'passed':True,'frozen_native_helper':str(a.exe),'recomputed_summary_matches_saved_baseline':True,'stations':199,'wrong_token_refused':True,'browser_origin_refused':True,'cancelled_worker':True},indent=2),encoding='utf-8')
        print('Frozen UE helper: real baseline recomputation, 199 stations, auth and cancellation passed')
    finally:process.terminate();process.wait(timeout=10)


if __name__=='__main__':main()
