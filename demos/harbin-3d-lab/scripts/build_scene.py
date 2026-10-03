"""Run with Blender --background --python scripts/build_scene.py.

Builds genuine, editable 3D geometry, not an image mockup. No online tiles.
Coordinates are the same local east/north metres as the model result package.
"""
import bpy
import json
import math
import sys
from pathlib import Path
from mathutils import Vector
from mathutils.geometry import tessellate_polygon

ROOT=Path(__file__).resolve().parents[1]
DATA=json.loads((ROOT/'output/scene.json').read_text(encoding='utf8'))
OUT=ROOT/'output/scene'; OUT.mkdir(parents=True,exist_ok=True)
bpy.ops.object.select_all(action='SELECT'); bpy.ops.object.delete(use_global=False)


def material(name,color,metal=0):
    mat=bpy.data.materials.new(name); mat.diffuse_color=(*color,1)
    mat.use_nodes=True
    bsdf=mat.node_tree.nodes.get('Principled BSDF')
    bsdf.inputs['Base Color'].default_value=(*color,1)
    bsdf.inputs['Roughness'].default_value=.68
    bsdf.inputs['Metallic'].default_value=metal
    return mat


M={name:material(name,c) for name,c in {
   'base':(.72,.76,.76),'building':(.82,.84,.84),'roof':(.65,.69,.70),
   'road':(.19,.23,.27),'curb':(.58,.65,.66),'line':(.91,.86,.67),
   'green':(.13,.51,.43),'blue':(.13,.34,.55),'gold':(.90,.56,.21),
   'white':(.90,.93,.94),'glass':(.16,.29,.36),'solar':(.035,.13,.26),
   'tree':(.22,.39,.28),'trunk':(.36,.30,.21),'r0':(.64,.78,.74),
   'r1':(.66,.74,.82),'r2':(.84,.77,.61)}.items()}


def mesh(name,vertices,faces,mat):
    objmesh=bpy.data.meshes.new(name); objmesh.from_pydata(vertices,[],faces); objmesh.update()
    obj=bpy.data.objects.new(name,objmesh); bpy.context.collection.objects.link(obj)
    obj.data.materials.append(mat); return obj


def cube(name,point,size,mat,bevel=0):
    vertices=[(x*size[0]/2,y*size[1]/2,z*size[2]/2)
              for x,y,z in [(-1,-1,-1),(1,-1,-1),(1,1,-1),(-1,1,-1),(-1,-1,1),(1,-1,1),(1,1,1),(-1,1,1)]]
    obj=mesh(name,vertices,[(0,3,2,1),(4,5,6,7),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)],mat)
    obj.location=point
    if bevel:
        mod=obj.modifiers.new('soft edges','BEVEL'); mod.width=bevel; mod.segments=2
        obj.modifiers.new('normals','WEIGHTED_NORMAL')
    return obj


def polygon(name,points,z,mat):
    points=points[:-1] if points[0]==points[-1] else points
    vv=[Vector((x,y,z)) for x,y in points]
    lookup={tuple(v):i for i,v in enumerate(vv)}
    faces=[tuple(v if isinstance(v,int) else lookup[tuple(v)] for v in tri) for tri in tessellate_polygon([vv])]
    return mesh(name,[tuple(v) for v in vv],faces,mat)


def ribbon(name,points,width,z,mat):
    vertices=[]; faces=[]
    for a,b in zip(points[:-1],points[1:]):
        dx=b[0]-a[0]; dy=b[1]-a[1]; length=math.hypot(dx,dy)
        if length<.01: continue
        ox=-dy/length*width/2; oy=dx/length*width/2; n=len(vertices)
        vertices += [(a[0]+ox,a[1]+oy,z),(a[0]-ox,a[1]-oy,z),
                     (b[0]-ox,b[1]-oy,z),(b[0]+ox,b[1]+oy,z)]
        faces.append((n,n+1,n+2,n+3))
    return mesh(name,vertices,faces,mat)


def text(name,body,position,size,mat):
    curve=bpy.data.curves.new(name,'FONT'); curve.body=body; curve.size=size; curve.align_x='CENTER'
    obj=bpy.data.objects.new(name,curve); bpy.context.collection.objects.link(obj)
    obj.location=position; curve.materials.append(mat); return obj


