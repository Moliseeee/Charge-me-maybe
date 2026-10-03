"""Extract actual OSM geometry. Scenario facility attributes are kept separate.

Restores the legacy 800 m grid using its node-weighted projection latitude;
centroids are NOT used as polygon centres. Driving edges come from OSM ways,
never from the pre-existing grid-adjacency CSV.
"""
import csv
import math
from collections import defaultdict
from pathlib import Path

import networkx as nx
import numpy as np
import osmium
import rasterio
from rasterio.features import geometry_mask
from shapely.geometry import Polygon, Point, LineString, box, mapping
from shapely.ops import transform

from .common import ROOT, REPO, OUT, save, sha256

ANCHOR = (126.67769264285714, 45.7542875)


def clip_display_roads(roads,extent):
    output=[]
    for road in roads:
        shape=LineString(road['points']).intersection(extent)
        parts=list(shape.geoms) if shape.geom_type in ('MultiLineString','GeometryCollection') else [shape]
        for i,part in enumerate(parts):
            if part.geom_type!='LineString' or part.length<.05: continue
            output.append(dict(road,id=road['id']+f'/clip{i}',points=[list(p) for p in part.coords],source_way=road.get('source_way',road['id'])))
    return output

R = 6371000.0
SPEED = {'motorway': 70, 'motorway_link': 35, 'trunk': 50, 'trunk_link': 30,
         'primary': 40, 'primary_link': 25, 'secondary': 35, 'secondary_link': 25,
         'tertiary': 30, 'tertiary_link': 20, 'unclassified': 25,
         'residential': 20, 'living_street': 10, 'service': 10}


class Extractor(osmium.SimpleHandler):
    def __init__(self, xy, region):
        super().__init__()
        self.xy, self.region = xy, region
        self.ways, self.buildings, self.parking, self.poi = [], [], [], []

    def way(self, way):
        tags = dict(way.tags)
        if not any(k in tags for k in ('highway', 'building', 'amenity', 'landuse', 'natural')):
            return
        try:
            ll = [(n.lon, n.lat) for n in way.nodes]
            coords = [self.xy(*p) for p in ll]
        except (osmium.InvalidLocationError, RuntimeError):
            return
        if len(coords) < 2 or not any(self.region.contains(Point(p)) for p in coords):
            return
        base = {'osm_id': f'way/{way.id}', 'name': tags.get('name', ''),
                'points': coords, 'tags': tags}
        if tags.get('highway') in SPEED and tags.get('access') not in ('no', 'private'):
            if tags.get('motor_vehicle', tags.get('vehicle')) not in ('no', 'private'):
                base['node_ids'] = [int(n.ref) for n in way.nodes]
                self.ways.append(base)
        if len(coords) >= 4 and coords[0] == coords[-1]:
            shape = Polygon(coords)
            if not shape.is_valid:
                shape = shape.buffer(0)
            if shape.is_empty or shape.geom_type != 'Polygon':
                return
            base = dict(base, area_m2=shape.area)
            if tags.get('building') and tags['building'] != 'no':
                self.buildings.append(base)
            if tags.get('amenity') == 'parking':
                base['centre'] = list(shape.representative_point().coords[0])
                self.parking.append(base)

    def node(self, node):
        tags = dict(node.tags)
        if tags.get('amenity') not in ('parking', 'charging_station', 'bus_station',
                                      'hospital', 'school', 'university'):
            return
        p = self.xy(node.location.lon, node.location.lat)
        if self.region.contains(Point(p)):
            record = {'osm_id': f'node/{node.id}', 'name': tags.get('name', ''),
                      'centre': list(p), 'tags': tags}
            self.poi.append(record)
            if tags.get('amenity') == 'parking':
                self.parking.append(record)


