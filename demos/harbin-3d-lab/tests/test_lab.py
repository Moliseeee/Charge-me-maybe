import copy
import json
import os
from pathlib import Path
import subprocess
import sys
import time
import urllib.request
import urllib.error
import pytest
import numpy as np
from lab.common import ROOT,OUT,read
from lab.flow import deposit,run
from lab.verify import check_result
from lab.kernel.validation import audit


@pytest.fixture(scope='session')
def data():
    return read(OUT/'case.json'),read(OUT/'plan_energy.json'),read(OUT/'scene.json')


def test_half_minute_energy():
    a=np.zeros(10);deposit(a,2.2,4.8,30,True)
    assert a.sum()==pytest.approx(78)


def test_cross_boundary_energy():
    a=np.zeros(10);deposit(a,-.5,1.5,30,True)
    assert a.sum()==pytest.approx(45)


@pytest.mark.parametrize('pid',['existing','joint','energy'])
def test_plan_audits(pid,data):
    case,_,_=data; plan=read(OUT/f'plan_{pid}.json')
    assert audit(case,plan,plan['target'])['passed']


@pytest.mark.parametrize('node',['root','y27','y28'])
def test_replay_exact(node,data):
    case,plan,scene=data
    r=run(case,plan,scene,nid=node)
    assert check_result(case,plan,r)['passed']
    assert r['bus']['feasible']


def test_continuous_public_requests(data):
    case,_,_=data
    assert all(r['integer'] is False for r in case['requests'])
    assert any(abs(r['count']-round(r['count']))>.01 for r in case['requests'])


def test_switches_and_restart(data):
    case,plan,scene=data
    a=run(case,plan,scene,'y28','experiment',1.2,closed='s1',pv_on=False,ess_on=False)
    run(case,plan,scene,'root')
    b=run(case,plan,scene,'y28','experiment',1.2,closed='s1',pv_on=False,ess_on=False)
    assert a['summary']==b['summary'] and a['sites']==b['sites']
    assert not any(s['site']=='s1' for s in a['sessions'])
    assert check_result(case,plan,a)['passed']


def test_explicit_bus_conflict(data):
    case,plan,scene=data
    r=run(case,plan,scene,'y28','experiment',closed='s0')
    assert not r['bus']['feasible'] and r['bus']['conflicts']


def test_corrupt_result_is_rejected(data):
    case,plan,scene=data
    r=run(case,plan,scene,'y28');r['sites']['s0']['grid'][10]+=20
    assert not check_result(case,plan,r)['passed']


def test_refuse_hidden_changes(data):
    case,plan,scene=data
    with pytest.raises(ValueError):run(case,plan,scene,multiplier=1.2)
    with pytest.raises(ValueError):run(case,plan,scene,mode='experiment',multiplier=2)


def test_cancel_event(data):
    from threading import Event
    case,plan,scene=data; cancel=Event();cancel.set()
    with pytest.raises(InterruptedError):run(case,plan,scene,'y28','experiment',cancel=cancel)


def test_local_api():
    flags=getattr(subprocess,'CREATE_NO_WINDOW',0)
    proc=subprocess.Popen([sys.executable,'-m','lab.server','--port','8767','--token','test-only-key'],cwd=ROOT,creationflags=flags,stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)
    def call(path,body=None,key='test-only-key'):
        req=urllib.request.Request('http://127.0.0.1:8767'+path,
            data=None if body is None else json.dumps(body).encode(),headers={'X-Lab-Key':key,'Content-Type':'application/json'})
        with urllib.request.urlopen(req,timeout=5) as response:return json.load(response)
    try:
        for _ in range(100):
            if proc.poll() is not None:pytest.fail(proc.stderr.read().decode(errors='replace'))
            try: call('/health');break
            except urllib.error.URLError:time.sleep(.1)
        else:pytest.fail('server failed to start')
        with pytest.raises(urllib.error.HTTPError):call('/health',key='bad')
        base=call('/replay?plan=energy&node=y28')
        job=call('/experiments',{'plan':'energy','nid':'y28','multiplier':1.2,'pv_on':False})
        for _ in range(150):
            reply=call('/jobs/'+job['id'])
            if reply['state']!='running':break
            time.sleep(.1)
        assert reply['state']=='completed'
        assert reply['result']['parameters']['multiplier']==1.2
        assert call('/replay?plan=energy&node=y28')['summary']==base['summary']
    finally:
        proc.terminate();proc.wait(timeout=5)
