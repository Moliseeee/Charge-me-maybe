"""Build and verify a clean portable ZIP; never copy live session keys or logs.

Run with this project's build environment to collect the frozen runtime licenses.
No source package or UE editor is distributed. Only staged game/runtime files.
"""
import argparse
import hashlib
import importlib.metadata as metadata
import json
from pathlib import Path
import re
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
DATA = {'scene.json', 'case.json', 'planning_summary.json'} | {
    f'plan_{p}.json' for p in ('existing', 'joint', 'energy')
} | {f'replay_{p}_{y}.json' for p in ('existing', 'joint', 'energy')
     for y in ('root', 'y27', 'y28')}
DATA |= {'station_placements.json'} | {
    f'station_demo_{p}_{n}.json' for p in ('existing', 'joint', 'energy')
    for n in ('root', 'y27', 'y28')}
DATA |= {'mos_case.json','adapter-provenance.json','engine-source.py'} | {f'replay_{p}_root.json' for p in ('baseline','peak_fixed','peak_balanced','outage')}
SECRET = re.compile(rb'gh[pousr]_[A-Za-z0-9]{20,}|github_pat_[A-Za-z0-9_]{20,}|-----BEGIN (?:RSA |EC |OPENSSH )?PRIVATE KEY-----')


def digest(path):
    with path.open('rb') as handle:
        return hashlib.file_digest(handle, 'sha256').hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package', type=Path, required=True)
    parser.add_argument('--engine', type=Path, required=True)
    parser.add_argument('--repo', type=Path, required=True)
    parser.add_argument('--source-commit', required=True)
    parser.add_argument('--release', required=True, help='GitHub release tag for this build')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.output.exists():
        raise SystemExit('Archive exists; use a new output path. No overwrite performed.')
    source = args.package.resolve()
    moscow=(source/'Computation/output/adapter-provenance.json').exists()
    global DATA
    if moscow:DATA={'scene.json','station_placements.json','adapter-provenance.json','mos_case.json','engine-source.py'} | {f'replay_{p}_root.json' for p in ('baseline','peak_fixed','peak_balanced','outage')}
    if (source/'Computation/output/planning_regions.json').is_file():DATA.add('planning_regions.json')
    if (source/'Computation/output/planning_chain.json').is_file():DATA.add('planning_chain.json')
    if (source/'Computation/output/five_step_story.json').is_file():DATA.add('five_step_story.json')
    if (source/'Computation/output/explore_context.json').is_file():DATA|={'explore_context.json','explore_reach.bin'}

    files = {}
    excluded = []
    for path in sorted(source.rglob('*')):
        if not path.is_file():
            continue
        rel = path.relative_to(source).as_posix()
        if (any(p in ('Saved', 'Intermediate', '__pycache__') for p in path.relative_to(source).parts)
                or path.suffix.lower() in ('.pdb', '.log') or rel.startswith('Manifest_')
                or (rel.startswith('Computation/output/') and rel != 'Computation/output/' + path.name)
                or (rel.startswith('Computation/output/') and path.name not in DATA)):
            excluded.append(rel)
            continue
        files['Windows/' + rel] = path
    required = ['HarbinCharge.exe', 'HarbinCharge/Binaries/Win64/HarbinCharge.exe',
                'HarbinCharge/Content/Fonts/MiSans-Regular.ttf',
                'HarbinCharge/Content/Fonts/MiSans-Medium.ttf',
                'HarbinCharge/Content/Fonts/MiSans-NOTICE.txt',
                'HarbinCharge/Content/Fonts/MiSans-license.pdf',
                'HarbinCharge/Content/Localization/en.json',
                'Computation/HarbinRuntime.exe', 'Computation/_internal/python313.dll',
                'HarbinCharge/Content/Paks/HarbinCharge-Windows.ucas',
                'HarbinCharge/Content/Paks/HarbinCharge-Windows.utoc',
                'HarbinCharge/Content/Paks/HarbinCharge-Windows.pak']
    if 'five_step_story.json' in DATA:required.append('MoscowFiveSteps.exe')
    if 'explore_context.json' in DATA:required.append('MoscowInteractive.exe')
    if (source/'MoscowVisual.exe').exists():required.append('MoscowVisual.exe')
    for name in required + ['Computation/output/' + n for n in sorted(DATA)]:
        if 'Windows/' + name not in files:
            raise SystemExit('Required runtime file missing: ' + name)
    if moscow:
        if (source/'MoscowVisual.exe').exists():
            files['Windows/五按钮纯画面演示.md']=args.repo/'demos/moscow-station-sim/docs/五按钮纯画面演示.md'
            files['Windows/visual-acceptance.json']=args.repo/'demos/moscow-station-sim/docs/visual-acceptance.json'
        elif 'explore_context.json' in DATA:
            files['Windows/连续交互预览说明.md']=args.repo/'demos/moscow-station-sim/docs/连续交互预览说明.md'
            files['Windows/interactive-acceptance.json']=args.repo/'demos/moscow-station-sim/docs/interactive-acceptance.json'
        elif 'five_step_story.json' in DATA:
            files['Windows/五步镜头演示与验收.md']=args.repo/'demos/moscow-station-sim/docs/五步镜头演示与验收.md'
            files['Windows/five-step-acceptance.json']=args.repo/'demos/moscow-station-sim/docs/five-step-acceptance.json'
        else:files['Windows/UE5接入与验收.md']=args.repo/'demos/moscow-station-sim/docs/UE5接入与验收.md'
        if 'planning_regions.json' in DATA and 'five_step_story.json' not in DATA:
            files['Windows/需求到大区原生演示.md']=args.repo/'demos/moscow-station-sim/docs/需求到大区原生演示.md'
        if 'planning_chain.json' in DATA and 'five_step_story.json' not in DATA:
            files['Windows/规划全链条原生演示.md']=args.repo/'demos/moscow-station-sim/docs/规划全链条原生演示.md'
    else:
        files['Windows/下载与运行.md'] = ROOT / 'docs/下载与运行.md'
        files['Windows/20261012_精简浮动界面验收.md'] = ROOT / 'docs/20261012_精简浮动界面验收.md'
        for name in ('refined-overview.png', 'refined-station.png', 'refined-charger.png', 'refined-player-settings.png'):
            files['Windows/images/' + name] = ROOT / 'docs/images' / name
    files['Windows/Licenses/DATA_LICENSE.md'] = ROOT / 'docs/DATA_LICENSE.md'
    files['Windows/Licenses/PROJECT_LICENSE'] = args.repo / 'LICENSE'
    files['Windows/Licenses/Python/LICENSE.txt'] = Path(sys.base_prefix) / 'LICENSE_PYTHON.txt'
    files['Windows/Prerequisites/vc_redist.x64.exe'] = args.engine / 'Engine/Extras/Redist/en-us/vc_redist.x64.exe'
    for name in ('numpy', 'PyYAML', 'psutil', 'pywin32', 'pyinstaller', 'pyreadline3'):
        for item in metadata.distribution(name).files or []:
            if any(word in item.name.lower() for word in ('license', 'copying', 'notice')):
                files[f'Windows/Licenses/Python/{name}/{str(item).replace("../", "")}'] = Path(item.locate())
    # Preserve the engine distribution's third-party notices without shipping SDKs.
    licenses = args.engine / 'Engine/Source/ThirdParty/Licenses'
    for path in licenses.rglob('*'):
        if path.is_file():
            files['Windows/Licenses/UnrealThirdParty/' + path.relative_to(licenses).as_posix()] = path
    manifest = {'release': args.release, 'source_commit': args.source_commit,
                'configuration': 'Win64 Development', 'model': 'aggregate public flow',
                'excluded_runtime_state_count': len(excluded), 'files': []}
    if 'planning_regions.json' in DATA:manifest['model']='native demand-to-region reveal and fixed-plan operating events'
    if 'explore_context.json' in DATA:manifest['model']='continuous native object inspection, reconstructed fixed-plan allocation and synthetic operating events'
    if (source/'MoscowVisual.exe').exists():manifest['model']='five-button full-scene native visual story; synchronized fixed allocation, shared grid budget and continuous station vehicle motion'
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(args.output, 'x', zipfile.ZIP_DEFLATED, compresslevel=6, allowZip64=True) as archive:
        for index, (name, path) in enumerate(sorted(files.items())):
            if path.suffix.lower() in ('.json', '.ini', '.txt', '.md', '.bat', '.ps1'):
                if SECRET.search(path.read_bytes()):
                    raise SystemExit('Credential-like content detected in ' + name)
            sha = digest(path)
            archive.write(path, name)
            manifest['files'].append({'path': name, 'bytes': path.stat().st_size, 'sha256': sha})
            if index % 100 == 0:
                print(f'Archived {index + 1}/{len(files)} files', flush=True)
        archive.writestr('Windows/release-manifest.json', json.dumps(manifest, ensure_ascii=False, indent=2))
    print('Verifying every archived file against source hashes...', flush=True)
    with zipfile.ZipFile(args.output) as archive:
        for record in manifest['files']:
            with archive.open(record['path']) as handle:
                if hashlib.file_digest(handle, 'sha256').hexdigest() != record['sha256']:
                    raise SystemExit('Archive integrity mismatch: ' + record['path'])
    sha = digest(args.output)
    (args.output.parent / 'SHA256SUMS.txt').write_text(f'{sha}  {args.output.name}\n', encoding='ascii')
    report = {'archive': args.output.name, 'bytes': args.output.stat().st_size, 'sha256': sha,
              'files': len(files) + 1, 'source_commit': args.source_commit,
              'archive_hash_verification': 'passed', 'excluded': excluded}
    (args.output.parent / 'package-verification.json').write_text(json.dumps(report, indent=2), encoding='utf-8')
    print(json.dumps({k: v for k, v in report.items() if k != 'excluded'}), flush=True)


if __name__ == '__main__':
    main()
