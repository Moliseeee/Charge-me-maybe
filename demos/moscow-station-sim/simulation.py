"""Continuous-time vehicle/port/cabinet events, with exact piecewise energy integration.

Minutes, kW and kWh throughout. DC delivery and battery storage are separate.
No third-party dependency and no network access at runtime.
"""
from collections import defaultdict
from dataclasses import dataclass
import heapq
import math
import os
import random
import statistics

EPS = 1e-8
DC_EFF = .96
BATTERY_EFF = .95
SLOT = 5.0
END = 1440.0


@dataclass(frozen=True)
class Scenario:
    id: str = 'baseline'
    label: str = '基准运行'
    multiplier: float = 1.
    balanced: bool = False
    concentrated: bool = False
    closed: str = ''
    grid_fraction: float = 1.


SCENARIOS = [
    Scenario(),
    Scenario('peak_fixed', '高峰压力 · 原站', 2., False, True),
    Scenario('peak_balanced', '高峰压力 · 邻站引导', 2., True, True),
    Scenario('outage', '站点故障 · 邻站引导', 1., True),
]


def percentile(values, p):
    if not values:
        return 0.
    v = sorted(values); x = (len(v)-1)*p; i = int(x)
    return v[i] + (v[min(i+1,len(v)-1)]-v[i])*(x-i)


def weighted(rng, items):
    target = rng.random()*sum(x[1] for x in items)
    for key, weight in items:
        target -= weight
        if target <= 0:
            return key
    return items[-1][0]


def requests(case, seed=20261015, multiplier=1., concentrated=False):
    """Same seed + same demand knobs produces identical requests across dispatch policies.

    Energy is exactly partitioned per site and category. Origin sampling preserves
    reconstructed OD proportions in expectation, not individual-grid exact totals.
    """
    rng = random.Random(seed)
    profile = list(enumerate(case['profile']))
    result = []
    groups = [(s['id'], s['daily_dc_kwh'], s['origins']) for s in case['sites']]
    if case['unassigned']:
        groups.append(('', sum(x[1] for x in case['unassigned']), case['unassigned']))
    for sid, energy, origins in groups:
        for category, fraction, mean, battery in [
            ('private', case['private_energy_share'], 30., 72.),
            ('taxi', 1-case['private_energy_share'], 40., 84.)]:
            remaining = energy*multiplier*fraction
            while remaining > EPS:
                kwh = min(remaining, mean*rng.uniform(.65, 1.35))
                remaining -= kwh
                origin = str(weighted(rng, origins))
                options = dict(case['origins'][origin]['options'])
                travel = options.get(sid, 0.)
                hour = int(weighted(rng, profile))
                arrival = hour*60+rng.random()*60
                if concentrated and 7 <= hour <= 9:
                    arrival = 8*60+rng.random()*45
                elif concentrated and 16 <= hour <= 20:
                    arrival = 18*60+rng.random()*60
                # Arrival SOC is chosen so the target fits. Origin SOC includes
                # the assumed primary-trip energy, at 20km/h, category-specific consumption.
                per_min = (20./60)*(.19 if category == 'private' else .20)
                arrival_battery = rng.uniform(.15, min(.45,.95-kwh*BATTERY_EFF/battery))*battery
                origin_battery = arrival_battery+travel*per_min
                result.append({'id': f'V{len(result)+1:05}', 'category': category,
                    'connector': 'GB/T' if rng.random()<.55 else 'CCS2',
                    'origin': origin, 'primary': sid, 'base_kwh': kwh,
                    'depart': arrival-travel, 'primary_arrival': arrival,
                    'deadline': arrival+(180 if category == 'private' else 60),
                    'patience': 30 if category == 'private' else 10,
                    'capacity_kwh': battery, 'origin_battery_kwh': origin_battery,
                    'target_battery_kwh': arrival_battery+kwh*BATTERY_EFF,
                    'travel_kwh_min': per_min, 'max_kw': 120.,
                    'plug_min': 2., 'hold_min': 5. if category=='private' else 2.})
    return result


