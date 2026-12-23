import bpy as B,sys,math,json
from mathutils import Vector as V, Matrix as M, Quaternion as Q
from pathlib import Path
base=Path(__file__).resolve().parent
art=Path('C:/UnrealGames/REBoarGetch/SourceArt')
B.ops.wm.read_factory_settings(use_empty=True)
sc=B.context.scene
sc.render.fps=50
with B.data.libraries.load(str(art/'Radar/Animation/BoarRadarAnims.blend')) as (src,dst):
 dst.objects=['root','PlayerBody'];dst.actions=['A_Player_Radar_HoldLoop']
rig,body=dst.objects
for o in (rig,body):
 sc.collection.objects.link(o);o.hide_render=False;o.hide_viewport=False;o.hide_set(False)
rig.animation_data.action=dst.actions[0]
sc.frame_set(1);B.context.view_layer.update()
P=rig.pose.bones
W=rig.matrix_world.copy()
def vec(v):return [round(i,3) for i in v]
from math import radians as d
from mathutils.bvhtree import BVHTree
with B.data.libraries.load(str(art/'EnergyBlade/Blend/EnergyBlade.blend')) as (src,dst):
 dst.objects=['SM_EnergyBlade_Handle','SM_EnergyBlade_Blade']
handle,blade=dst.objects
for o in dst.objects:sc.collection.objects.link(o)
G=M.Translation((.03,-.013,.079))@M(((0,0,1,0),(1,0,0,0),(0,1,0,0),(0,0,0,1)))
offset=blade.matrix_world.copy()
offset.translation=(0,0,.2452)
name='A_Player_Sword_Air'
rest={p.name:p.matrix_basis.copy() for p in P}
sys.path.insert(0,str(art/'StageClear/Scripts'))
import victory_common as vc
def source(n,t):
 ac=vc.load_action(str(art.parent/'Saved/RadarAnimExport'/('A_Player_'+n+'.fbx')),n)
 vc.assign_action(rig,ac)
 sc.frame_set(round(ac.frame_range[t]));B.context.view_layer.update()
 print(n,ac.frame_range,rig.matrix_world,[(k,vec(rig.matrix_world@P[k].head)) for k in ['pelvis','head','upperarm_r','lowerarm_r','hand_r','upperarm_l','lowerarm_l','hand_l','foot_l','foot_r']])
 return {p.name:p.matrix_basis.copy() for p in P}
jump=source('JumpStart',1)
W=rig.matrix_world.copy()
fall=source('FallLoop',0)
rig.animation_data_clear()
rig.matrix_world=W
sc.render.fps=50
rig.animation_data_create().action=B.data.actions.new(name)
def update():B.context.view_layer.update()
def rotate(n,q):
 p=P[n]; m=p.matrix.copy(); v=m.translation.copy()
 p.matrix=q.to_matrix().to_4x4()@m
 # preserve local translations
 p.location=rest[n].translation
 update()
def rot(axis,a):return Q(axis,d(a))
def R(yaw,pitch=0):return rot((0,0,1),yaw)@rot((1,0,0),-pitch)
def aim(n,child,v):
 p=P[n]
 rotate(n,(P[child].head-p.head).rotation_difference(V(v)))
def direction(y,a):return R(y,a)@V((0,-1,0))
# frame, spine yaw/lean, upper and lower arm headings/elevations, blade yaw/elevation, left arm spread
keys=[
(0,0,0,-78,-55,-21,0,-55,60,0),
(4,-12,-10,-86,-13,-43,17,-119,76,18),
(7,-18,-18,-78,20,-68,16,-123,79,33),
(9,-13,-9,-76,12,-60,4,-78,75,39),
(11,4,6,-46,-11,-8,-33,-28,34,43),
(13,17,11,-17,-27,25,-72,0,-8,42),
(16,25,9,4,-48,103,-81,31,-38,35),
(19,21,5,-4,-54,94,-74,32,-32,24),
(23,7,1,-40,-59,21,-42,7,25,9),
(27,0,0,-78,-55,-21,0,-55,60,0)]
def sample(f):
 for i,(a,b) in enumerate(zip(keys,keys[1:])):
  if f<=b[0]:
   h=b[0]-a[0];t=(f-a[0])/h
   c=keys[max(0,i-1)];e=keys[min(len(keys)-1,i+2)]
   return [x+(y-x)*t*t*(3-2*t)+t*(1-t)*h*((1-t)*(y-u)/(b[0]-c[0])*(i>0)-t*(v-x)/(e[0]-a[0])*(i+2<len(keys))) for x,y,u,v in zip(a,b,c,e)][1:]
