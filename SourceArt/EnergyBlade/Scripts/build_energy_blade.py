import bpy as B,bmesh,math,os,sys,json
from mathutils import Vector as V, Matrix, Quaternion
from pathlib import Path
from math import sin,cos,pi
base=Path(__file__).resolve().parents[1]
for s in ['Blend','FBX','Screenshots','Logs']: (base/s).mkdir(exist_ok=True)
art=Path('C:/UnrealGames/REBoarGetch/SourceArt')
B.ops.wm.read_factory_settings(use_empty=True)
sc=B.context.scene
sc.unit_settings.system='METRIC'
sc.unit_settings.length_unit='CENTIMETERS'
names=['Body_White','Panel_Blue','Accent_Yellow','Dark_Rubber','Dark_Metal','Glow','Energy_Blade']
with B.data.libraries.load(str(art/'Radar/Blend/BoarRadar.blend')) as (src,dst):
 dst.materials=[names[i] for i in [0,1,2,5]]
def col(s):
 return tuple((int(s[k:k+2],16)/255)**2.2 for k in [0,2,4])+(1,)
def mat(i,h,r):
 m=B.data.materials.new(names[i]);m.diffuse_color=col(h);m.use_nodes=True
 p=m.node_tree.nodes.get('Principled BSDF');p.inputs['Base Color'].default_value=col(h);p.inputs['Roughness'].default_value=r
 if i==4:p.inputs['Metallic'].default_value=.35
 return m
mat(3,'252941',.61);mat(4,'394458',.37)
m=mat(6,'51E6F4',.4)
n=m.node_tree.nodes;l=m.node_tree.links
vc=n.new('ShaderNodeVertexColor');vc.layer_name='Energy';vc.location=(-550,300)
e=n.new('ShaderNodeEmission');e.location=(-250,300)
l.new(vc.outputs[0],e.inputs[0]);l.new(e.outputs[0],n.get('Material Output').inputs[0])
n.remove(n.get('Principled BSDF'))
verts=[];faces=[];ids=[];colors=[]
def ring(ps):
 a=len(verts);verts.extend([tuple(.01*c for c in p) for p in ps]);return list(range(a,len(verts)))
def face(v,i,c=None):
 faces.append(v);ids.append(i);colors.append(c)
def join(a,b,i):
 for j in range(len(a)):face([a[j-1],a[j],b[j],b[j-1]],i)
def octo(x,y,t):
 return [(-x+t,-y),(x-t,-y),(x,-y+t),(x,y-t),(x-t,y),(-x+t,y),(-x,y-t),(-x,-y+t)]
