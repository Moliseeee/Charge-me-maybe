from pathlib import Path
import hashlib
import json
import sys

ROOT = Path(sys.executable).resolve().parent if getattr(sys, 'frozen', False) else Path(__file__).resolve().parents[1]
REPO = next((p for p in ROOT.parents if (p / 'scripts/02_harbin_pipeline.py').exists()), ROOT.parent / 'Charge-me-maybe')
WORKSPACE = REPO.parent
LEGACY = REPO / 'experiments' / 'region_planning_toy'
OUT = ROOT / 'output'


def read(path):
    return json.loads(Path(path).read_text(encoding='utf-8'))


def save(path, value):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_suffix(path.suffix + '.tmp')
    temporary.write_text(json.dumps(value, ensure_ascii=False, allow_nan=False,
                                    separators=(',', ':')), encoding='utf-8')
    temporary.replace(path)


def sha256(path):
    digest = hashlib.sha256()
    with Path(path).open('rb') as f:
        for block in iter(lambda: f.read(1024 * 1024), b''):
            digest.update(block)
    return digest.hexdigest()
