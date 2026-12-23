"""Read-only FBX round trip and attachment check against Blender sword action."""
from pathlib import Path
from mathutils import Vector
import bpy as B,json
base=Path(__file__).resolve().parent
data=json.loads((base/'geometry.json').read_text())
checks={}
for key,info in data.items():
    B.ops.wm.read_factory_settings(use_empty=True)
    B.ops.import_scene.fbx(filepath=str(base/(info['name']+'.fbx')))
    trail=next(o for o in B.context.scene.objects if o.type=='MESH')
    vertices=[trail.matrix_world@v.co for v in trail.data.vertices]
    uv=trail.data.uv_layers.active
    assert len(vertices)==info['vertices'] and len(trail.data.polygons)==info['triangles']
    error=0
    for loop in trail.data.loops:
        i=loop.vertex_index
        segments=(info['end']-info['start'])*8
        j=(i//2)%(segments+1)
        weight=.70 if i>=2*(segments+1) else 1
        error=max(error,(uv.data[loop.index].uv-Vector((j/segments,weight*(1-i%2)))).length)
    assert error<1e-5
    B.ops.wm.open_mainfile(filepath=str(base.parent/'Attacks'/('A_Player_Sword_'+key+'.blend')),load_ui=False)
    r=B.data.objects['root']
    rows=[]
    for f in range(info['start'],info['end']+1):
        B.context.scene.frame_set(f)
        hand=(r.matrix_world@r.pose.bones['hand_r'].matrix).normalized()
        grip=hand@Vector((.03,-.013,.079))
        tip=hand@Vector((.9552,-.013,.079))
        j=16*(f-info['start'])
        rows.append(dict(frame=f,inner_mm=1000*(vertices[j]-grip.lerp(tip,.395)).length,tip_mm=1000*(vertices[j+1]-tip).length,
                         hand_cm=[round(v,4) for v in (hand.translation.x*100,-hand.translation.y*100,hand.translation.z*100)]))
    check=dict(uv_error=error,max_inner_mm=max(t['inner_mm'] for t in rows),max_tip_mm=max(t['tip_mm'] for t in rows))
    print(key,check)
    checks[key]=dict(check,frames=rows)
(base/'roundtrip.json').write_text(json.dumps(checks,indent=2))
