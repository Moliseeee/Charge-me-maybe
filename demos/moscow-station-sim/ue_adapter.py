"""Adapt the *same* event records to the existing UE5 native demo.

Display aliases s0..s198 always retain the original OSM IDs. Twelve display
tiles aggregate the 2503 original demand cells, without changing any demand.
No Harbin geometry, bus schedule, PV or ESS is reused as Moscow evidence.
"""
import argparse
import hashlib
import json
import math
import sqlite3
from pathlib import Path

HERE = Path(__file__).resolve().parent
BOUNDS = (37.30, 55.55, 37.90, 55.95)


def read(p):
    return json.loads(Path(p).read_text(encoding='utf-8'))


def save(p, v):
    Path(p).parent.mkdir(parents=True, exist_ok=True)
    Path(p).write_text(json.dumps(v, ensure_ascii=False, allow_nan=False, separators=(',', ':')), encoding='utf-8')


def xy(lon, lat):
    return [round((lon-37.6)*111320*math.cos(math.radians(55.75)), 3), round((lat-55.75)*110574, 3)]


def tile(lon, lat):
    return min(2, max(0, int((lat-55.55)/(.4/3))))*4+min(3, max(0, int((lon-37.3)/.15)))


def aliases(case):
    return {s['id']: f's{i}' for i, s in enumerate(case['sites'])}


def make_scene(case, gpkg, pbf=None):
    from shapely import from_wkb
    from shapely.geometry import box
    extent = box(*BOUNDS)
    scene = dict(schema_version=1, city='Moscow', title='MOSCOW / 199站运行仿真',
                 anchor_wgs84=[37.6, 55.75], projection={'kind': 'local_equirectangular', 'units': 'metres'},
                 zones=[], roads=[], buildings=[], sites=[], routes={}, bus_route={'points': []},
                 attribution='© OpenStreetMap contributors / ODbL; 站内布局和高度为示意',
                 scope='199站原方案；2503个需求网格聚合为12个显示片区；OD连线仅示意，非实测车辆轨迹。',
                 render_meshes={'roof_triangles': {}})
    for row in range(3):
        for col in range(4):
            x0,y0=37.3+col*.15,55.55+row*.4/3
            poly=[xy(x0,y0),xy(x0+.15,y0),xy(x0+.15,y0+.4/3),xy(x0,y0+.4/3),xy(x0,y0)]
            scene['zones'].append(dict(id=row*4+col, region=row, name=f'显示片区 {row*4+col+1:02}', centre=xy(x0+.075,y0+.4/6), polygon=poly))
    aid=aliases(case)
    for s in case['sites']:
        scene['sites'].append(dict(id=aid[s['id']],osm_id=s['id'],name=s['label'],owner='E',centre=xy(s['lon'],s['lat']),zone=tile(s['lon'],s['lat'])))
    # The saved municipal OSM GeoPackage is a visual context, not the source
    # of the planning road-time matrix. Keep this distinction in provenance.
    c=sqlite3.connect(str(gpkg))
    widths={'motorway':18,'trunk':16,'primary':14,'secondary':11,'tertiary':9,'residential':6,'service':4}
    for blob,oid,name,hw in c.execute('select geom,osm_id,name,highway from roads_motor_candidate'):
        # GeoPackage header: envelope indicator selects 0/32/48/48/64 bytes.
        off=8+{0:0,1:32,2:48,3:48,4:64}[(blob[3]>>1)&7]
        geom=from_wkb(blob[off:])
        if not geom.intersects(extent):continue
        cut=geom.intersection(extent)
        parts=list(cut.geoms) if hasattr(cut,'geoms') else [cut]
        for k,g in enumerate(parts):
            if g.geom_type!='LineString' or len(g.coords)<2:continue
            points=[xy(*p[:2]) for p in g.coords]
            major={'motorway','trunk','primary','secondary','tertiary','primary_link','trunk_link','secondary_link','tertiary_link'}
            x,y=points[0]
            if hw not in major and not any(abs(x-t['centre'][0])<180 and abs(y-t['centre'][1])<180 for t in scene['sites']):continue
            scene['roads'].append(dict(id=f'way/{oid}/{k}',name=name or '',type=hw,width=widths.get(hw,5),points=points))
    c.close()
    if pbf:
        import osmium
        from shapely.geometry import Polygon
        # Buildings within the study rectangle are real OSM footprints. Height
        # falls back to 12m explicitly; no claimed surveyed height or texture.
        class Buildings(osmium.SimpleHandler):
            def way(self,w):
                if not w.tags.get('building') or not w.is_closed():return
                try:points=[(n.lon,n.lat) for n in w.nodes]
                except osmium.InvalidLocationError:return
                if not points or not (37.3<=points[0][0]<=37.9 and 55.55<=points[0][1]<=55.95):return
                # Avoid an entire metropolitan building mesh at city scale.
                # Keep real context within 180m of every selected site.
                if not any(abs(points[0][0]-s['lon'])<.003 and abs(points[0][1]-s['lat'])<.0017 for s in case['sites']):return
                if len(points)>60:return
                h=12.
                try:h=float(w.tags.get('height','').replace(' m',''))
                except ValueError:
                    try:h=float(w.tags.get('building:levels','4'))*3
                    except ValueError:pass
                poly=Polygon(points)
                if not poly.is_valid:return
                # Ear clipping avoids falsely filling concave courtyard roofs.
                coords=[xy(*p) for p in points[:-1]]
                from labroof import triangulate
                roof=triangulate(coords)
                if not roof:return
                ident=f'way/{w.id}'
                scene['buildings'].append(dict(id=ident,points=coords+[coords[0]],height=max(3,min(100,h)),height_source='OSM tag or declared 12m/3m-per-level fallback'))
                scene['render_meshes']['roof_triangles'][ident]=roof
        b=Buildings();b.apply_file(str(pbf),locations=True)
    scene['provenance']={'case_sha256':hashlib.sha256((HERE/'data/case.json').read_bytes()).hexdigest(), 'roads_source':Path(gpkg).name, 'roads_sha256':hashlib.file_digest(open(gpkg,'rb'),'sha256').hexdigest(), 'buildings_source':Path(pbf).name if pbf else None, 'roads_display_scope':'major roads plus local access within 180m of selected stations', 'buildings_sha256':hashlib.file_digest(open(pbf,'rb'),'sha256').hexdigest() if pbf else None, 'buildings_scope':'OSM footprints near selected stations; not complete city mesh', 'routes':'straight origin-to-site schematic only; durations from archived road-time matrix'}
    return scene


