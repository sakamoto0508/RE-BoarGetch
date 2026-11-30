"""Blender (background): import UEExport architecture FBX and list the large vertical faces (walls) in UE cm.
blender -b --factory-startup --python measure_architecture.py   -> Logs/architecture_faces.json"""
import bpy, os, json, glob
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
bpy.ops.wm.read_factory_settings(use_empty=True)
out = {}
for f in sorted(glob.glob(os.path.join(ROOT, 'UEExport', '*.fbx'))):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=f)
    for ob in set(bpy.data.objects) - before:
        if ob.type != 'MESH':
            continue
        mw = ob.matrix_world
        faces = []
        for p in ob.data.polygons:
            n = (mw.to_3x3() @ p.normal).normalized()
            vs = [mw @ ob.data.vertices[i].co for i in p.vertices]
            # Blender m -> UE cm (x, -y, z)
            us = [(v.x * 100, -v.y * 100, v.z * 100) for v in vs]
            xs, ys, zs = [u[0] for u in us], [u[1] for u in us], [u[2] for u in us]
            area = p.area * 1e4
            faces.append({'n': [round(n.x, 2), round(-n.y, 2), round(n.z, 2)], 'area_m2': round(area / 1e4, 2),
                          'x': [round(min(xs)), round(max(xs))], 'y': [round(min(ys)), round(max(ys))], 'z': [round(min(zs)), round(max(zs))]})
        faces.sort(key=lambda r: -r['area_m2'])
        bb = [mw @ __import__('mathutils').Vector(c) for c in ob.bound_box]
        out[os.path.basename(f)] = {'faces': len(faces), 'top': faces[:40],
                                    'bounds_ue': [[round(min(v.x for v in bb) * 100), round(-max(v.y for v in bb) * 100), round(min(v.z for v in bb) * 100)],
                                                  [round(max(v.x for v in bb) * 100), round(-min(v.y for v in bb) * 100), round(max(v.z for v in bb) * 100)]]}
open(os.path.join(ROOT, 'Logs', 'architecture_faces.json'), 'w').write(json.dumps(out, indent=0))
print('[HubGate] measure COMPLETE')