sc.frame_start=0;sc.frame_end=keys[-1][0]
prev={}
log=[]
def tree(o):
 ob=o.evaluated_get(B.context.evaluated_depsgraph_get());me=ob.data
 return BVHTree.FromPolygons([ob.matrix_world@v.co for v in me.vertices],[p.vertices[:] for p in me.polygons])
for f in range(sc.frame_end+1):
 sc.frame_set(f)
 t=f/sc.frame_end
 for p in P:
  k=p.name
  p.matrix_basis=rest[k] if k.endswith('_r') and k.startswith(('index','thumb')) else jump[k].lerp(fall[k],t*t*(3-2*t))
 update()
 y,a,u,ue,l,le,s,se,spread=sample(f)
 for n in ['spine_01','spine_02','spine_03']:rotate(n,R(y/3,-a/3))
 rotate('neck_01',R(-y*.72,a*.68))
 rotate('upperarm_l',R(spread*.8,spread*.55))
 rotate('lowerarm_l',R(spread*.65,-spread*.25))
 aim('upperarm_r','lowerarm_r',direction(u,ue))
 aim('lowerarm_r','hand_r',direction(l,le))
 align=P['hand_r'].matrix.to_3x3().col[0].rotation_difference(direction(s,se))
 x=direction(s,se);z=V((0,0,1)).cross(x).normalized();Y=z.cross(x)
 z=x.cross(direction(l,le)).normalized()
 Y=z.cross(x)
 frame=rot(x,-23*max(0,min(1,(f-8)/3,(23-f)/5))).to_matrix()@M((x,Y,z)).transposed()
 axis=direction(l,le)
 delta=frame.to_quaternion()@P['hand_r'].matrix.to_quaternion().inverted()
 if delta.w<0:delta.negate()
 twist=2*math.atan2(V((delta.x,delta.y,delta.z)).dot(axis),delta.w)
 rotate('lowerarm_r',Q(axis,twist*.68))
 rotate('hand_r',frame.to_quaternion()@P['hand_r'].matrix.to_quaternion().inverted())
 for ik,real in [('ik_hand_gun','hand_r'),('ik_hand_l','hand_l'),('ik_hand_r','hand_r')]:
  P[ik].matrix=P[real].matrix;update()
 for p in P:
  if f and prev[p.name].dot(p.rotation_quaternion)<0:p.rotation_quaternion.negate()
  prev[p.name]=p.rotation_quaternion.copy()
  for channel in ('location','rotation_quaternion','scale'):p.keyframe_insert(channel,frame=f)
 H=(W@P['hand_r'].matrix).normalized()@G
 handle.matrix_world=H;blade.matrix_world=H@offset
 for o in (handle,blade):
  o.rotation_mode='QUATERNION';o.keyframe_insert('location',frame=f);o.keyframe_insert('rotation_quaternion',frame=f)
 update()
 mesh=tree(body)
 row=dict(frame=f,grip=vec(H.translation),tip=vec(H@V((0,0,.9252))),handle=len(mesh.overlap(tree(handle))),blade=len(mesh.overlap(tree(blade))),wrist=round(math.degrees(P['hand_r'].rotation_quaternion.angle)))
 row['index_angle']=round(math.degrees((P['hand_r'].head-P['lowerarm_r'].head).angle(P['index_01_r'].head-P['hand_r'].head)),2)
 log.append(row)
 print(f,row['blade'],row['index_angle'],row['wrist'],row['handle'],round(math.degrees(twist)))
 if row['handle']:
  centers=[body.matrix_world@body.evaluated_get(B.context.evaluated_depsgraph_get()).data.polygons[i].center for i,j in mesh.overlap(tree(handle))]
  c=sum(centers,V())/len(centers)
  print(f,vec(c),sorted(((W@p.head-c).length,p.name) for p in P)[:2])
