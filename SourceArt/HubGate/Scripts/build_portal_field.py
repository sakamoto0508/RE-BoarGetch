"""Shared portal field mesh for the lobby gate series (Blender 5.x, background).
blender -b --factory-startup --python build_portal_field.py

SM_HubPortal_Field: a flat arch (rectangle + semicircular top) matching the common gate opening of 500 x 625 cm
(scale it by the gate scale: Stage Select 1.0, Gadget Lab / Archive 0.8).
Authored in UE gate space: plane X = 0 facing -X (the player side), Y = width, Z = up, pivot at the bottom centre
of the opening (the gates' opening bottom sits at z = 20 above their floor pivot).
UV0 spans the whole arch: U 0 -> 1 left to right as seen from the front, V 0 at the top, 1 at the bottom (in UE), so the
material can rebuild the arch shape (aspect 1.25) and its rim from UVs alone. Material slot: PortalField.
"""
import bpy, bmesh, math, os
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
W, H, SEG = 500.0, 625.0, 32
R = W / 2
RECT_H = H - R


def ue(y, z):
    return Vector((0.0, -y / 100.0, z / 100.0))  # UE (0, y, z) cm -> Blender m


def outline():
    pts = [(-R, 0.0), (R, 0.0), (R, RECT_H)]
    for i in range(1, SEG):
        a = math.pi * i / SEG
        pts.append((R * math.cos(a), RECT_H + R * math.sin(a)))
    pts.append((-R, RECT_H))
    return pts


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bm = bmesh.new()
    centre = bm.verts.new(ue(0.0, RECT_H * 0.5))
    ring = [bm.verts.new(ue(y, z)) for y, z in outline()]
    # Blender V is bottom-up and the UE FBX importer flips it, so V = z / H here gives V 0 at the top in UE
    uv_of = {centre: (0.5, (RECT_H * 0.5) / H)}
    for v, (y, z) in zip(ring, outline()):
        uv_of[v] = ((y + R) / W, z / H)
    for i in range(len(ring)):
        f = bm.faces.new([centre, ring[i], ring[(i + 1) % len(ring)]])
        f.normal_update()
        if f.normal.x > 0:  # face the player (-X in UE == -X in Blender)
            f.normal_flip()
    uv = bm.loops.layers.uv.new('UVMap')
    for f in bm.faces:
        for loop in f.loops:
            loop[uv].uv = uv_of[loop.vert]
    me = bpy.data.meshes.new('SM_HubPortal_Field')
    bm.to_mesh(me)
    bm.free()
    mat = bpy.data.materials.new('PortalField')
    me.materials.append(mat)
    ob = bpy.data.objects.new('SM_HubPortal_Field', me)
    bpy.context.scene.collection.objects.link(ob)
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    os.makedirs(os.path.join(ROOT, 'FBX'), exist_ok=True)
    bpy.ops.export_scene.fbx(filepath=os.path.join(ROOT, 'FBX', 'SM_HubPortal_Field.fbx'), use_selection=True,
                             object_types={'MESH'}, mesh_smooth_type='FACE', add_leaf_bones=False, bake_anim=False, path_mode='STRIP')
    print('[HubPortal] exported tris=%d dims_cm=%s' % (len(me.polygons), [round(d * 100) for d in ob.dimensions]))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(ROOT, 'Blend', 'HubPortalField.blend'))
    print('[HubPortal] COMPLETE')


if __name__ == '__main__':
    main()