allpoints=[p for z in DATA['zones'] for p in z['polygon']]
xmin=min(p[0] for p in allpoints)-450; xmax=max(p[0] for p in allpoints)+450
ymin=min(p[1] for p in allpoints)-450; ymax=max(p[1] for p in allpoints)+450
cube('city base',((xmin+xmax)/2,(ymin+ymax)/2,-8),(xmax-xmin,ymax-ymin,15),M['base'])
for z in DATA['zones']:
    polygon(f"cell_{z['id']}_region_{z['region']}",z['polygon'],.15,M[f"r{z['region']}"])
    ribbon('cell boundary',z['polygon'],1.5,.20,M['white'])
    text('cell ID',f"{z['region']+1}.{z['id']:02d}",(z['polygon'][0][0]-80,z['polygon'][0][1]+50,.4),24,M['glass'])

detailzone=next(z for z in DATA['zones'] if z['id']==DATA['sites'][0]['zone'])
dxmin=min(p[0] for p in detailzone['polygon']); dxmax=max(p[0] for p in detailzone['polygon'])
dymin=min(p[1] for p in detailzone['polygon']); dymax=max(p[1] for p in detailzone['polygon'])
for road in DATA['roads']:
    # Ribbon preserves complete OSM way bends rather than centroid chords.
    ribbon(road['id']+'_curb',road['points'],road['width']+2,.35,M['curb'])
    ribbon(road['id'],road['points'],road['width'],.42,M['road'])
    if road['width']>7:
        ribbon('centre marking',road['points'],.18,.44,M['line'])

roof_triangles={}
for b in DATA['buildings']:
    points=b['points'][:-1] if b['points'][0]==b['points'][-1] else b['points']
    if len(points)<3: continue
    h=b['height']; vertices=[(x,y,.5) for x,y in points]+[(x,y,h) for x,y in points]
    n=len(points); faces=[(i,(i+1)%n,(i+1)%n+n,i+n) for i in range(n)]
    vectors=[Vector((x,y,h)) for x,y in points]; lookup={tuple(v):i for i,v in enumerate(vectors)}
    roof=[tuple(v if isinstance(v,int) else lookup[tuple(v)] for v in tri) for tri in tessellate_polygon([vectors])]
    faces += [tuple(i+n for i in f) for f in roof]
    obj=mesh(b['id'],vertices,faces,M['building']); obj['height_source']=b['height_source']
    roof_triangles[b['id']]=[i for tri in roof for i in tri]
    cx=sum(p[0] for p in points)/n; cy=sum(p[1] for p in points)/n
    if dxmin<cx<dxmax and dymin<cy<dymax:
        # Generic glazing bands are illustration, not facade photogrammetry.
        for level in range(4,int(h),4):
            for a,c in zip(points,points[1:]+points[:1]):
                length=math.dist(a,c)
                if length<8: continue
                band=cube('illustrative glazing',((a[0]+c[0])/2,(a[1]+c[1])/2,level),(length-.8,.12,1.15),M['glass'])
                band.rotation_euler.z=math.atan2(c[1]-a[1],c[0]-a[0])
        polygon('roof lip',b['points'],h+.08,M['roof'])

