"""Gadget Lab art pass, step 2: walls, ceiling and floor trim on L_GadgetLab_Redesign_ArtPass (headless; run with the
editor closed). Re-runnable. L_GadgetLab_Redesign is never opened.
1. MI_GadCeil_Light (child of M_HubGate_Neon, cool white): the Gadget Lab's own instance for the luminous ceiling
   modules, so its brightness can be tuned here without touching the lobby's or the Archive's.
   Import FBX/SM_GadWall, SM_GadCeiling, SM_GadFloorTrim (build_gadget_room.py) -> /Game/REBoarGetch/Levels/Lobby/Meshes/HubGadget with
   the hub materials (no collision).
2. Blockout dressing they replace loses its visuals only; its collision stays as it was: the wall light lines, the
   pale panel behind the return portal, the ceiling trusses and their light lines, and the walkway guide lines. The
   walls, ceiling and floor themselves stay as the backing.
3. Place GadWall / GadCeiling / GadFloorTrim at the origin (folder GadgetLab_ArtPass/Room, NoCollision).
4. Read back the collision of every hidden primitive after the save.
Writes Logs/ue_apply_gadget_room.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/GadgetLab/L_GadgetLab_Redesign_ArtPass'
MESH_DIR, MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Meshes/HubGadget', '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
HIDE_PREFIX = ('Wall_LightLine_', 'Wall_W_Panel', 'Ceiling_Truss_', 'Ceiling_LightLine_', 'Floor_GuideLine_')
MESHES = (('GadWall', 'SM_GadWall'), ('GadCeiling', 'SM_GadCeiling'), ('GadFloorTrim', 'SM_GadFloorTrim'))
CEIL_LIGHT = {'NeonColor': (0.96, 0.98, 1.0), 'Intensity': 9.0}
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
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


def make_light_mi():
    path = MAT_DIR + '/MI_GadCeil_Light'
    m = unreal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(
        'MI_GadCeil_Light', MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    m.set_editor_property('parent', unreal.load_asset(MAT_DIR + '/M_HubGate_Neon'))
    mel.set_material_instance_vector_parameter_value(m, 'NeonColor', unreal.LinearColor(*CEIL_LIGHT['NeonColor'], 1.0))
    mel.set_material_instance_scalar_parameter_value(m, 'Intensity', CEIL_LIGHT['Intensity'])
    mel.update_material_instance(m)
    eal.save_loaded_asset(m)
    return m


try:
    mats = {k: unreal.load_asset(MAT_DIR + '/MI_HubGate_' + k) for k in ['White', 'Navy', 'Yellow', 'NeonBlue', 'PanelWhite', 'BluePanel']}
    mats.update({'CeilLight': make_light_mi(),
                 'ScreenUI': unreal.load_asset(MAT_DIR + '/MI_HubScreen_Display')})
    assert all(mats.values()), [k for k, v in mats.items() if not v]
    rep['imports'] = {m: import_mesh(m, mats) for _, m in MESHES}

    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    have = {a.get_actor_label(): a for a in ea.get_all_level_actors()}
    rep['hidden'] = []
    for lab, a in have.items():
        if lab.startswith(HIDE_PREFIX) and isinstance(a, unreal.StaticMeshActor):
            c = a.static_mesh_component
            c.set_editor_property('visible', False)
            c.set_editor_property('hidden_in_game', True)
            rep['hidden'].append([lab, str(c.get_collision_enabled()).split('.')[-1]])
    rep['placed'] = {}
    for lab, mesh in MESHES:
        a = have.get(lab) or ea.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(roll=0, pitch=0, yaw=0))
        a.set_actor_label(lab)
        a.set_folder_path('GadgetLab_ArtPass/Room')
        a.set_actor_location(unreal.Vector(0, 0, 0), False, False)
        a.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=0), False)
        c = a.static_mesh_component
        c.set_static_mesh(unreal.load_asset(MESH_DIR + '/' + mesh))
        c.set_collision_profile_name('NoCollision')
        c.set_editor_property('can_ever_affect_navigation', False)
        rep['placed'][lab] = str(c.get_collision_enabled()).split('.')[-1]
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()

    # read back after the save
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    back = {}
    for a in ea.get_all_level_actors():
        lab = a.get_actor_label()
        if lab.startswith(HIDE_PREFIX) and isinstance(a, unreal.StaticMeshActor):
            c = a.static_mesh_component
            k = 'visible=%s %s' % (c.get_editor_property('visible'), str(c.get_collision_enabled()).split('.')[-1])
            back[k] = back.get(k, 0) + 1
        if lab in dict(MESHES):
            back[lab] = str(a.static_mesh_component.get_collision_profile_name())
    rep['readback'] = back
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_gadget_room.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubGadget] room COMPLETE')
