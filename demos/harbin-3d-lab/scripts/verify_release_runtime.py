"""Smoke test an extracted portable runtime without using its source-tree data."""
import argparse
import hashlib
import json
from pathlib import Path
import secrets
import socket
import subprocess
import time
import urllib.error
import urllib.request


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('windows', type=Path)
    parser.add_argument('--report', type=Path, required=True)
    args = parser.parse_args()
    root = args.windows.resolve()
    manifest = json.loads((root / 'release-manifest.json').read_text(encoding='utf-8'))
    for item in manifest['files']:
        path = root.parent / item['path']
        with path.open('rb') as handle:
            assert hashlib.file_digest(handle, 'sha256').hexdigest() == item['sha256'], item['path']
    assert not (root / 'Computation/output/runtime_session.json').exists()
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    token = secrets.token_hex(24)
    exe = root / 'Computation/HarbinRuntime.exe'
    process = subprocess.Popen([str(exe), '--port', str(port), '--token', token], cwd=exe.parent,
                               creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0),
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))

    def call(path, body=None):
        request = urllib.request.Request(f'http://127.0.0.1:{port}' + path,
                   data=None if body is None else json.dumps(body).encode(),
                   headers={'X-Lab-Key': token, 'Content-Type': 'application/json'})
        with opener.open(request, timeout=15) as reply:
            return json.load(reply)

    checks = []
    try:
        for _ in range(150):
            if process.poll() is not None:
                raise RuntimeError('Extracted runtime exited at startup')
            try:
                assert call('/health')['status'] == 'ok'
                break
            except urllib.error.URLError:
                time.sleep(.1)
        else:
            raise TimeoutError('Extracted runtime did not become healthy')
        baseline = call('/replay?plan=energy&node=y28')['summary']
        for name, changes in [('baseline', {}), ('demand_half', {'multiplier': .5}),
                              ('demand_high', {'multiplier': 1.5}), ('close_public', {'closed': 's1'}),
                              ('close_bus', {'closed': 's0'}), ('pv_off', {'pv_on': False}),
                              ('ess_off', {'ess_on': False}), ('energy_off', {'pv_on': False, 'ess_on': False})]:
            started = time.monotonic()
            for attempt in range(20):
                try:
                    job = call('/experiments', {'plan': 'energy', 'nid': 'y28', **changes})
                    break
                except urllib.error.HTTPError as error:
                    if error.code != 400 or 'already running' not in error.read().decode() or attempt == 19:
                        raise
                    time.sleep(.15)
            while time.monotonic() - started < 45:
                response = call('/jobs/' + job['id'])
                if response['state'] != 'running':
                    break
                time.sleep(.1)
            assert response['state'] == 'completed', name
            result = response['result']
            assert result['checks']['passed'], name
            checks.append({'experiment': name, 'seconds': time.monotonic() - started,
                           'bus_feasible': result['bus']['feasible'],
                           'request_service_rate': result['summary']['request_service_rate']})
            print('Extracted runtime passed:', name, flush=True)
        assert not next(c for c in checks if c['experiment'] == 'close_bus')['bus_feasible']
        assert call('/replay?plan=energy&node=y28')['summary'] == baseline
    finally:
        process.terminate()
        process.wait(timeout=10)
    report = {'passed': True, 'manifest_hashes_verified': len(manifest['files']),
              'relocated_frozen_runtime': True, 'unreal_render_tested': False,
              'immutable_replay_unchanged': True, 'experiments': checks}
    args.report.write_text(json.dumps(report, indent=2), encoding='utf-8')
    print(json.dumps({'passed': True, 'experiments': len(checks)}))


if __name__ == '__main__':
    main()
