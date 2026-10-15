"""Loopback computation helper for the existing UE5 native application."""
import argparse
import hashlib
import json
import multiprocessing as mp
import secrets
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from ue_adapter import convert, read, save
from simulation import SCENARIOS, simulate


def worker(data, ident, destination):
    try:
        case=read(data/'mos_case.json')
        result=simulate(case,next(s for s in SCENARIOS if s.id==ident),20261015)
        result['source_commit']=case['source_commit']
        result['engine_sha256']=hashlib.sha256((data/'engine-source.py').read_bytes()).hexdigest()
        result['case_sha256']=hashlib.sha256((data/'mos_case.json').read_bytes()).hexdigest()
        from validate import check_replay
        result['independent_checks']=check_replay(case,result)
        replay,_=convert(case,result,{})
        save(destination,{'state':'completed','result':replay})
    except Exception as exc:save(destination,{'state':'failed','error':str(exc)})


class Server(ThreadingHTTPServer):
    daemon_threads=True
    def __init__(self,port,token,data):
        super().__init__(('127.0.0.1',port),Handler)
        self.token=token;self.data=data;self.jobs={}
        self.jobdir=Path.home()/'AppData/Local/MoscowUE5Lab/jobs';self.jobdir.mkdir(parents=True,exist_ok=True)
    def job(self,ident):
        p,path,started=self.jobs[ident]
        if path.exists():return read(path)
        if time.monotonic()-started>180:
            if p.is_alive():p.terminate();p.join(2)
            return {'state':'failed','error':'180 second computation limit exceeded'}
        if not p.is_alive():return {'state':'failed','error':'Computation exited without a result'}
        return {'state':'running'}


class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args):pass
    def respond(self,obj,status=200):
        body=json.dumps(obj,ensure_ascii=False,allow_nan=False).encode()
        self.send_response(status);self.send_header('Content-Type','application/json; charset=utf-8');self.send_header('Content-Length',str(len(body)));self.end_headers();self.wfile.write(body)
    def allowed(self):
        return (self.headers.get('X-Lab-Key')==self.server.token and not self.headers.get('Origin')
                and self.headers.get('Host') in (f'127.0.0.1:{self.server.server_port}',f'localhost:{self.server.server_port}'))
    def do_GET(self):
        if not self.allowed():return self.respond({'error':'Forbidden'},403)
        if self.path=='/health':return self.respond({'status':'ok','application':'UE5 Moscow 199-station events'})
        if self.path.startswith('/jobs/'):
            ident=self.path[6:]
            if ident in self.server.jobs:return self.respond(self.server.job(ident))
        return self.respond({'error':'Not found'},404)
    def do_POST(self):
        if not self.allowed():return self.respond({'error':'Forbidden'},403)
        if self.path.startswith('/cancel/'):
            ident=self.path[8:]
            if ident not in self.server.jobs:return self.respond({'error':'Not found'},404)
            p,path,_=self.server.jobs[ident]
            if p.is_alive():p.terminate();p.join(2)
            save(path,{'state':'cancelled'});return self.respond({'state':'cancelled'})
        if self.path!='/experiments':return self.respond({'error':'Not found'},404)
        try:
            size=int(self.headers.get('Content-Length','0'))
            if size<1 or size>2048:raise ValueError('Invalid request length')
            body=json.loads(self.rfile.read(size));ident=body['plan']
            if ident not in {s.id for s in SCENARIOS}:raise ValueError('Unknown preset')
            if any(p.is_alive() for p,_,_ in self.server.jobs.values()):raise ValueError('Computation already running')
            uid=secrets.token_hex(12);path=self.server.jobdir/(uid+'.json')
            proc=mp.get_context('spawn').Process(target=worker,args=(self.server.data,ident,path),daemon=True)
            proc.start();self.server.jobs[uid]=(proc,path,time.monotonic());return self.respond({'id':uid})
        except (ValueError,KeyError,TypeError):return self.respond({'error':'Invalid computation request'},400)


def main():
    p=argparse.ArgumentParser();p.add_argument('--port',type=int,default=8766);p.add_argument('--token',required=True);p.add_argument('--data',type=Path);args=p.parse_args()
    data=args.data or Path(sys.executable).parent/'output'
    if not (data/'mos_case.json').is_file():raise SystemExit('Moscow case is missing')
    server=Server(args.port,args.token,data)
    try:server.serve_forever()
    finally:
        for proc,_,_ in server.jobs.values():
            if proc.is_alive():proc.terminate();proc.join(2)
        server.server_close()


if __name__=='__main__':
    mp.freeze_support();main()
