"""Build in Blender 5.2 with --background --factory-startup --python sweep.py"""
import bpy, json, hashlib, math
from pathlib import Path
from mathutils import Vector
root=Path(__file__).resolve().parent
bpy.ops.wm.read_factory_settings(use_empty=True)
sc=bpy.context.scene
report={}
for key,start,end in [('Ground',10,16),('Air',9,18)]:
    source=root.parent/'Attacks'/('A_Player_Sword_'+key+'.json')
    frames=json.loads(source.read_text())
    name='SM_EnergyBlade_Trail_'+key
    def sample(k,t):
        i=int(t)
        u=t-i
        a,b,c,d=[Vector(frames[j][k]) for j in (i-1,i,i+1,i+2)]
        return b+(c-b)*u*u*(3-2*u)+.5*u*(1-u)*((c-a)*(1-u)-(d-b)*u)
    count=(end-start)*8
    verts=[];faces=[];uv=[]
    for i in range(count+1):
        u=i/count
        t=start+(end-start)*u
        g,p=sample('grip',t),sample('tip',t)
        for v in [0,1]:
            verts.append(g.lerp(p,.395+.605*v))
            uv.append((u,1-v))
        if i:
            a=2*i-2
            faces.extend([(a,a+2,a+3),(a,a+3,a+1)])
    # Air gets an open cross-fin near the energized tip. Sweep time is identical.
    if key=='Air':
        start_index=len(verts)
        for i in range(count+1):
            u=i/count
            t=start+(end-start)*u
            g,p=sample('grip',t),sample('tip',t)
            # Avoid the tangent reversal as the tip decelerates into F17.
            s=min(16.,t)
            tangent=sample('tip',s+.025)-sample('tip',s-.025)
            across=(p-g).cross(tangent).normalized()
            if across.x<0:across.negate()
            width=.245*(.27+.73*math.sin(math.pi*u)**.6)
            center=g.lerp(p,.945)
            verts.extend([center-across*width*.72,center+across*width*.28])
            uv.extend([(u,.70),(u,0.)])
            if i:
                a=start_index+2*i-2
                faces.extend([(a,a+2,a+3),(a,a+3,a+1)])
    m=bpy.data.meshes.new(name)
    m.from_pydata(verts,[],faces)
    layer=m.uv_layers.new(name='Sweep')
    for loop in m.loops:layer.data[loop.index].uv=uv[loop.vertex_index]
    m.update()
    assert min(f.area for f in m.polygons)>1e-7
    obj=bpy.data.objects.new(name,m)
    sc.collection.objects.link(obj)
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True);bpy.context.view_layer.objects.active=obj
    if key=='Air' or not (root/(name+'.fbx')).exists():bpy.ops.export_scene.fbx(filepath=str(root/(name+'.fbx')),use_selection=True,object_types={'MESH'},mesh_smooth_type='FACE',bake_anim=False)
    report[key]=dict(name=name,start=start,end=end,source_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),vertices=len(verts),triangles=len(faces),uv=1,dimensions_cm=[round(c*100,3) for c in obj.dimensions],min_area_cm2=min(f.area for f in m.polygons)*1e4,
        max_tip_error_cm=max((verts[(f-start)*16+1]-Vector(frames[f]['tip'])).length*100 for f in range(start,end+1)))
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(root/'EnergyBlade_Trails.blend'))
(root/'geometry.json').write_text(json.dumps(report,indent=2))
print(report)
