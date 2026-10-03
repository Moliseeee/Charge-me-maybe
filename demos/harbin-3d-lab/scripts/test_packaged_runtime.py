"""Run the frozen executable without relying on an installed Python at runtime."""
from pathlib import Path
import json
import os
import socket
import subprocess
import time
import urllib.request
import urllib.error

ROOT=Path(__file__).resolve().parents[1]
exe=ROOT/'dist/HarbinRuntime/HarbinRuntime.exe'
with socket.socket() as probe:
    probe.bind(('127.0.0.1',0)); port=probe.getsockname()[1]
process=subprocess.Popen([str(exe),'--port',str(port),'--token','packaged-test-only'],cwd=exe.parent,
    creationflags=getattr(subprocess,'CREATE_NO_WINDOW',0),stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)


def call(path,body=None):
    req=urllib.request.Request(f'http://127.0.0.1:{port}'+path,
        data=None if body is None else json.dumps(body).encode(),
        headers={'X-Lab-Key':'packaged-test-only','Content-Type':'application/json'})
    with urllib.request.build_opener(urllib.request.ProxyHandler({})).open(req,timeout=6) as response:return json.load(response)


started=time.perf_counter()
try:
    for _ in range(150):
        if process.poll() is not None:raise RuntimeError(process.stderr.read().decode(errors='replace'))
        try:health=call('/health');break
        except urllib.error.URLError:time.sleep(.1)
    else:raise TimeoutError('Frozen service startup failed')
    before=call('/replay?plan=energy&node=y28')
    start_job=time.perf_counter()
    job=call('/experiments',{'plan':'energy','nid':'y28','multiplier':1.5,'pv_on':False})
    for _ in range(160):
        reply=call('/jobs/'+job['id'])
        if reply['state']!='running':break
        time.sleep(.1)
    assert reply['state']=='completed',reply
    assert reply['result']['checks']['passed']
    assert call('/replay?plan=energy&node=y28')['summary']==before['summary']
    result={'passed':True,'python_required_for_service':False,'startup_seconds':start_job-started,
        'job_wall_seconds':time.perf_counter()-start_job,'compute_seconds':reply['result']['seconds'],
        'request_service_rate':reply['result']['summary']['request_service_rate'],'unreal_tested':False}
    (ROOT/'output/packaged-runtime-test.json').write_text(json.dumps(result,indent=2),encoding='utf8')
    print(result)
finally:
    process.terminate();process.wait(timeout=5)