def convert(case, raw, scene):
    aid=aliases(case); n=336
    zeros=lambda:[0.]*n
    sites={};stations={};flows=[];routes={};cross=[[0.]*3 for _ in range(3)]
    zones={str(i):dict(demand=0,served=0,destinations={},**{k:zeros() for k in ('arrivals','served_requests','unserved_requests','demand_kwh','unserved_kwh')}) for i in range(12)}
    faults={}
    for e in raw['events']:
        faults.setdefault(e['site'],[]).append(e)
    for s in case['sites']:
        key=aid[s['id']];series=raw['series'][s['id']];ports=s['units']*2
        a=dict(active=True,grid_ready=True,guns={'fast':ports,'slow':0},ordered={'fast':ports,'slow':0},grid_capacity=s['units']*150/.96+2,pv=0,ess=0,completed_projects=[])
        site=dict(assets=a,owner='E',osm_id=s['id'],grid_name=s['grid'],units=s['units'],construction_state='199站固定建设方案',faults=faults.get(s['id'],[]))
        for k in ('ev','grid','pv','soc','charge','discharge','waiting','public_occupied','bus_reserved','arrivals','completed','completed_kwh','peak'):site[k]=zeros()
        for i in range(60):
            # Five-minute integrated energy -> half-hour mean power.
            site['ev'][i]=sum(series['dc_kwh'][i*6:i*6+6])*2
            site['grid'][i]=sum(series['import_kwh'][i*6:i*6+6])*2
        sites[key]=site
        bays=[dict(id=f'{key}_u{u}_p{p}',label=f'U{u:02}·P{p}',kind='fast',power_kw=150,connector_count=1,unit_id=f'U{u:02}',unit_shared_kw=150,connector=case['sites'][int(key[1:])]['connectors'][p-1]) for u in range(1,s['units']+1) for p in (1,2)]
        stations[key]=dict(site_id=key,label=s['label']+' / '+s['id'],source='199站统一离散事件记录；合成需求；双枪共享150kW；SOC/功率逐段积分。',operational=True,layout=dict(fast_count=ports,slow_count=0,bus_bay_count=0,queue_capacity=16,grid_capacity_kw=a['grid_capacity'],canopy=True),bays=bays,vehicles=[],faults=faults.get(s['id'],[]))
    for v in raw['vehicles']:
        origin=case['origins'].get(v['origin'])
        z=str(tile(origin['lon'],origin['lat'])) if origin else '0';bucket=min(335,int(v['depart']/30)); zd=zones[z]
        zd['demand']+=1;zd['arrivals'][bucket]+=1;zd['demand_kwh'][bucket]+=v['requested_kwh']
        if v['outcome']=='completed':zd['served']+=1;zd['served_requests'][bucket]+=1
        else:zd['unserved_requests'][bucket]+=1
        zd['unserved_kwh'][bucket]+=max(0,v['requested_kwh']-v['delivered_kwh'])
        key=aid.get(v['site'])
        if not key:continue
        t=v.get('arrival',v['primary_arrival']);site=sites[key];site['arrivals'][min(335,int(t/30))]+=1
        if v['outcome']=='completed':
            site['completed'][min(335,int(v['finished']/30))]+=1
            site['completed_kwh'][min(335,int(v['finished']/30))]+=v['delivered_kwh']
            zd['destinations'][key]=zd['destinations'].get(key,0)+1
        start=v.get('start'); release=v.get('release',t); end=v.get('finished')
        admitted=start is not None
        enter=start-v['plug_min'] if admitted else release
        # Waiting requests without an assigned physical gun are explicit rows;
        # the native model must never occupy a dummy bay for these requests.
        port=v.get('port','');bay=''
        if port:
            u,p=port.rsplit(':',2)[1:];bay=f'{key}_{u.lower()}_{p.lower()}'
        row=dict(id=v['id'],bay_id=bay,category=v['category'],connector=v['connector'],arrival_min=t,enter_min=enter,start_min=start if admitted else release,end_min=end if end is not None else release,leave_min=release,initial_kwh=v.get('arrival_battery_kwh',v['origin_battery_kwh']),battery_kwh=v['capacity_kwh'],delivered_kwh=v['delivered_kwh']*.95,dc_kwh=v['delivered_kwh'],power_kw=v['max_kw'],wait_min=(enter-t),segments=v['segments'],outcome=v['outcome'],unserved=not admitted)
        stations[key]['vehicles'].append(row)
        for i in range(60):
            minute=i*30
            if t<=minute<enter:site['waiting'][i]+=1
            if admitted and enter<=minute<release:site['public_occupied'][i]+=1
        if origin:
            route=f'{v["origin"]}:{key}'
            s=case['sites'][int(key[1:])]
            routes[route]={'points':[xy(origin['lon'],origin['lat']),xy(s['lon'],s['lat'])], 'schematic':True}
            flows.append(dict(request=v['id'],origin=int(z),site=key,start=v['depart'],end=t,amount=1,route=route))
            cross[int(z)//4][tile(s['lon'],s['lat'])//4]+=1
    su=raw['summary']
    replay=dict(schema_version=2,moscow=True,plan=raw['scenario']['id'],node='root',mode='coordinated',parameters={'multiplier':raw['scenario']['multiplier'],'closed':None,'pv_on':False,'ess_on':False},summary=dict(demand=su['requests'],served=su['completed'],unserved=su['requests']-su['completed'],request_service_rate=su['completed_request_fraction'],requested_kwh=su['route_adjusted_demand_kwh'],served_kwh=su['delivered_dc_kwh'],energy_service_rate=su['served_energy_fraction']),mos_summary=su,zones=zones,sites=sites,feeders={},bus={'events':[],'feasible':True},flows=flows,sessions=[],cross_region=[[i,j,cross[i][j]] for i in range(3) for j in range(3)],checks=raw['checks'],station_pack={'stations':stations},source_commit=raw['source_commit'],case_sha256=raw['case_sha256'],engine_sha256=raw['engine_sha256'])
    return replay,routes


def main():
    p=argparse.ArgumentParser();p.add_argument('--output',type=Path,required=True);p.add_argument('--gpkg',type=Path);p.add_argument('--pbf',type=Path);args=p.parse_args()
    case=read(HERE/'data/case.json');args.output.mkdir(parents=True,exist_ok=True)
    scene=make_scene(case,args.gpkg,args.pbf) if args.gpkg else read(args.output/'scene.json')
    for ident in ('baseline','peak_fixed','peak_balanced','outage'):
        replay,routes=convert(case,read(HERE/f'results/{ident}.json'),scene)
        scene['routes'].update(routes);save(args.output/f'replay_{ident}_root.json',replay)
    save(args.output/'scene.json',scene)
    # Layouts are generated only by the independently checked placement tool.
    # An unvalidated plot at the source point can intersect a real building.
    print('Run place_ue_stations.py on the UE lab to generate checked station placements.')
    save(args.output/'adapter-provenance.json',dict(stations=199,units=347,ports=694,original_cells=2503,display_tiles=12,source_commit=case['source_commit'],scope=scene['scope'],roads=len(scene['roads']),buildings=len(scene['buildings'])))
    print('UE native inputs ready:',args.output,len(scene['roads']),'roads',len(scene['buildings']),'buildings')


if __name__=='__main__':main()
