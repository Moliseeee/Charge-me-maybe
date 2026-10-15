"""Build a source-identified Windows viewer bundle; never publishes or downloads."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import zipfile

HERE=Path(__file__).resolve().parent


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    if sys.platform!='win32':raise SystemExit('Build on Windows using PyInstaller 6.x')
    out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)
    validation=json.loads((HERE/'results/validation.json').read_text(encoding='utf-8'))
    if not validation.get('passed'):raise SystemExit('Independent validation required before packaging')
    commit=subprocess.check_output(['git','rev-parse','HEAD'],cwd=HERE,text=True).strip()
    dirty=subprocess.check_output(['git','status','--porcelain','--','.'],cwd=HERE,text=True)
    if dirty.strip():raise SystemExit('Commit the verified simulation source before packaging')
    subprocess.run([sys.executable,'-m','PyInstaller','--noconfirm','--onedir','--clean',
        '--name','MoscowChargingSim','--distpath',str(out/'dist'),'--workpath',str(out/'build'),
        '--specpath',str(out/'spec'),
        '--add-data',str(HERE/'web')+';web','--add-data',str(HERE/'data')+';data',
        '--add-data',str(HERE/'results')+';results','--add-data',str(HERE/'simulation.py')+';.',
        str(HERE/'app.py')],check=True,cwd=HERE)
    package=out/'dist/MoscowChargingSim'
    readme='解压全部文件后双击 MoscowChargingSim.exe。程序在本机打开浏览器；保持终端窗口运行，关闭终端停止服务。无需安装Python。\n\n使用199站347台固定配置；到达/SOC等为模拟数据，站内布局和路径为示意。\n源代码提交：'+commit+'\n'
    (package/'使用说明.txt').write_text(readme,encoding='utf-8')
    manifest={'source_commit':commit,'engine_sha256':hashlib.sha256((HERE/'simulation.py').read_bytes()).hexdigest(),
        'case_sha256':hashlib.sha256((HERE/'data/case.json').read_bytes()).hexdigest(),
        'independent_validation_runs':validation['runs'],
        'files':{str(p.relative_to(package)).replace('\\','/'):hashlib.sha256(p.read_bytes()).hexdigest()
                 for p in sorted(package.rglob('*')) if p.is_file()}}
    (package/'release-manifest.json').write_text(json.dumps(manifest,ensure_ascii=False,indent=2),encoding='utf-8')
    archive=out/'MoscowChargingSim-Windows-x64.zip'
    with zipfile.ZipFile(archive,'w',zipfile.ZIP_DEFLATED,compresslevel=6) as z:
        for p in sorted(package.rglob('*')):
            if p.is_file():z.write(p,'MoscowChargingSim/'+str(p.relative_to(package)).replace('\\','/'))
    (out/'SHA256SUMS.txt').write_text(hashlib.sha256(archive.read_bytes()).hexdigest()+'  '+archive.name+'\n',encoding='ascii')
    print(f'Built {archive} ({archive.stat().st_size} bytes), source {commit}',flush=True)


if __name__=='__main__':main()
