"""Versioned, checksum-verified demo results; never package sessions or credentials."""
import argparse
import hashlib
import json
from pathlib import Path
import zipfile

ROOT = Path(__file__).resolve().parents[1]
BUNDLE = ROOT / 'data/demo/harbin-hourly-v2.zip'
STATION_BUNDLE = ROOT / 'data/demo/harbin-station-v1.zip'
NAMES = ['scene.json', 'case.json', 'planning_summary.json']
NAMES += [f'plan_{p}.json' for p in ('existing', 'joint', 'energy')]
NAMES += [f'replay_{p}_{n}.json' for p in ('existing', 'joint', 'energy') for n in ('root', 'y27', 'y28')]
STATION_NAMES = ['station_placements.json'] + [
    f'station_demo_{p}_{n}.json' for p in ('existing', 'joint', 'energy')
    for n in ('root', 'y27', 'y28')]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['pack', 'pack-stations', 'restore', 'verify'])
    args = parser.parse_args()
    if args.action in ('pack', 'pack-stations'):
        bundle = STATION_BUNDLE if args.action == 'pack-stations' else BUNDLE
        names = STATION_NAMES if args.action == 'pack-stations' else NAMES
        bundle.parent.mkdir(parents=True, exist_ok=True)
        manifest = {'profile': 'station-illustrative-v1' if args.action == 'pack-stations' else 'hourly-exhibition-v2', 'observed_operation': False,
                    'geography_license': 'OpenStreetMap contributors, ODbL 1.0', 'sha256': {}}
        with zipfile.ZipFile(bundle, 'w', zipfile.ZIP_DEFLATED, compresslevel=6) as archive:
            for name in names:
                data = (ROOT / 'output' / name).read_bytes()
                manifest['sha256'][name] = hashlib.sha256(data).hexdigest()
                archive.writestr(name, data)
            archive.writestr('manifest.json', json.dumps(manifest, ensure_ascii=False, indent=2))
        print(f'Packed {len(names)} immutable inputs/results, {bundle.stat().st_size:,} bytes')
        return
    bundles = [(BUNDLE, NAMES)]
    if STATION_BUNDLE.exists():
        bundles.append((STATION_BUNDLE, STATION_NAMES))
    entries = {}
    # Validate both archives before restoring any file. Older bundles remain usable.
    for bundle, names in bundles:
        with zipfile.ZipFile(bundle) as archive:
            manifest = json.loads(archive.read('manifest.json'))
            if (len(archive.namelist()) != len(names) + 1
                    or set(archive.namelist()) != set(names + ['manifest.json'])
                    or set(manifest['sha256']) != set(names)):
                raise ValueError(f'Unexpected archive members: {bundle.name}')
            for name in names:
                data = archive.read(name)
                if hashlib.sha256(data).hexdigest() != manifest['sha256'][name]:
                    raise ValueError(f'Checksum mismatch: {name}')
                target = ROOT / 'output' / name
                if args.action == 'restore' and target.exists() and target.read_bytes() != data:
                    raise FileExistsError(f'Preserving different local result: {target}')
                entries[name] = data
    if args.action == 'restore':
        (ROOT / 'output').mkdir(parents=True, exist_ok=True)
        for name, data in entries.items():
            target = ROOT / 'output' / name
            if not target.exists():
                target.write_bytes(data)
    print(f'{args.action}: {len(entries)} files verified; no session keys or jobs included')


if __name__ == '__main__':
    main()