(base/(name+'.json')).write_text(json.dumps(log,indent=2))









if 'probe' in sys.argv:sys.exit(0)
sc.frame_set(0)
rig.select_set(True)
B.context.view_layer.objects.active=rig
B.ops.export_scene.fbx(filepath=str(base/(name+'.fbx')),use_selection=True, object_types={'ARMATURE'},
 add_leaf_bones=False, bake_anim=True, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
 bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0.0, use_armature_deform_only=False)
body.data.materials.clear()
mat=B.data.materials.new('Player_Clay');mat.diffuse_color=(.49,.57,.69,1)
body.data.materials.append(mat)
for a in list(B.data.actions):
 if a!=rig.animation_data.action and not any(o.animation_data and o.animation_data.action==a for o in (blade,handle)):B.data.actions.remove(a)
B.context.preferences.filepaths.save_version=0
B.ops.wm.save_as_mainfile(filepath=str(base/(name+'.blend')))
import numpy as np
sc.render.engine='CYCLES';sc.cycles.samples=3;sc.cycles.max_bounces=1
sc.world=B.data.worlds.new('Studio');sc.world.use_nodes=True;sc.world.node_tree.nodes.get('Background').inputs[0].default_value=(.036,.056,.096,1)
for pos,strength in [((-3,-4,5),620),((2,3,4),440)]:
 B.ops.object.light_add(type='AREA',location=pos)
 lamp=B.context.object;lamp.data.energy=strength;lamp.data.shape='DISK';lamp.data.size=3
 lamp.rotation_euler=(V((0,0,1))-lamp.location).to_track_quat('-Z','Y').to_euler()
B.ops.object.camera_add()
cam=B.context.object;sc.camera=cam
cam.data.type='ORTHO';cam.data.ortho_scale=3.55
w,h=304,258
sc.render.resolution_x=w;sc.render.resolution_y=h
sc.render.resolution_percentage=100
frames=[0,4,7,9,11,13,16,23,27]
views=[(0,-1,.1),(-1,0,.1),(.39,1,.36)]
arr=np.zeros((len(views)*h,len(frames)*w,4),np.float32)
for i,view in enumerate(views[::-1]):
 cam.location=V((0,-.48,1.4))+V(view)*5;cam.rotation_euler=(-V(view)).to_track_quat('-Z','Y').to_euler()
 for j,f in enumerate(frames):
  sc.frame_set(f)
  path=base/'frame.png'
  sc.render.filepath=str(path);B.ops.render.render(write_still=True)
  im=B.data.images.load(str(path));arr[i*h:(i+1)*h,j*w:(j+1)*w]=np.array(im.pixels[:]).reshape(h,w,4);B.data.images.remove(im)
sheet=B.data.images.new('Frames',width=arr.shape[1],height=arr.shape[0],float_buffer=True)
sheet.pixels.foreach_set(arr.ravel());sheet.save_render(str(base/(name+'.png')))








cam.data.ortho_scale=1.36
w,h=580,470
sc.render.resolution_x=w;sc.render.resolution_y=h
frames=[11,16]
views=[(0,-1,.12),(-1,-.23,.22)]
arr=np.zeros((2*h,2*w,4),np.float32)
for i,view in enumerate(views[::-1]):
 cam.location=V((-.09,-.38,1.12))+V(view)*5;cam.rotation_euler=(-V(view)).to_track_quat('-Z','Y').to_euler()
 for j,f in enumerate(frames):
  sc.frame_set(f)
  path=base/'frame.png'
  sc.render.filepath=str(path);B.ops.render.render(write_still=True)
  im=B.data.images.load(str(path));arr[i*h:(i+1)*h,j*w:(j+1)*w]=np.array(im.pixels[:]).reshape(h,w,4);B.data.images.remove(im)
sheet=B.data.images.new('Close',width=arr.shape[1],height=arr.shape[0],float_buffer=True)
sheet.pixels.foreach_set(arr.ravel());sheet.save_render(str(base/(name+'_Wrist.png')))