def section(x,y,k):
 # Interpolate from round rubber to a faceted rectangular shell
 q=[(.45,1),(.77,.9),(.96,.61),(1,.35)]
 out=[]
 for i in range(16):
  a=(i+.5)*pi/8;u,v=q[i%4 if i//4%2==0 else 3-i%4]
  out.append((x*((1-k)*sin(a)+k*math.copysign(u,sin(a))),-y*((1-k)*cos(a)+k*math.copysign(v,cos(a)))))
 return out
prev=None
def band(z,x,y,k,i):
 global prev
 a=ring([(u,v,z) for u,v in section(x,y,k)])
 if prev:join(prev,a,i)
 else:face(a,4)
 prev=a
for row in [(-18.4,1.94,1.7,0,4),(-18.45,2.12,1.88,0,4),(-18.45,3.02,2.65,.22,2),(-18.24,3.24,2.86,.22,2),(-15.96,3.9,3.44,.44,2),(-15.9,4.43,3.83,.6,0),(-15.62,4.68,4,.7,0),(-14.5,5.04,4.16,1,0),(-11.78,5.04,4.16,1,0),(-11.11,4.46,3.89,.68,0),(-11,4.24,3.75,.6,0),(-10.85,4.19,3.74,.48,1),(-9.5,4.19,3.74,.36,1),(-9.28,3.95,3.52,.23,1),(-9.28,3.67,3.23,.15,3)]:band(*row)
for j in range(4):
 for d,x in [(.12,3.85),(.43,4.02),(4.19,4.02),(4.5,3.85),(4.64,3.67)]:band(-9.28+4.64*j+d,x,x*.872,.15,3)
for row in [(9.28,3.96,3.57,.26,1),(9.6,4.29,3.79,.42,1),(11,4.39,3.9,.6,1),(11.64,5.37,4.12,1,1),(14.6,5.37,4.12,1,1),(16.1,7.64,3.9,1,1),(19.15,7.64,3.9,1,0),(19.64,7.9,4.07,1,1),(21.74,7.9,4.07,1,1),(24,6.36,3.15,1,1),(24.2,6.12,2.98,1,1),(24.2,5.88,2.65,1,4),(24.52,5.75,2.48,1,4)]:band(*row)
face(prev,4)
def panel(sign,x,z,w,h,d,t):
 return ring([(x+a,sign*d,z+b) for a,b in octo(w,h,t)])
for s in [-1,1]:
 for z,d,w,h,bezel in [(-13.14,4.16,2.17,1.04,1),(13.12,4.12,2.37,1,4)]:
  a=panel(s,0,z,w,h,d-.175,.25);face(a,bezel)
  for r,dy,i in [(.13,.16,bezel),(.39,.16,bezel),(.49,.08,1),(.57,.15,5)]:
   b=panel(s,0,z,w-r,h-r*.84,d+dy,.2 if r<.4 else .12);join(a,b,i);a=b
  face(a,5)
 # White saddle and three recessed cooling channels
 def saddle(d,x,z0,z1,t):
  return ring([(u,s*d,v) for u,v in [(-x+t,z0),(x-t,z0),(x,z0+.76),(x,z1-1.48),(x-t,z1),(-x+t,z1),(-x,z1-1.48),(-x,z0+.76)]])
 a=saddle(2.72,5.53,14.98,22.38,1.18);face(a,0)
 for p in [(4.27,5.25,14.98,22.36,1.16),(5.36,4.05,15.59,21.97,.64),(5.5,3.79,15.78,21.78,.57)]:
  b=saddle(*p);join(a,b,0);a=b
 # tile top with three apertures
 rows=[]
 for x in [-2.55,-.85,.85,2.55]:
  rows.append(ring([(x,s*5.5,z) for z in [15.78,21.78]]))
 for j,k in [(0,0),(4,1)]:
  for f in faces:
   if a[j] in f and a[j+1] in f:
    f[f.index(a[j]):f.index(a[j])]=[row[k] for row in (rows[::-1] if j==0 else rows)]
    break
 face([a[0],*rows[0],a[5],a[6],a[7]],0);face([a[1],*rows[3],a[4],a[3],a[2]],0)
 for j in range(3):
  x=(j-1)*1.7
  b=panel(s,x,18.76,.526,1.87,5.5,.245)
  r,t=rows[j:j+2]
  for k,c in enumerate([r[0],t[0],t[1],r[1]]):
   face([c,b[2*k-1],b[2*k]],0);face([c,[t[0],t[1],r[1],r[0]][k],b[2*k+1],b[2*k]],0)
  for w,h,d,i in [(.416,1.76,5.38,0),(.39,1.73,4.88,4)]:
   c=panel(s,x,18.76,w,h,d,.195);join(b,c,i);b=c
  face(b,4)
 # guard shoulder, swept yellow fork
 def rail(x,z,w,h,t):return ring([(s*(x+u),v,z) for u,v in octo(w,h,t)])
 a=rail(7.11,16.12,1.01,2.15,.51);face(a,0)
 b=rail(7.11,19.04,1.01,2.15,.51);join(a,b,0);face(b,0)
 a=None
 for p in [(12.65,6.39,.77,1.17,.32),(12.92,6.45,1.03,1.41,.4),(15.92,8.65,1.12,1.62,.45),(16.56,8.81,1.06,1.64,.46),(23.43,8.81,1.06,1.64,.46),(24.02,8.87,.95,1.51,.41),(25.54,9.16,.45,.93,.25),(25.68,9.16,.31,.78,.2)]:
  b=rail(p[1],p[0],*p[2:])
  if a:join(a,b,2)
  else:face(b,2)
  a=b
 face(a,2)
def finish(label,blade=False):
 me=B.data.meshes.new(label);me.from_pydata(verts,[],faces);me.update()
 ob=B.data.objects.new(label,me);sc.collection.objects.link(ob)
 for name in (names[6:] if blade else names[:6]):me.materials.append(B.data.materials[name])
 for p,i in zip(me.polygons,ids):p.material_index=i
 if blade:
  attr=me.color_attributes.new(name='Energy',type='BYTE_COLOR',domain='CORNER')
  for p,c in zip(me.polygons,colors):
   for j,h in zip(p.loop_indices,c):attr.data[j].color=col(h)
 bm=bmesh.new();bm.from_mesh(me)
 bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
 if not blade:
  for f in bm.faces:
   if f.material_index==3:f.smooth=True
  for edge in bm.edges:
   if edge.calc_face_angle(0)>.58:edge.smooth=False
 bm.to_mesh(me);bm.free();me.update()
 B.ops.object.select_all(action='DESELECT');ob.select_set(True);B.context.view_layer.objects.active=ob
 B.ops.object.mode_set(mode='EDIT');B.ops.mesh.select_all(action='SELECT')
 if not blade:
  B.ops.mesh.intersect_boolean(operation='UNION',use_self=True,solver='EXACT')
  B.ops.mesh.select_all(action='SELECT')
  B.ops.mesh.remove_doubles(threshold=.000002)
  B.ops.mesh.normals_make_consistent(inside=False)
 B.ops.uv.smart_project(angle_limit=1.05,island_margin=.002)
 B.ops.object.mode_set(mode='OBJECT')
 if blade:ob.location.z=.2452
 verts.clear();faces.clear();ids.clear();colors.clear()
 return ob
handle=finish('SM_EnergyBlade_Handle')
# Each side is a continuous faceted surface. Per-corner colors preserve facet breaks.
sides=[]
for s in [-1,1]:
 rows=[]
 for z,x,h,k,shift in [(0,5.24,1.53,.69,0),(36,5.36,1.43,.56,2.6),(53,5.13,1.24,.42,-3.3),(60,4.59,1.03,.27,0),(63,2.93,.72,.036,0)]:
  row=[]
  for j,(u,v) in enumerate([(-x,0),(-x*.91,.38),(-x*.69,.64),(-k,1),(k,1),(x*.69,.64),(x*.91,.38),(x,0)]):
   if s==1 and j in [0,7]:row.append(sides[0][len(rows)][j])
   else:row+=ring([(u,s*v*h,z+shift*[0,0,1,.3,.3,-1,0,0][j])])
  rows.append(row)
 sides.append(rows)
tip=ring([(0,0,68)])[0]
for rows in sides:
 for i,r in enumerate(rows):
  for j,(a,b) in enumerate([('24F8FF','A1FFFF'),('47CBDF','70E1E9'),('67D6E4','97F8FF'),('F2FFFF','E2FFFF'),('8FFAFF','52C9D9'),('56D5E3','34BECE'),('66FFFF','12EAFB')]):
   if i>=2 and j in [1,2,4,5]:a,b=[('3CBCCD','54C9DA'),('54CCDA','9FFBFF'),('A5FFFF','7DE3EC'),('46C4D5','37B6C9')][[1,2,4,5].index(j)]
   if i<4:
    t=rows[i+1];face([r[j],r[j+1],t[j+1],t[j]],0,[a,b,b,a])
   else:face([r[j],r[j+1],tip],0,[a,b,'99FFFF' if j in [0,6] else '39CAD8'])
face(sides[0][0]+sides[1][0][-2:0:-1],0,['32BFCF']*14)
blade=finish('SM_EnergyBlade_Blade',True)
def stats(o):
 me=o.data;bm=bmesh.new();bm.from_mesh(me)
 uv=me.uv_layers.active.data
 def area(t):
  a,b,c=[uv[k].uv for k in t.loops];return abs((b-a).cross(c-a))
 return dict(bad_uv=sum(area(t)<1e-12 for t in me.loop_triangles),bad_tri=sum(t.area<1e-12 for t in me.loop_triangles),nonmanifold=sum(not e.is_manifold for e in bm.edges),volume=bm.calc_volume(signed=True),vertices=len(me.vertices),tris=len(me.loop_triangles),faces=len(me.polygons),slots=[m.name for m in me.materials],dimensions=[round(c*100,4) for c in o.dimensions],boundary=sum(e.is_boundary for e in bm.edges),zero=sum(f.calc_area()<1e-12 for f in bm.faces),duplicates=len(bmesh.ops.find_doubles(bm,verts=list(bm.verts),dist=.000001)['targetmap']),uv=len(me.uv_layers),colors=len(me.color_attributes))
report={}
for o in [handle,blade]:
 B.ops.object.select_all(action='DESELECT');o.select_set(True);B.context.view_layer.objects.active=o
 pos=o.location.copy();o.location=(0,0,0);B.context.view_layer.update()
 report[o.name]=stats(o)
 B.ops.export_scene.fbx(filepath=str(base/'FBX'/(o.name+'.fbx')),use_selection=True,object_types={'MESH'},mesh_smooth_type='FACE',bake_anim=False,use_mesh_modifiers=False,colors_type='LINEAR')
 o.location=pos
B.ops.object.select_all(action='DESELECT');B.context.view_layer.update()
for a in B.context.screen.areas:
 if a.type=='VIEW_3D':
  sp=a.spaces.active;sp.overlay.show_overlays=False;sp.shading.type='MATERIAL';sp.region_3d.view_location=(0,0,.37);sp.region_3d.view_distance=1.13;sp.region_3d.view_rotation=Quaternion((1,0,0),pi/2);sp.region_3d.view_perspective='ORTHO'
B.context.preferences.filepaths.save_version=0;B.ops.wm.save_as_mainfile(filepath=str(base/'Blend/EnergyBlade.blend'))
for file in (base/'FBX').glob('SM_EnergyBlade_*.fbx'):
 B.ops.import_scene.fbx(filepath=str(file),colors_type='LINEAR')
 o=B.context.selected_objects[0];report[file.stem+'_fbx']=stats(o);B.data.objects.remove(o,do_unlink=True)
print(report,flush=True)
(base/'Logs/mesh.json').write_text(json.dumps(report,indent=2))
sc.render.engine='CYCLES';sc.cycles.samples=10;sc.cycles.use_denoising=True
sc.view_settings.view_transform='Standard'
sc.world=B.data.worlds.new('Studio');sc.world.use_nodes=True
nt=sc.world.node_tree;bg=nt.nodes.get('Background');mx=nt.nodes.new('ShaderNodeMixRGB');mx.inputs[1].default_value=(.26,.28,.39,1);mx.inputs[2].default_value=col('CBD0E0')
nt.links.new(nt.nodes.new('ShaderNodeLightPath').outputs['Is Camera Ray'],mx.inputs[0]);nt.links.new(mx.outputs[0],bg.inputs[0])
for v,p,size in [((-.7,-.8,1),11,1),((.8,-.6,.3),3,1),((-.45,.55,.7),15,.75)]:
 B.ops.object.light_add(type='AREA',location=v);o=B.context.object;o.data.energy=p;o.data.shape='DISK';o.data.size=size;o.rotation_euler=(-V(v)).to_track_quat('-Z','Y').to_euler()
B.ops.object.camera_add();cam=B.context.object;sc.camera=cam;cam.data.type='ORTHO'
def shot(name,d,scale,w,h,z=.37,roll=0,x=0):
 cam.location=V((x,0,z))+V(d).normalized()*3;cam.rotation_euler=((-V(d)).to_track_quat('-Z','Y')@Quaternion((0,0,1),roll)).to_euler()
 cam.data.ortho_scale=scale;sc.render.resolution_x=w;sc.render.resolution_y=h;sc.render.filepath=str(base/'Screenshots'/(name+'.png'));B.ops.render.render(write_still=True)
if 'fit' not in sys.argv:shot('Hero',(.22,-1,-.26),1.35,1600,960,.369,.90,0)
if 'fit' not in sys.argv:shot('Detail',(.42,-1,.32),.55,820,1100,.038)
if 'draft' in sys.argv:quit()
if 'fit' not in sys.argv:
 for name,d in zip(['Front','Back','Left','Right','Front34','Back34'],[(0,-1,0),(0,1,0),(-1,0,0),(1,0,0),(.7,-1,.35),(-.7,1,.35)]):shot(name,d,1.23,360,1440)




with B.data.libraries.load(str(art/'Radar/Animation/BoarRadarAnims.blend')) as (src,dst):
 dst.objects=['root','PlayerBody'];dst.actions=['A_Player_Radar_HoldLoop']
rig,body=dst.objects
for o in (rig,body):
 sc.collection.objects.link(o);o.hide_render=False;o.hide_viewport=False;o.hide_set(False)
rig.animation_data.action=dst.actions[0]
sc.frame_set(1);B.context.view_layer.update()
H=(rig.matrix_world@rig.pose.bones['hand_r'].matrix).normalized()
G=H@Matrix.Translation((.03,-.003,.054))@Matrix(((0,0,1,0),(1,0,0,0),(0,1,0,0),(0,0,0,1)))
M=G.inverted()@body.matrix_world
me=B.data.meshes.new_from_object(body.evaluated_get(B.context.evaluated_depsgraph_get()),depsgraph=B.context.evaluated_depsgraph_get())
me.transform(M);me.materials.clear();me.materials.append(B.data.materials['Body_White'])
body.hide_render=True
ref=B.data.objects.new('Fit',me);sc.collection.objects.link(ref)
from mathutils.bvhtree import BVHTree
def tree(mesh):return BVHTree.FromPolygons([v.co for v in mesh.vertices],[p.vertices[:] for p in mesh.polygons])
me.calc_loop_triangles()
v=[v.co.copy() for v in me.vertices]
fs=[list(t.vertices) for t in me.loop_triangles if all(v[j].length<.38 for j in t.vertices)]
ht=tree(handle.data)
def test(x,y,z):
 d=V((x,y,z))*.005
 return (len(BVHTree.FromPolygons([p-d for p in v],fs,all_triangles=True).overlap(ht)),x*x+y*y+z*z,x,y,z)
best=min(test(x,y,z) for x in range(-4,11) for y in range(-3,10) for z in [-2,0,2,4])
print('best',best,flush=True)
me.transform(Matrix.Translation(-V(best[2:])*.005))
pairs=tree(me).overlap(tree(handle.data))
print('pairs',len(pairs),[tuple(round(x*100,1) for x in me.polygons[i].center) for i,j in pairs[:8]],flush=True)
shot('Hand',(.7,1,.42),.52,740,740,0)
shot('Palm',(.5,-1,-.28),.52,740,740,0)

(base/'Logs/fit.json').write_text(json.dumps(dict(hand_r_cm=[3,-.3+best[2]*.5,5.4+best[3]*.5],intersect_pairs=len(pairs)),indent=2))
