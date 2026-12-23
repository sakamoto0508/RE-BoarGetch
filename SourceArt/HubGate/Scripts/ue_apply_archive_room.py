"""Archive art pass, step 2: walls, ceiling and floor trim on L_Archive_Redesign_ArtPass (headless; run with the
editor closed). Re-runnable. L_Archive_Redesign is never opened.
1. MI_ArchCeil_Light (child of M_HubGate_Neon, cool white): the Archive's own instance for the luminous ceiling
   panels, so its brightness can be tuned here without touching the lobby's MI_HubCeil_Light.
   Import FBX/SM_ArchWall, SM_ArchCeiling, SM_ArchFloorTrim (build_archive_room.py) -> /Game/REBoarGetch/Levels/Lobby/Meshes/HubArchive
   with the hub materials (no collision).
2. Blockout dressing they replace loses its visuals only (none of it has collision): the proscenium light line, the
   apse neon fins, the nave ceiling beams, the oculus ring / disc, the blue wall graphic panels and the pale blue
   panel behind the return portal. The walls and ceilings themselves stay as the backing and keep their collision.
3. The six point lights: the blockout lit this small room with 2000 each, many times the lobby's light level, so auto
   exposure settled so low that every emissive part (light panels, neon, screens, the portal) read grey or black.
   They drop to 150 (exposure brings the room back up) and move down 100 cm (nave z 540, apse z 780 / 800), away
   from the new ceiling they were burning.
4. Place ArchWall / ArchCeiling / ArchFloorTrim at the origin (folder Archive_ArtPass/Room, NoCollision).
Writes Logs/ue_apply_archive_room.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Archive/L_Archive_Redesign_ArtPass'
MESH_DIR, MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Meshes/HubArchive', '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
HIDE_PREFIX = ('Proscenium_LightLine', 'ApseFin_', 'Ceiling_NaveBeam_', 'Oculus_Ring', 'Oculus_Disc', 'GraphicPanel_',
               'Wall_W_Panel')
MESHES = (('ArchWall', 'SM_ArchWall'), ('ArchCeiling', 'SM_ArchCeiling'), ('ArchFloorTrim', 'SM_ArchFloorTrim'))
CEIL_LIGHT = {'NeonColor': (0.96, 0.98, 1.0), 'Intensity': 9.0}
POINT_INTENSITY = 150.0
LIGHT_Z = {'Light_0': 540.0, 'Light_1': 540.0, 'Light_2': 540.0, 'Light_3': 780.0, 'Light_4': 780.0, 'Light_5': 800.0}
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
    path = MAT_DIR + '/MI_ArchCeil_Light'
    m = unreal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(
        'MI_ArchCeil_Light', MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    m.set_editor_property('parent', unreal.load_asset(MAT_DIR + '/M_HubGate_Neon'))
    mel.set_material_instance_vector_parameter_value(m, 'NeonColor', unreal.LinearColor(*CEIL_LIGHT['NeonColor'], 1.0))
    mel.set_material_instance_scalar_parameter_value(m, 'Intensity', CEIL_LIGHT['Intensity'])
    mel.update_material_instance(m)
    eal.save_loaded_asset(m)
    return m


try:
    mats = {k: unreal.load_asset(MAT_DIR + '/MI_HubGate_' + k) for k in ['White', 'Navy', 'Yellow', 'NeonBlue', 'PanelWhite', 'BluePanel']}
    mats.update({'Frost': unreal.load_asset(MAT_DIR + '/MI_HubWall_Frost'), 'CeilLight': make_light_mi(),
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
    rep['lights'] = {}
    for lab, z in LIGHT_Z.items():
        l = have[lab].get_actor_location()
        have[lab].set_actor_location(unreal.Vector(l.x, l.y, z), False, False)
        have[lab].get_component_by_class(unreal.PointLightComponent).set_editor_property('intensity', POINT_INTENSITY)
        rep['lights'][lab] = [round(l.x), round(l.y), z]
    rep['placed'] = {}
    for lab, mesh in MESHES:
        a = have.get(lab) or ea.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(roll=0, pitch=0, yaw=0))
        a.set_actor_label(lab)
        a.set_folder_path('Archive_ArtPass/Room')
        a.set_actor_location(unreal.Vector(0, 0, 0), False, False)
        a.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=0), False)
        c = a.static_mesh_component
        c.set_static_mesh(unreal.load_asset(MESH_DIR + '/' + mesh))
        c.set_collision_profile_name('NoCollision')
        c.set_editor_property('can_ever_affect_navigation', False)
        rep['placed'][lab] = str(c.get_collision_enabled()).split('.')[-1]
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_archive_room.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubArchive] room COMPLETE')
