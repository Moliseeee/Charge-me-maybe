"""Restore hash-verified native UE inputs, preserving different existing files."""
import argparse
import hashlib
import json
from pathlib import Path
import zipfile

HERE=Path(__file__).resolve().parent


def main():
    p=argparse.ArgumentParser();p.add_argument('destination',type=Path);a=p.parse_args()
    manifest=json.loads((HERE/'data/ue_inputs_manifest.json').read_text('utf-8'))
    with zipfile.ZipFile(HERE/'data/ue_inputs.zip') as z:
        pending=[]
        for item in manifest['files']:
            name=item['name'];assert Path(name).name==name
            payload=z.read(name);assert hashlib.sha256(payload).hexdigest()==item['sha256'],name
            target=a.destination/name
            if target.exists():
                if hashlib.sha256(target.read_bytes()).hexdigest()!=item['sha256']:raise SystemExit('Different existing file preserved: '+str(target))
            else:pending.append((target,payload))
        for extra_name in ('planning_regions','planning_chain','five_step_story','explore_context','explore_reach'):
            extension='.bin' if extra_name=='explore_reach' else '.json'
            extra=HERE/('data/'+extra_name+extension)
            if not extra.is_file():continue
            extra_manifest=json.loads((HERE/('data/'+extra_name+'_manifest.json')).read_text('utf-8'))
            payload=extra.read_bytes();assert hashlib.sha256(payload).hexdigest()==extra_manifest['sha256']
            target=a.destination/(extra_name+extension)
            if target.exists():
                if hashlib.sha256(target.read_bytes()).hexdigest()!=extra_manifest['sha256']:raise SystemExit('Different existing file preserved: '+str(target))
            else:pending.append((target,payload))
        a.destination.mkdir(parents=True,exist_ok=True)
        for target,payload in pending:target.write_bytes(payload)
    print('Verified and restored native UE inputs:',a.destination)


if __name__=='__main__':main()