for s in DATA['sites']:
    x,y=s['centre']; mat=M['green'] if s['owner']!='N' else M['gold']
    if len(s.get('points',[]))>2: polygon(s['id']+'_parking',s['points'],.6,M['curb'])
    else: cube(s['id']+'_assumed_parking_extent',(x,y,.5),(24,18,.15),M['curb'])
    # Catalog facilities illustrate possible configurations, not current OSM equipment.
    for n in range(4):
        px=x+(n-1.5)*3.2; py=y
        cube(s['id']+'_bay',(px,py,0.68),(2.7,5.4,.12),mat)
        cube(s['id']+'_charger',(px,py+3.1,1.1),(.65,.45,2),M['white'],.06)
        cube('charger screen',(px,py+2.85,1.45),(.46,.035,.44),M['glass'])
        cube('status stripe',(px,py+2.82,1.85),(.48,.045,.08),mat)
        cube('wheel stop',(px,py+1.9,.8),(1.65,.18,.17),M['white'])
    cube('canopy',(x,y+1,3.4),(15.5,7,.25),M['white'],.1)
    for ox in (-7,7): cube('canopy pillar',(x+ox,y+3.7,1.8),(.18,.18,3.6),M['glass'])
    if s['id']=='s5':
        for n in range(5): cube('solar panel',(x+(n-2)*2.8,y+1,3.57),(2.65,5.8,.10),M['solar'])
        for n in range(2):
            cube('ESS cabinet',(x+10,y+n*1.8,1.1),(1.4,1.3,2.1),M['white'],.08)
            cube('ESS status',(x+9.27,y+n*1.8,1.55),(.05,.85,.2),M['green'])
    text(s['id']+'_label',s['id'].upper()+(' / EXISTING' if s['owner']!='N' else ' / CANDIDATE'),(x,y-9,1),3.4,mat)
    # Wayfinding beacon deliberately enlarged for city-scale identification.
    bpy.ops.mesh.primitive_cylinder_add(vertices=32,radius=7,depth=.8,location=(x,y,11))
    bpy.context.object.data.materials.append(mat)
    text('beacon ID',s['id'].upper(),(x,y-2,11.5),5,M['white'])

ribbon('demonstration bus route',DATA['bus_route']['points'],1.2,.55,M['blue'])
# Transport props are assets, not modelled private vehicles.
x,y=DATA['sites'][0]['centre']
bus=cube('scenario bus asset',(x+14,y,1.9),(2.55,11.5,3),M['blue'],.25)
cube('bus roof',(x+14,y,3.5),(2.4,11,.20),M['white'])
for py in (-4,4):
    for px in (-1.2,1.2):
        bpy.ops.mesh.primitive_uv_sphere_add(segments=12,ring_count=6,radius=.55,location=(x+14+px,y+py,.7))
        bpy.context.object.data.materials.append(M['glass'])

DATA['render_meshes']={'roof_triangles':roof_triangles,'detail_zone':detailzone['id'],
                      'facades':'generic schematic glazing, not measured facades'}
(ROOT/'output/scene.json').write_text(json.dumps(DATA,ensure_ascii=False,separators=(',',':')),encoding='utf8')

scene=bpy.context.scene
scene.render.engine='BLENDER_EEVEE_NEXT'
scene.render.resolution_x=1920; scene.render.resolution_y=1080; scene.render.resolution_percentage=100
scene.world.color=(.8,.8,.8)
scene.world.use_nodes=True; scene.world.node_tree.nodes['Background'].inputs[0].default_value=(.75,.80,.86,1)
scene.world.node_tree.nodes['Background'].inputs[1].default_value=.6
bpy.ops.object.light_add(type='SUN',location=(100,100,800))
bpy.context.object.rotation_euler=(.4,-.5,-.4); bpy.context.object.data.energy=2.4; bpy.context.object.data.angle=.12
bpy.ops.object.camera_add()
camera=bpy.context.object; camera.data.type='ORTHO'; camera.data.lens=45; scene.camera=camera
camera.data.clip_end=20000


def shot(name,centre,distance,scale):
    camera.location=Vector(centre)+Vector(distance)
    camera.rotation_euler=(Vector(centre)-camera.location).to_track_quat('-Z','Y').to_euler()
    camera.data.ortho_scale=scale
    scene.render.filepath=str(OUT/(name+'.png'))
    bpy.ops.render.render(write_still=True)


scene.view_settings.view_transform='AgX'
shot('overview',((xmin+xmax)/2,(ymin+ymax)/2,0),(2700,-3500,4200),6200)
shot('campus_detail',((dxmin+dxmax)/2,(dymin+dymax)/2,0),(600,-900,800),1400)
shot('station_detail',(x,y,1),(22,-31,23),48)
camera.data.ortho_scale=6200
camera.location=((xmin+xmax)/2+2700,(ymin+ymax)/2-3500,4200)
camera.rotation_euler=(Vector(((xmin+xmax)/2,(ymin+ymax)/2,0))-camera.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'HarbinCity.blend'))
# Export the detailed model for editor-side importing; never needed by Python runtime.
bpy.ops.export_scene.gltf(filepath=str(OUT/'HarbinCity.glb'),export_format='GLB',export_cameras=False,export_lights=False)
print('SCENE_CREATED',len(bpy.data.objects),flush=True)