def build(pbf=None):
    pbf = Path(pbf or ROOT / 'data/raw/heilongjiang-261002.osm.pbf')
    rows = list(csv.DictReader((REPO / 'data/harbin/taz/Harbin_taz_node.csv').open(encoding='utf-8')))
    lat0 = sum(float(r['y']) * int(r['n_nodes']) for r in rows) / sum(int(r['n_nodes']) for r in rows)
    factor = math.pi / 180 * R
    xscale = factor * math.cos(math.radians(lat0))
    ox, oy = ANCHOR[0] * xscale, ANCHOR[1] * factor
    xy = lambda lon, lat: (lon * xscale - ox, lat * factor - oy)
    ll = lambda x, y, z=None: (np.asarray(x) / xscale + ANCHOR[0], np.asarray(y) / factor + ANCHOR[1])
    cells = {}
    for row in rows:
        cx, cy = int(float(row['x']) * xscale // 800), int(float(row['y']) * factor // 800)
        polygon = box(cx * 800 - ox, cy * 800 - oy, (cx + 1) * 800 - ox, (cy + 1) * 800 - oy)
        if polygon.distance(Point(0, 0)) < 6000:
            cells[(cx, cy)] = {'legacy_taz_id': int(row['taz_id']), 'polygon': polygon,
                               'centroid': xy(float(row['x']), float(row['y']))}
    extract = Extractor(xy, box(-8000, -8000, 8000, 8000))
    # libosmium's Windows filename conversion does not support this workspace's
    # Chinese path on every build. Python handles the path; libosmium reads bytes.
    extract.apply_buffer(pbf.read_bytes(), 'pbf', locations=True)
    graph = nx.DiGraph()
    positions, roads = {}, []
    for way in extract.ways:
        tags = way['tags']
        try:
            speed = min(80., float(tags.get('maxspeed', SPEED[tags['highway']]).split()[0]))
        except (ValueError, AttributeError):
            speed = float(SPEED[tags['highway']])
        speed = max(5., speed)
        oneway = tags.get('oneway', 'yes' if tags.get('junction') == 'roundabout' else 'no')
        try:
            width = min(28., max(4., float(tags.get('lanes', 2)) * 3.2))
        except ValueError:
            width = 6.4
        roads.append({'id': way['osm_id'], 'name': way['name'], 'points': way['points'],
                      'type': tags['highway'], 'width': width, 'oneway': oneway,
                      'speed_kmh': speed, 'speed_source': 'OSM' if 'maxspeed' in tags else 'scenario_default'})
        for u, v, p, q in zip(way['node_ids'][:-1], way['node_ids'][1:], way['points'][:-1], way['points'][1:]):
            positions[u], positions[v] = p, q
            length = math.dist(p, q)
            if length < .001:
                continue
            directions = [(u, v)] if oneway in ('yes', '1', 'true') else [(v, u)] if oneway == '-1' else [(u, v), (v, u)]
            for a, b in directions:
                minutes = length / (speed * 1000 / 60)
                if not graph.has_edge(a, b) or graph[a][b]['minutes'] > minutes:
                    graph.add_edge(a, b, minutes=minutes, length=length, way=way['osm_id'])
    component = max(nx.strongly_connected_components(graph), key=len)
    graph = graph.subgraph(component).copy()
    positions = {n: positions[n] for n in graph}
    cell_for = lambda p: (int((p[0] + ox) // 800), int((p[1] + oy) // 800))
    adjacency = nx.Graph()
    for u, v in graph.edges:
        a, b = cell_for(positions[u]), cell_for(positions[v])
        # Shared sides only: a point touching at a corner is not a connected area.
        if a in cells and b in cells and abs(a[0]-b[0])+abs(a[1]-b[1]) == 1:
            adjacency.add_edge(a, b)
    start = min(adjacency, key=lambda c: cells[c]['polygon'].distance(Point(0, 0)))
    chosen = [start]
    while len(chosen) < 12:
        frontier = {v for u in chosen for v in adjacency[u]} - set(chosen)
        if not frontier:
            raise RuntimeError('Cannot obtain twelve road-connected legacy cells; conditions unchanged.')
        chosen.append(min(frontier, key=lambda c: (cells[c]['polygon'].centroid.distance(Point(0, 0)), c)))
    chosen.sort()
    cindex = {c: i for i, c in enumerate(chosen)}
    from shapely.ops import unary_union
    footprint = unary_union([cells[c]['polygon'] for c in chosen])
    context = footprint.buffer(450)
    from scipy.spatial import cKDTree
    node_ids = list(positions)
    coordinates = np.asarray([positions[n] for n in node_ids])
    tree = cKDTree(coordinates)
    nearest = lambda p: node_ids[int(tree.query(p)[1])]
    zones = []
    with rasterio.open(REPO / 'data/harbin/population/harbin_pop_2020.tif') as src:
        raster = src.read(1, masked=True)
        for c in chosen:
            item = cells[c]
            poly = item['polygon']
            geom = transform(ll, poly)
            if str(src.crs) != 'EPSG:4326':
                from rasterio.warp import transform_geom
                geom = transform_geom('EPSG:4326', src.crs, mapping(geom))
            else:
                geom = mapping(geom)
            mask = geometry_mask([geom], raster.shape, src.transform, invert=True)
            pop = float(np.ma.sum(np.ma.masked_where(~mask, raster)))
            if not math.isfinite(pop):
                pop = 0.
            node = nearest(item['centroid'])
            zones.append({'id': cindex[c], 'legacy_taz_id': item['legacy_taz_id'],
                          'name': f"小区 {item['legacy_taz_id']}", 'centre': list(item['centroid']),
                          'polygon': list(map(list, poly.exterior.coords)), 'road_node': node,
                          'population_2020': pop, 'area_m2': poly.area,
                          'boundary': any(n not in chosen for n in adjacency[c])})
    parks = []
    for item in extract.parking:
        p = item['centre']
        c = cell_for(p)
        if c not in cindex or item['tags'].get('access') in ('no', 'private'):
            continue
        # Node records enclosed by a polygon parking record refer to the same site.
        if item['osm_id'].startswith('node/') and any('points' in a and Polygon(a['points']).covers(Point(p)) for a in extract.parking):
            continue
        n = nearest(p)
        distance = math.dist(positions[n], p)
        if distance > 200:
            continue
        parks.append(dict(item, zone=cindex[c], road_node=n, connector_m=distance,
                          entrance_source='nearest permitted road node; connector assumed',
                          access_source='OSM access tag; construction permission not verified'))
    if len(parks) < 6:
        raise RuntimeError(f'Only {len(parks)} eligible parking records; will not invent real parking sites.')
    sites = []
    pool = sorted(parks, key=lambda p: p['osm_id'])
    for index in range(6):
        candidate = min(pool, key=lambda p: math.dist(p['centre'], (0,0))) if index == 0 else max(
            pool, key=lambda p: min(math.dist(p['centre'], s['centre']) for s in sites))
        pool.remove(candidate)
        sites.append(dict(candidate, id=f's{index}', name=f"{'情景既有站' if index < 3 else '新建候选'} {index+1}",
                          facility_status_source='scenario', owner=['E','E','F','N','N','N'][index]))
    routes = {}
    for zone in zones:
        distances, paths = nx.single_source_dijkstra(graph, zone['road_node'], weight='minutes')
        for site in sites:
            route = paths[site['road_node']]
            points = [list(positions[n]) for n in route]
            points += [site['centre']]
            routes[f"{zone['id']}:{site['id']}"] = {'minutes': distances[site['road_node']] + site['connector_m']/1000/10*60,
                 'points': points, 'metres': sum(math.dist(a,b) for a,b in zip(points[:-1], points[1:])),
                 'connector_assumed': True}
    site_routes = {}
    for origin in sites:
        distances, paths = nx.single_source_dijkstra(graph, origin['road_node'], weight='minutes')
        for destination in sites:
            pts = [origin['centre']] + [list(positions[n]) for n in paths[destination['road_node']]] + [destination['centre']]
            site_routes[f"{origin['id']}:{destination['id']}"] = {
                'points': pts, 'minutes': distances[destination['road_node']] + (origin['connector_m']+destination['connector_m'])/1000/10*60,
                'metres':sum(math.dist(a,b) for a,b in zip(pts[:-1],pts[1:]))}
    buses = []
    bus_nodes = [sites[0]['road_node'], sites[1]['road_node'], sites[2]['road_node'], sites[0]['road_node']]
    for u,v in zip(bus_nodes[:-1], bus_nodes[1:]):
        path = nx.shortest_path(graph,u,v,weight='minutes')
        buses += [list(positions[n]) for n in path][int(bool(buses)):]
    buildings = []
    for b in extract.buildings:
        poly = Polygon(b['points'])
        if not context.intersects(poly):
            continue
        tags = b['tags']
        source = 'scenario_height'
        try:
            if 'height' in tags:
                height = float(tags['height'].replace('m','').strip()); source = 'OSM_height'
            elif 'building:levels' in tags:
                height = float(tags['building:levels']) * 3.; source = 'OSM_levels_times_3m'
            else:
                height = 9. if poly.area < 180 else 18.
        except ValueError:
            height = 12.
        buildings.append({'id': b['osm_id'], 'points': b['points'], 'height': min(150.,max(3.,height)), 'height_source': source})
    selected_roads = clip_display_roads(roads,context)
    scene = {'schema_version': 1, 'city':'Harbin', 'title':'哈尔滨 · 充电网络实验室',
       'anchor_wgs84': list(ANCHOR), 'projection': {'kind':'legacy_local_equirectangular', 'lat0':lat0, 'units':'metres', 'x':'east','y':'north'},
       'zones': zones, 'adjacency': [[cindex[a],cindex[b]] for a,b in adjacency.subgraph(chosen).edges],
       'roads':selected_roads,'buildings':buildings,'sites':sites,'routes':routes,'site_routes':site_routes,
       'bus_route':{'points':buses,'source':'scenario route on actual permitted OSM roads; not an actual bus service'},
       'attribution':'© OpenStreetMap contributors · ODbL 1.0',
       'provenance':{'pbf_url':'https://download.geofabrik.de/asia/china/heilongjiang-261002.osm.pbf',
          'pbf_sha256':sha256(pbf), 'geography':'OSM snapshot, not surveyed complete city',
          'operations':'synthetic scenarios','population':'2020 raster, disjoint polygon aggregation',
          'routing_limits':'OSM one-way and motor-access filters; complex turn restrictions not implemented',
          'grid':'scenario topology, not inferred from nearest substation'},
       'checks':{'road_connected':nx.is_connected(adjacency.subgraph(chosen)), 'zone_count':len(zones),
                 'site_count':len(sites),'building_count':len(buildings),'road_count':len(selected_roads),
                 'population_sum':sum(z['population_2020'] for z in zones)}}
    save(OUT/'scene.json',scene)
    print(scene['checks'],flush=True)
    return scene


if __name__ == '__main__':
    build()
