"""Serve the self-contained viewer on loopback; optionally recompute a preset.

Usage: python app.py [--port 8778] [--no-browser]
No external assets, uploads, shell commands or third-party runtime packages.
"""
import argparse
import hashlib
import json
import secrets
import threading
import time
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlparse, unquote
from run import export,save_json
from simulation import SCENARIOS, simulate

HERE=Path(__file__).resolve().parent


class Server(ThreadingHTTPServer):
    daemon_threads=True
    def __init__(self,address):
        super().__init__(address,Handler)
        self.key=secrets.token_hex(24);self.job=None;self.lock=threading.Lock()
        self.case=json.loads((HERE/'data/case.json').read_text(encoding='utf-8'))

    def start_job(self,body):
        ident=body.get('scenario','baseline');seed=body.get('seed',20261015)
        if ident not in {s.id for s in SCENARIOS} or type(seed) is not int or not 0<=seed<=2**31:
            raise ValueError('Invalid preset or seed')
        with self.lock:
            if self.job and self.job['state']=='running':raise ValueError('A computation is already running')
            self.job={'id':secrets.token_hex(8),'state':'running','started':time.monotonic(),'scenario':ident,'seed':seed}
        def work():
            try:
                result=simulate(self.case,next(s for s in SCENARIOS if s.id==ident),seed)
                result['source_commit']=self.case['source_commit']
                result['case_sha256']=hashlib.sha256((HERE/'data/case.json').read_bytes()).hexdigest()
                result['runtime_seconds']=time.monotonic()-self.job['started']
                from validate import check_replay
                result['independent_checks']=check_replay(self.case,result)
                record=export(self.case,result,HERE/'results')
                index_path=HERE/'results/index.json'
                index=json.loads(index_path.read_text(encoding='utf-8'))
                index['results']=[record if r['id']==ident else r for r in index['results']]
                save_json(index_path,index)
                with self.lock:self.job.update(state='completed',result=record)
            except Exception as exc:
                with self.lock:self.job.update(state='failed',error=f'{type(exc).__name__}: {exc}')
        threading.Thread(target=work,daemon=True).start()
        return {'state':'running','id':self.job['id']}


class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args):pass

    def safe_host(self):
        return self.headers.get('Host') in (f'127.0.0.1:{self.server.server_port}',f'localhost:{self.server.server_port}')

    def send_bytes(self,payload,content_type,status=200):
        self.send_response(status);self.send_header('Content-Type',content_type)
        self.send_header('Content-Length',str(len(payload)))
        self.send_header('Cache-Control','no-store')
        self.send_header('X-Content-Type-Options','nosniff')
        self.send_header('Content-Security-Policy',"default-src 'self'; script-src 'self'; style-src 'self'; img-src 'self' data:; connect-src 'self'; frame-ancestors 'none'")
        self.end_headers();self.wfile.write(payload)

    def respond(self,value,status=200):
        self.send_bytes(json.dumps(value,ensure_ascii=False,allow_nan=False).encode('utf-8'),'application/json; charset=utf-8',status)

    def do_GET(self):
        if not self.safe_host():return self.respond({'error':'Invalid Host'},403)
        name=unquote(urlparse(self.path).path)
        if name=='/api/meta':
            return self.respond({'key':self.server.key,'presets':[s.__dict__ for s in SCENARIOS],
                                  'source_commit':self.server.case['source_commit']})
        if name=='/api/job':
            with self.server.lock:
                job=dict(self.server.job or {'state':'idle'})
                if 'started' in job:job['elapsed_seconds']=time.monotonic()-job.pop('started')
            return self.respond(job)
        allowed={'/':'web/index.html','/app.js':'web/app.js','/style.css':'web/style.css','/data/case.json':'data/case.json'}
        if name in allowed:path=HERE/allowed[name]
        elif name.startswith('/results/'):
            leaf=name[len('/results/'):]
            if '/' in leaf or '\\' in leaf or '..' in leaf or not leaf.endswith(('.json','.csv')):
                return self.respond({'error':'Invalid path'},400)
            path=HERE/'results'/leaf
        else:return self.respond({'error':'Not found'},404)
        if not path.is_file():return self.respond({'error':'File not found; run python run.py --scenario all'},404)
        types={'.html':'text/html; charset=utf-8','.js':'text/javascript; charset=utf-8',
               '.css':'text/css; charset=utf-8','.json':'application/json; charset=utf-8','.csv':'text/csv; charset=utf-8'}
        return self.send_bytes(path.read_bytes(),types[path.suffix])

    def do_POST(self):
        origin=self.headers.get('Origin')
        allowed_origin={f'http://127.0.0.1:{self.server.server_port}',f'http://localhost:{self.server.server_port}'}
        if not self.safe_host() or origin and origin not in allowed_origin:
            return self.respond({'error':'Invalid origin'},403)
        if not secrets.compare_digest(self.headers.get('X-Sim-Key',''),self.server.key):
            return self.respond({'error':'Missing session key'},403)
        if self.path!='/api/run':return self.respond({'error':'Not found'},404)
        try:
            length=int(self.headers.get('Content-Length','0'))
            if not 0<length<=4096:raise ValueError('Invalid request length')
            value=json.loads(self.rfile.read(length))
            if not isinstance(value,dict):raise ValueError('Expected object')
            self.respond(self.server.start_job(value),202)
        except (ValueError,KeyError) as exc:self.respond({'error':str(exc)},400)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port',type=int,default=8778)
    parser.add_argument('--no-browser',action='store_true')
    args=parser.parse_args()
    try:server=Server(('127.0.0.1',args.port))
    except OSError:server=Server(('127.0.0.1',0))
    url=f'http://127.0.0.1:{server.server_port}'
    print(f'Moscow station simulation: {url}',flush=True)
    if not args.no_browser:webbrowser.open(url)
    try:server.serve_forever()
    except KeyboardInterrupt:pass
    finally:server.server_close()


if __name__=='__main__':main()
