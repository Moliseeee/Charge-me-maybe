"""Loopback-only JSON service. Jobs run in separate, cancellable processes."""
import argparse
import json
import multiprocessing as mp
import secrets
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs
from .common import OUT, read, save
from .flow import run


def worker(path, case, plan, scene, options, cancel):
    try:
        result=run(case,plan,scene,cancel=cancel,**options)
        if not result['checks']['passed']:
            save(path,{'state':'failed','error':'Physical constraints failed','checks':result['checks']})
        else:
            save(path,{'state':'completed','result':result})
    except InterruptedError:
        save(path,{'state':'cancelled'})
    except Exception as exc:
        save(path,{'state':'failed','error':str(exc)})


class Lab:
    def __init__(self,token):
        self.token=token; self.scene=read(OUT/'scene.json'); self.case=read(OUT/'case.json')
        self.plans={p:read(OUT/f'plan_{p}.json') for p in ('existing','joint','energy')}
        self.jobs={}; self.lock=threading.Lock()

    def start(self,body):
        plan=body.get('plan','joint'); nid=body.get('nid','y28')
        if plan not in self.plans or nid not in ('root','y27','y28'):
            raise ValueError('Unknown plan/year')
        multiplier=float(body.get('multiplier',1))
        if not .5<=multiplier<=1.5: raise ValueError('Demand multiplier outside 0.5..1.5')
        closed=body.get('closed') or None
        if closed is not None and closed not in {s['id'] for s in self.case['sites']}:
            raise ValueError('Unknown station')
        options=dict(nid=nid,mode='experiment',multiplier=multiplier,closed=closed,
                     pv_on=bool(body.get('pv_on',True)),ess_on=bool(body.get('ess_on',True)))
        with self.lock:
            if any(j['process'].is_alive() for j in self.jobs.values()):
                raise RuntimeError('An experiment is already running; cancel or wait')
            ident=secrets.token_hex(8); path=OUT/'jobs'/f'{ident}.json'
            context=mp.get_context('spawn'); cancel=context.Event()
            proc=context.Process(target=worker,args=(path,self.case,self.plans[plan],self.scene,options,cancel),daemon=True)
            save(path,{'state':'running'}); proc.start()
            self.jobs[ident]={'process':proc,'cancel':cancel,'path':path,'started':time.monotonic()}
        return {'id':ident,'state':'running'}

    def poll(self,ident,cancel=False):
        if ident not in self.jobs: raise ValueError('Unknown job')
        job=self.jobs[ident]; proc=job['process']
        if cancel:
            job['cancel'].set()
            return {'state':'cancelling'}
        if proc.is_alive() and time.monotonic()-job['started']>15:
            job['cancel'].set(); proc.terminate(); proc.join(1)
            save(job['path'],{'state':'failed','error':'15 second computation limit exceeded; previous replay retained'})
        result=read(job['path'])
        if not proc.is_alive():
            proc.join()
            if result['state']=='running':
                return {'state':'failed','error':'Worker exited without a result'}
        return result


class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args): pass

    def respond(self,data,status=200):
        payload=json.dumps(data,ensure_ascii=False,allow_nan=False).encode('utf8')
        self.send_response(status)
        self.send_header('Content-Type','application/json; charset=utf-8')
        self.send_header('Content-Length',str(len(payload)))
        self.send_header('Cache-Control','no-store')
        self.end_headers(); self.wfile.write(payload)

    def allowed(self):
        # Desktop clients have no Origin; a browser origin is never accepted.
        return not self.headers.get('Origin') and secrets.compare_digest(self.headers.get('X-Lab-Key',''),self.server.lab.token)

    def do_GET(self):
        if not self.allowed(): return self.respond({'error':'Unauthorised'},403)
        parsed=urlparse(self.path); query=parse_qs(parsed.query); lab=self.server.lab
        try:
            if parsed.path=='/health': data={'status':'ok','schema':1,'offline':True,'public_model':'aggregate flow'}
            elif parsed.path=='/scene': data=lab.scene
            elif parsed.path=='/catalog':
                data={'plans':[{'id':p,'label':v['label'],'investment':v['investment'],'events':v['solution']['construction']} for p,v in lab.plans.items()],
                      'years':lab.case['calendar_years'],'sites':lab.case['sites'],'region_assignment':lab.case['regions']}
            elif parsed.path=='/replay':
                pid=query.get('plan',['joint'])[0]; nid=query.get('node',['y28'])[0]
                if pid not in lab.plans or nid not in ('root','y27','y28'): raise ValueError('Invalid replay')
                data=read(OUT/f'replay_{pid}_{nid}.json')
            elif parsed.path.startswith('/jobs/'): data=lab.poll(parsed.path.split('/')[-1])
            else: return self.respond({'error':'Not found'},404)
            self.respond(data)
        except (ValueError,FileNotFoundError) as exc: self.respond({'error':str(exc)},400)

    def do_POST(self):
        if not self.allowed(): return self.respond({'error':'Unauthorised'},403)
        try:
            length=int(self.headers.get('Content-Length',0))
            if not 0<=length<=4096: raise ValueError('Body too large')
            body=json.loads(self.rfile.read(length) or '{}')
            if self.path=='/experiments': data=self.server.lab.start(body)
            elif self.path.startswith('/cancel/'): data=self.server.lab.poll(self.path.split('/')[-1],True)
            else: return self.respond({'error':'Not found'},404)
            self.respond(data,202)
        except (ValueError,RuntimeError) as exc: self.respond({'error':str(exc)},400)


def main():
    mp.freeze_support()
    parser=argparse.ArgumentParser()
    parser.add_argument('--port',type=int,default=8766)
    parser.add_argument('--token',default=None)
    args=parser.parse_args()
    lab=Lab(args.token or secrets.token_urlsafe(24))
    server=ThreadingHTTPServer(('127.0.0.1',args.port),Handler); server.lab=lab
    save(OUT/'runtime_session.json',{'port':server.server_port,'token':lab.token})
    print(f'Harbin computation service ready on loopback port {server.server_port}',flush=True)
    try: server.serve_forever()
    finally:
        for job in lab.jobs.values():
            job['cancel'].set()
            if job['process'].is_alive(): job['process'].terminate()
        server.server_close()


if __name__=='__main__': main()
