"""Gadget Lab art pass, step 3: galleries and pod shelves on L_GadgetLab_Redesign_ArtPass (headless; run with the
editor closed). Re-runnable. L_GadgetLab_Redesign and BP_GadgetCollectionPod are never changed.
1. Import FBX/SM_GadGallery, SM_GadPodBay (build_gadget_gallery.py) -> /Game/REBoarGetch/Levels/Lobby/Meshes/HubGadget (no collision).
2. The blockout pieces they replace lose their visuals only; their collision stays exactly as it was, so where the
   player can walk and stand does not change, and neither does the NavMesh: gallery face lines, railings, stairs, pod
   plates, pod bay posts / backs / headers, the yellow and white pipes and the round corner columns.
3. The gallery and entry deck blocks keep their collision and get the lobby floor tile (per-component override).
4. CollectionPod_Net (the one Blueprint pod): its instance glass settings (GlassMaterial / GlassTint / GlassOpacity,
   editable per instance) go from the Clinic glass with a dark green tint at 0.8 opacity to M_HubGate_Glass, the clear
   pale blue the other pods now use. The Blueprint is not touched.
5. Place GadGallery / GadPodBay at the origin (folder GadgetLab_ArtPass/Gallery, NoCollision).
6. Read back the collision of every hidden primitive after the save.
Writes Logs/ue_apply_gadget_gallery.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/GadgetLab/L_GadgetLab_Redesign_ArtPass'
MESH_DIR, MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Meshes/HubGadget', '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
HIDE_PREFIX = ('Gallery_FaceLight_', 'Gallery_FaceBase_', 'Deck_FaceLight_', 'Rail_Gallery_', 'RailTop_Gallery_',
               'Rail_Deck_', 'RailTop_Deck_', 'Stair_Gallery', 'Stair_Central_', 'PodPlate_', 'PodBay_Pillar_',
               'PodBay_Back_', 'Wall_Header_Gallery_', 'Pipe_Yellow_', 'Pipe_White_', 'Pillar_Round')
TILE_LABELS = ('Gallery_N', 'Gallery_S', 'Deck_Entry')
MESHES = (('GadGallery', 'SM_GadGallery'), ('GadPodBay', 'SM_GadPodBay'))
POD_NET = 'CollectionPod_Net'
POD_GLASS = {'glass_tint': unreal.LinearColor(0.55, 0.75, 1.0, 1.0), 'glass_opacity': 0.25}
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
rep = {}


def import_mesh(name, mats):
    t = unreal.AssetImportTask()
    t.set_editor_property('filename', os.path.join(ROOT, 'FBX', name + '.fbx'))
    t.set_editor_property('destination_path', MESH_DIR)
    t.set_editor_property('replace_existing', True)
    t.set_editor_property('automated', True)
    ui = unreal.FbxImportUI()
    ui.set_editor_property('import_mesh', True)
    ui.set_editor_property('import_materials', False)
    ui.set_editor_property('import_textures', False)
    sd = ui.get_editor_property('static_mesh_import_data')
    sd.set_editor_property('combine_meshes', True)
    sd.set_editor_property('auto_generate_collision', False)
    t.set_editor_property('options', ui)
    tools.import_asset_tasks([t])
    sm = unreal.load_asset(MESH_DIR + '/' + name)
    missing = []
    for i, s in enumerate(sm.get_editor_property('static_materials')):
        key = str(s.get_editor_property('material_slot_name'))
        if key in mats:
            sm.set_material(i, mats[key])
        else:
            missing.append(key)
    eal.save_loaded_asset(sm)
    return {'tris': sm.get_num_triangles(0), 'missing_slots': missing}


def coll(c):
    return str(c.get_collision_enabled()).split('.')[-1].split(':')[0]


try:
    mats = {k: unreal.load_asset(MAT_DIR + '/MI_HubGate_' + k) for k in ['White', 'Navy', 'Yellow', 'NeonBlue', 'PanelWhite', 'BluePanel']}
    mats.update({'Glass': unreal.load_asset(MAT_DIR + '/M_HubGate_Glass'), 'Frost': unreal.load_asset(MAT_DIR + '/MI_HubWall_Frost'),
                 'CeilLight': unreal.load_asset(MAT_DIR + '/MI_GadCeil_Light')})
    tile = unreal.load_asset('/Game/REBoarGetch/Levels/Lobby/Materials/HubFloor/MI_HubFloor_Tile')
    assert all(mats.values()) and tile, [k for k, v in mats.items() if not v]
    rep['imports'] = {m: import_mesh(m, mats) for _, m in MESHES}

    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    have = {a.get_actor_label(): a for a in ea.get_all_level_actors()}
    rep['hidden'] = {}
    for lab, a in have.items():
        if lab.startswith(HIDE_PREFIX) and isinstance(a, unreal.StaticMeshActor):
            c = a.static_mesh_component
            c.set_editor_property('visible', False)
            c.set_editor_property('hidden_in_game', True)
            rep['hidden'][lab] = coll(c)
    for lab in TILE_LABELS:
        c = have[lab].static_mesh_component
        for i in range(c.get_num_materials()):
            c.set_material(i, tile)
    pod = have[POD_NET]
    rep['pod_before'] = {k: str(pod.get_editor_property(k)) for k in list(POD_GLASS) + ['glass_material']}
    for k, v in POD_GLASS.items():
        pod.set_editor_property(k, v)
    pod.set_editor_property('glass_material', mats['Glass'])
    for lab, mesh in MESHES:
        a = have.get(lab) or ea.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(roll=0, pitch=0, yaw=0))
        a.set_actor_label(lab)
        a.set_folder_path('GadgetLab_ArtPass/Gallery')
        a.set_actor_location(unreal.Vector(0, 0, 0), False, False)
        a.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=0), False)
        c = a.static_mesh_component
        c.set_static_mesh(unreal.load_asset(MESH_DIR + '/' + mesh))
        c.set_collision_profile_name('NoCollision')
        c.set_editor_property('can_ever_affect_navigation', False)
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()

    # read back after the save
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    back = {}
    for a in ea.get_all_level_actors():
        lab = a.get_actor_label()
        if lab.startswith(HIDE_PREFIX) and isinstance(a, unreal.StaticMeshActor):
            c = a.static_mesh_component
            k = 'visible=%s %s' % (c.get_editor_property('visible'), coll(c))
            back[k] = back.get(k, 0) + 1
        elif lab in dict(MESHES):
            back[lab] = str(a.static_mesh_component.get_collision_profile_name())
        elif lab in TILE_LABELS:
            back[lab] = [m.get_name() for m in a.static_mesh_component.get_materials()] + [coll(a.static_mesh_component)]
        elif lab == POD_NET:
            back[lab] = {k: str(a.get_editor_property(k)) for k in list(POD_GLASS) + ['glass_material']}
    rep['readback'] = back
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_gadget_gallery.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubGadget] gallery COMPLETE')