def fair_share(limits, budget):
    """Water filling: cabinet power is shared, spare capacity is reassigned."""
    result = [0.]*len(limits)
    active = set(range(len(limits)))
    while active and budget>EPS:
        share = budget/len(active)
        fixed = [i for i in active if limits[i]-result[i] <= share+EPS]
        if not fixed:
            for i in active: result[i]+=share
            break
        for i in fixed:
            take=max(0.,limits[i]-result[i]); result[i]+=take; budget-=take; active.remove(i)
    return result


class Engine:
    def __init__(self, case, generated, scenario):
        self.case=case; self.scenario=scenario
        self.time=min([0.]+[r['depart'] for r in generated])
        self.heap=[]; self.sequence=0; self.events=[]
        self.cars={r['id']: dict(r, state='pending', site='', port='', battery_kwh=r['origin_battery_kwh'],
            delivered_kwh=0., requested_kwh=r['base_kwh'], energy_remaining=r['base_kwh'],
            timeline=[], segments=[], arrival=None, start=None, finished=None, release=None, outcome=None,
            detour_min=0., wait_min=None) for r in generated}
        self.sites={s['id']: dict(s, queue=[], inbound=set(), ports=[], online=True, dc_kwh=0., import_kwh=0.,
            peak_kw=0., max_queue=0, max_occupied=0, series=defaultdict(lambda: [0.]*360)) for s in case['sites']}
        for site in self.sites.values():
            site['ports']=[{'id': f'{site["id"]}:U{u+1}:P{p+1}', 'unit':u,
                'connector':connector, 'car':None} for u in range(site['units']) for p,connector in enumerate(site['connectors'])]
        self.grid_sites=defaultdict(list)
        for site in self.sites.values(): self.grid_sites[site['grid']].append(site)
        self.base_aux={}
        for grid,sites in self.grid_sites.items():
            limit=case['grids'][grid]['allowed_mva']*1000*case['grids'][grid]['power_factor']*scenario.grid_fraction
            aux=min(2.,limit/len(sites))
            for site in sites:
                self.base_aux[site['id']]=aux
                site['import_kwh']=aux*1800/60
                site['series']['import_kwh']=[aux*SLOT/60]*360
        self.max_errors={'cabinet_kw':0.,'grid_kw':0.,'battery_kwh':0.,'port_duplicates':0.}
        for car in self.cars.values(): self.push(car['depart'],'dispatch',car['id'])
        for t in range(0,1801,5): self.push(float(t),'sample',None)
        self.fault_site=scenario.closed
        if scenario.id=='outage' and not self.fault_site:
            self.fault_site=max(self.sites,key=lambda k:self.sites[k]['daily_dc_kwh'])
        if self.fault_site:
            for a,b in [(480.,660.),(960.,1140.)]:
                self.push(a,'fault',self.fault_site);self.push(b,'repair',self.fault_site)
        self.powers={};self.site_ac={};self.frames=[]
        self.charging=set();self.port_index={p['id']:p for s in self.sites.values() for p in s['ports']}
        self.initial_demand=sum(r['base_kwh'] for r in generated)

    def push(self,t,kind,data):
        self.sequence+=1;heapq.heappush(self.heap,(float(t),self.sequence,kind,data))

    def state(self,car,value):
        car['state']=value
        car['timeline'].append([round(self.time,6),value,car['site'],car['port']])

    def cap(self,car):
        soc=car['battery_kwh']/car['capacity_kwh']
        return car['max_kw']*(1. if soc<.8-EPS else .5 if soc<.9-EPS else .25)

    def allocate(self):
        self.powers={};self.site_ac={}
        proposed={}
        groups=defaultdict(list)
        for ident in sorted(self.charging):
            c=self.cars[ident];groups[(c['site'],self.port_index[c['port']]['unit'])].append(c)
        for (sid,_),active in groups.items():
            site=self.sites[sid]
            active.sort(key=lambda c:c['id'])
            values=fair_share([self.cap(c) for c in active],site['unit_kw'] if site['online'] else 0.)
            self.max_errors['cabinet_kw']=max(self.max_errors['cabinet_kw'],sum(values)-site['unit_kw'])
            for car,power in zip(active,values):proposed[car['id']]=power
        grid_dc=defaultdict(float)
        for ident,power in proposed.items():grid_dc[self.sites[self.cars[ident]['site']]['grid']]+=power
        for grid,sites in self.grid_sites.items():
            limit=self.case['grids'][grid]['allowed_mva']*1000*self.case['grids'][grid]['power_factor']*self.scenario.grid_fraction
            # Aux demand is a declared 2kW/site assumption. Under a grid outage,
            # disconnect/shed auxiliary loads explicitly instead of violating the limit.
            online=[s for s in sites if s['online']]
            aux=min(2.,limit/len(online)) if online else 0.
            dc=grid_dc[grid]
            factor=min(1.,max(0.,limit-len(online)*aux)*DC_EFF/dc) if dc>EPS else 1.
            for site in sites:
                ev=0.
                for port in site['ports']:
                    ident=port['car']
                    if ident in proposed:
                        self.powers[ident]=proposed[ident]*factor;ev+=self.powers[ident]
                self.site_ac[site['id']]=ev/DC_EFF+(aux if site['online'] else 0.)
                site['peak_kw']=max(site['peak_kw'],self.site_ac[site['id']])
            self.max_errors['grid_kw']=max(self.max_errors['grid_kw'],sum(self.site_ac[s['id']] for s in sites)-limit)
        self.ac_delta={sid:ac-self.base_aux[sid] for sid,ac in self.site_ac.items() if abs(ac-self.base_aux[sid])>EPS}

    def predicted_wait(self,site,connector):
        ports=[p for p in site['ports'] if p['connector']==connector]
        if not site['online'] or not ports:return 1e6
        busy=[]
        for p in ports:
            if not p['car']:busy.append(0.);continue
            c=self.cars[p['car']]
            busy.append(c['energy_remaining']/max(20.,self.powers.get(c['id'],75.))*60+2)
        waiting=sum(self.cars[i]['energy_remaining'] for i in site['queue'] if self.cars[i]['connector']==connector)
        waiting+=sum(self.cars[i]['requested_kwh'] for i in site['inbound'] if self.cars[i]['connector']==connector)
        return min(busy)+waiting/(75*len(ports))*60

    def dispatch(self,car):
        if not car['primary']:
            car['outcome']='planning_unassigned';car['release']=self.time;self.state(car,'unserved');return
        menu=dict(self.case['origins'][car['origin']]['options'])
        dest=car['primary'];travel=menu[dest]
        if self.scenario.balanced:
            choices=[]
            for sid,tau in menu.items():
                site=self.sites[sid]
                wait=self.predicted_wait(site,car['connector'])
                # Fair comparison: no anticipation of future arrivals or future faults.
                if tau<=travel+10 and self.time+tau<car['deadline'] and car['origin_battery_kwh']-tau*car['travel_kwh_min']>=.05*car['capacity_kwh']:
                    choices.append((tau+wait,sid,tau))
            if choices:_,dest,travel=min(choices)
        car['site']=dest;car['travel_min']=travel
        car['detour_min']=travel-menu[car['primary']]
        car['arrival_battery_kwh']=car['origin_battery_kwh']-travel*car['travel_kwh_min']
        car['requested_kwh']=max(0.,(car['target_battery_kwh']-car['arrival_battery_kwh'])/BATTERY_EFF)
        car['energy_remaining']=car['requested_kwh']
        self.sites[dest]['inbound'].add(car['id'])
        self.state(car,'travelling');self.push(self.time+travel,'arrive',car['id'])

    def free(self,car):
        self.charging.discard(car['id'])
        if car['port']:
            for p in self.sites[car['site']]['ports']:
                if p['id']==car['port']:
                    if p['car']!=car['id']:raise AssertionError('Port ownership mismatch')
                    p['car']=None;break
        if car['site'] and car['id'] in self.sites[car['site']]['queue']:
            self.sites[car['site']]['queue'].remove(car['id'])

    def terminal(self,car,reason):
        if car['outcome']:return
        if car['wait_min'] is None and car['arrival'] is not None:
            car['censored_wait_min']=self.time-car['arrival']
        self.free(car);car['outcome']=reason;car['release']=self.time
        self.state(car,'completed' if reason=='completed' else 'unserved')

    def admit(self):
        for site in self.sites.values():
            if not site['queue']:continue
            if site['online']:
                for port in site['ports']:
                    if port['car']:continue
                    ident=next((i for i in site['queue'] if self.cars[i]['connector']==port['connector']
                        and self.time+self.cars[i]['plug_min']<self.cars[i]['deadline']-EPS),None)
                    if ident:
                        car=self.cars[ident];site['queue'].remove(ident)
                        port['car']=ident;car['port']=port['id'];car['wait_min']=self.time-car['arrival']
                        self.state(car,'connecting');self.push(self.time+car['plug_min'],'ready',ident)
            site['max_queue']=max(site['max_queue'],len(site['queue']))
            site['max_occupied']=max(site['max_occupied'],sum(bool(p['car']) for p in site['ports']))

    def external(self,kind,ident):
        if kind=='sample':return
        if kind in ('fault','repair'):
            self.sites[ident]['online']=kind=='repair'
            self.events.append({'time':self.time,'kind':kind,'site':ident});return
        car=self.cars[ident]
        if car['outcome']:return
        if kind=='dispatch':self.dispatch(car)
        elif kind=='arrive':
            self.sites[car['site']]['inbound'].discard(ident)
            car['arrival']=self.time;car['battery_kwh']=car['arrival_battery_kwh']
            if car['battery_kwh']<0:
                self.terminal(car,'travel_energy');return
            self.sites[car['site']]['queue'].append(ident);self.state(car,'queued')
            self.push(min(car['deadline'],self.time+car['patience']),'patience',ident)
            self.push(car['deadline'],'deadline',ident)
        elif kind=='ready' and car['state']=='connecting':
            car['start']=self.time;self.state(car,'charging');self.charging.add(ident)
        elif kind=='patience' and car['state']=='queued':
            self.terminal(car,'deadline' if self.time>=car['deadline']-EPS else 'abandoned')
        elif kind=='deadline':self.terminal(car,'completed' if car['energy_remaining']<=1e-6 else 'deadline')
        elif kind=='release':self.terminal(car,'completed')

    def integrate(self,new_time):
        dt=new_time-self.time
        if dt< -EPS:raise AssertionError('Clock moved backwards')
        site_dc=defaultdict(float)
        for ident,power in self.powers.items():
            if power<=EPS:continue
            car=self.cars[ident];e=power*dt/60
            old=car['battery_kwh'];car['battery_kwh']+=e*BATTERY_EFF
            car['delivered_kwh']+=e;car['energy_remaining']=max(0.,car['requested_kwh']-car['delivered_kwh'])
            site_dc[car['site']]+=power
            segment=[round(self.time,6),round(new_time,6),round(power,6),round(old/car['capacity_kwh'],8),round(car['battery_kwh']/car['capacity_kwh'],8)]
            if car['segments'] and abs(car['segments'][-1][1]-segment[0])<1e-5 and abs(car['segments'][-1][2]-segment[2])<1e-5:
                car['segments'][-1][1]=segment[1];car['segments'][-1][4]=segment[4]
            elif dt>EPS:car['segments'].append(segment)
            self.max_errors['battery_kwh']=max(self.max_errors['battery_kwh'],-car['battery_kwh'],car['battery_kwh']-car['capacity_kwh'])
        for sid in sorted(set(site_dc)|set(self.ac_delta)):
            site=self.sites[sid]
            dc=site_dc[sid];ac=self.ac_delta.get(sid,0.)
            site['dc_kwh']+=dc*dt/60;site['import_kwh']+=ac*dt/60
            a=self.time
            while a<new_time-EPS:
                slot=max(0,int(a//SLOT));b=min(new_time,(slot+1)*SLOT)
                if a<0:b=min(new_time,0.)
                if b<=a+EPS:break
                if a>=0 and slot<len(site['series']['dc_kwh']):
                    site['series']['dc_kwh'][slot]+=dc*(b-a)/60
                    site['series']['import_kwh'][slot]+=ac*(b-a)/60
                    site['series']['queue'][slot]=max(site['series']['queue'][slot],len(site['queue']))
                    site['series']['occupied'][slot]=max(site['series']['occupied'][slot],sum(bool(p['car']) for p in site['ports']))
                a=b

    def run(self):
        loops=0
        while self.heap:
            self.admit();self.allocate()
            next_time=self.heap[0][0]
            for ident,power in self.powers.items():
                if power<=EPS:continue
                car=self.cars[ident]
                energy=car['energy_remaining']
                for fraction in (.8,.9):
                    delta=(fraction*car['capacity_kwh']-car['battery_kwh'])/BATTERY_EFF
                    if delta>EPS:energy=min(energy,delta)
                next_time=min(next_time,self.time+max(EPS,energy/power*60))
            self.integrate(next_time);self.time=next_time
            # Finish charging first at exact ties, before departure deadlines.
            for ident in list(self.powers):
                car=self.cars[ident]
                if car['state']=='charging' and car['energy_remaining']<=1e-7:
                    car['finished']=self.time;self.state(car,'finished');self.charging.discard(ident)
                    self.push(min(car['deadline'],self.time+car['hold_min']),'release',ident)
            sample=False
            while self.heap and self.heap[0][0]<=self.time+EPS:
                _,_,kind,ident=heapq.heappop(self.heap);self.external(kind,ident);sample|=kind=='sample'
            self.admit()
            if sample:
                self.frames.append([round(self.time,4),sum(len(s['queue']) for s in self.sites.values()),
                    sum(bool(p['car']) for s in self.sites.values() for p in s['ports']),
                    sum(c['outcome']=='completed' for c in self.cars.values()),
                    round(sum(s['dc_kwh'] for s in self.sites.values()),4)])
            loops+=1
            if os.environ.get('MOS_SIM_PROGRESS') and loops%5000==0:
                print(f'events={loops} minute={self.time:.8f} heap={len(self.heap)} active={len(self.powers)}',flush=True)
            if loops>200000:raise RuntimeError('Event loop limit exceeded')
        if any(c['outcome'] is None for c in self.cars.values()):raise AssertionError('Unfinished request')
        return self.output(loops)

    def output(self,loops):
        cars=list(self.cars.values());dc=sum(c['delivered_kwh'] for c in cars)
        required=sum(c['requested_kwh'] for c in cars)
        remaining=sum(c['energy_remaining'] for c in cars)
        waits=[c['wait_min'] for c in cars if c['wait_min'] is not None]
        count=Counter(c['outcome'] for c in cars)
        series={}
        site_rows=[]
        for site in self.sites.values():
            members=[c for c in cars if c['site']==site['id']]
            sw=[c['wait_min'] for c in members if c['wait_min'] is not None]
            # 24h calendar energy is distinct from the tail-drained request cohort.
            daily_dc=sum(site['series']['dc_kwh'][:288])
            site_rows.append({'id':site['id'],'label':site['label'],'units':site['units'],
                'ports':len(site['ports']),'requests':len(members),
                'completed':sum(c['outcome']=='completed' for c in members),
                'failed':sum(c['outcome'] not in (None,'completed') for c in members),
                'wait_mean_min':statistics.mean(sw) if sw else 0.,'wait_p95_min':percentile(sw,.95),
                'wait_sample_count':len(sw),'dc_kwh':site['dc_kwh'],'import_kwh':site['import_kwh'],
                'calendar_dc_kwh':daily_dc,'energy_utilization_24h':daily_dc/(site['units']*150*24),
                'queue_max':site['max_queue'],'occupied_max':site['max_occupied'],'peak_import_kw':site['peak_kw']})
            series[site['id']]={k:[round(x,5) for x in v] for k,v in site['series'].items()}
        residuals={'energy_conservation_kwh':abs(required-dc-remaining),
            'station_vehicle_energy_kwh':abs(dc-sum(s['dc_kwh'] for s in self.sites.values())),**self.max_errors}
        # Unique occupied ownership is enforced on every admission/release; verify
        # intervals independently below, rather than checking an empty final state.
        intervals=defaultdict(list)
        for car in cars:
            occupied=[x[0] for x in car['timeline'] if x[1]=='connecting']
            if occupied:intervals[car['port']].append((occupied[0],car['release']))
        overlap=0.
        for values in intervals.values():
            ordered=sorted(values)
            for a,b in zip(ordered,ordered[1:]):overlap=max(overlap,a[1]-b[0])
        residuals['port_overlap_min']=overlap
        passed=all(v<=1e-5 for v in residuals.values())
        admitted=sum(c['start'] is not None for c in cars)
        summary={'requests':len(cars),'admitted':admitted,'completed':count['completed'],
            'outcomes':dict(count),'base_demand_kwh':self.initial_demand,'route_adjusted_demand_kwh':required,
            'delivered_dc_kwh':dc,'unserved_kwh':remaining,
            'import_kwh':sum(s['import_kwh'] for s in self.sites.values()),
            'served_energy_fraction':dc/required if required else 0.,
            'completed_request_fraction':count['completed']/len(cars) if cars else 0.,
            'wait_sample_count':len(waits),'wait_mean_min':statistics.mean(waits) if waits else 0.,
            'wait_p95_min':percentile(waits,.95),'wait_over_10_count':sum(w>10 for w in waits),
            'zero_wait_fraction_of_admitted':sum(w<=EPS for w in waits)/len(waits) if waits else 0.,
            'diverted':sum(bool(c['site']) and c['site']!=c['primary'] for c in cars),
            'detour_minutes_total':sum(c['detour_min'] for c in cars),
            'tail_end_min':self.time,'loops':loops,
            'energy_margin_RUB':dc*20-sum(s['import_kwh'] for s in self.sites.values())*8,
            'margin_note':'给定20/8 RUB/kWh下的交付收入减购电；未扣运维/投资，不是项目利润或回收期。'}
        public=[]
        for car in cars:
            public.append({k:v for k,v in car.items() if k not in ('battery_kwh','energy_remaining')})
        return {'schema':'mos-replay-1','scenario':self.scenario.__dict__,'fault_site':self.fault_site,
            'summary':summary,'checks':{'passed':passed,'residuals':residuals},
            'sites':site_rows,'series':series,'frames':self.frames,'vehicles':public,'events':self.events}


def simulate(case, scenario=None, seed=20261015, generated=None):
    scenario=scenario or Scenario()
    if not .1<=scenario.multiplier<=3 or not 0<=scenario.grid_fraction<=1:
        raise ValueError('Demand multiplier must be 0.1..3 and grid fraction 0..1')
    if scenario.closed and scenario.closed not in {s['id'] for s in case['sites']}:
        raise ValueError('Unknown closed station')
    generated=generated if generated is not None else requests(case,seed,scenario.multiplier,scenario.concentrated)
    result=Engine(case,generated,scenario).run()
    result['seed']=seed
    if not result['checks']['passed']:raise AssertionError(result['checks'])
    return result


from collections import Counter  # kept stdlib-only for standalone launch
