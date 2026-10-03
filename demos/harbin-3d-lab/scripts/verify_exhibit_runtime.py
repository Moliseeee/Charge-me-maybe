"""Check the computation process launched by the packaged UE app, without exposing its key."""
from pathlib import Path
import hashlib
import json
import time
import urllib.request
import urllib.error

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / 'dist/HarbinExhibit/Windows/Computation/output'
session = json.loads((DATA / 'runtime_session.json').read_text(encoding='utf-8'))
opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))

def call(path, body=None):
    request = urllib.request.Request(
        f"http://127.0.0.1:{session['port']}" + path,
        data=None if body is None else json.dumps(body).encode(),
        headers={'X-Lab-Key': session['token'], 'Content-Type': 'application/json'})
    with opener.open(request, timeout=8) as reply:
        return json.load(reply)

def hashes():
    return {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in DATA.glob('replay_*.json')}

baseline = hashes()
assert call('/health')['status'] == 'ok'
results = []
for name, changes in [
    ('baseline', {}), ('demand_half', {'multiplier': .5}),
    ('demand_high', {'multiplier': 1.5}), ('close_public', {'closed': 's1'}),
    ('close_bus', {'closed': 's0'}), ('pv_off', {'pv_on': False}),
    ('ess_off', {'ess_on': False}), ('all_energy_off', {'pv_on': False, 'ess_on': False})
]:
    start = time.perf_counter()
    # A completed result may precede worker process teardown by a few milliseconds.
    for attempt in range(20):
        try:
            job = call('/experiments', {'plan': 'energy', 'nid': 'y28', **changes})
            break
        except urllib.error.HTTPError as error:
            message = error.read().decode('utf-8')
            if error.code != 400 or 'already running' not in message or attempt == 19:
                raise RuntimeError(message) from error
            time.sleep(.15)
    while time.perf_counter() - start < 20:
        reply = call('/jobs/' + job['id'])
        if reply['state'] != 'running':
            break
        time.sleep(.1)
    assert reply['state'] == 'completed', (name, reply['state'])
    result = reply['result']
    assert result['checks']['passed'], (name, result['checks'])
    results.append({'id': name, 'wall_seconds': time.perf_counter()-start,
                    'compute_seconds': result['seconds'], 'summary': result['summary'],
                    'bus_feasible': result['bus']['feasible'], 'checks_passed': True})
assert baseline == hashes(), 'Experiment modified immutable replay data'
assert not next(r for r in results if r['id'] == 'close_bus')['bus_feasible']
report = {'passed': True, 'runtime': 'packaged UE child process',
          'immutable_replays_unchanged': True, 'experiments': results}
(ROOT / 'output/exhibit-runtime-verification.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
print(json.dumps({'passed': True, 'experiments': len(results),
                  'max_wall_seconds': max(r['wall_seconds'] for r in results)}))
