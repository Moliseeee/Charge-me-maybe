"""Versioned, checksum-verified demo results; never package sessions or credentials."""
import argparse
import hashlib
import json
from pathlib import Path
import zipfile

ROOT = Path(__file__).resolve().parents[1]
BUNDLE = ROOT / 'data/demo/harbin-hourly-v2.zip'
NAMES = ['scene.json', 'case.json', 'planning_summary.json']
NAMES += [f'plan_{p}.json' for p in ('existing', 'joint', 'energy')]
NAMES += [f'replay_{p}_{n}.json' for p in ('existing', 'joint', 'energy') for n in ('root', 'y27', 'y28')]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['pack', 'restore', 'verify'])
    args = parser.parse_args()
    if args.action == 'pack':
        BUNDLE.parent.mkdir(parents=True, exist_ok=True)
        manifest = {'profile': 'hourly-exhibition-v2', 'observed_operation': False,
                    'geography_license': 'OpenStreetMap contributors, ODbL 1.0', 'sha256': {}}
        with zipfile.ZipFile(BUNDLE, 'w', zipfile.ZIP_DEFLATED, compresslevel=6) as archive:
            for name in NAMES:
                data = (ROOT / 'output' / name).read_bytes()
                manifest['sha256'][name] = hashlib.sha256(data).hexdigest()
                archive.writestr(name, data)
            archive.writestr('manifest.json', json.dumps(manifest, ensure_ascii=False, indent=2))
        print(f'Packed {len(NAMES)} immutable inputs/results, {BUNDLE.stat().st_size:,} bytes')
        return
    with zipfile.ZipFile(BUNDLE) as archive:
        manifest = json.loads(archive.read('manifest.json'))
        if set(archive.namelist()) != set(NAMES + ['manifest.json']):
            raise ValueError('Unexpected archive members')
        # Validate every entry before changing local files.
        for name in NAMES:
            data = archive.read(name)
            if hashlib.sha256(data).hexdigest() != manifest['sha256'][name]:
                raise ValueError(f'Checksum mismatch: {name}')
            target = ROOT / 'output' / name
            if args.action == 'restore' and target.exists() and target.read_bytes() != data:
                raise FileExistsError(f'Preserving different local result: {target}')
        if args.action == 'restore':
            (ROOT / 'output').mkdir(parents=True, exist_ok=True)
            for name in NAMES:
                target = ROOT / 'output' / name
                if not target.exists():
                    target.write_bytes(archive.read(name))
    print(f'{args.action}: {len(NAMES)} files verified; no session keys or jobs included')


if __name__ == '__main__':
    main()
