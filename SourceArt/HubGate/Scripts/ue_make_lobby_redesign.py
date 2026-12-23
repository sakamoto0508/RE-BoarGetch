"""Move the hub look pass onto a copy of the lobby (headless; run with the editor closed).
1. /Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign is created from the current L_Lobby (which carries the look pass).
2. L_Lobby gets the look pass taken back out: neon swaps, floor emblem, post-process and fill-light changes.
3. Copies used only by the redesign: BP_StageEntrance_Stage01_Redesign (frame = SM_HubGate_Stage) and
   MI_Hub_White / MI_Hub_PaleBlue / MI_Hub_Blue (copies of MI_Lobby_Ivory / Ice / Cyan, recoloured).
4. In L_Lobby_Redesign the entrance actor is replaced by the copied BP (same transform and settings) and every
   level mesh using the three shared MIs is pointed at the copies. Shared assets stay unchanged.
Writes Logs/ue_make_lobby_redesign.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC, DST = '/Game/REBoarGetch/Levels/Unused/L_Lobby', '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
BP_SRC, BP_DST = '/Game/REBoarGetch/BP/Lobby/BP_StageEntrance_Stage01', '/Game/REBoarGetch/BP/Lobby/BP_StageEntrance_Stage01_Redesign'
GATE = '/Game/REBoarGetch/Levels/Lobby/Meshes/SM_HubGate_Stage'
MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
MI_COPIES = {'/Game/REBoarGetch/Levels/Lobby/Materials/MI_Lobby_Ivory': ('MI_Hub_White', (0.84, 0.88, 0.93)),
             '/Game/REBoarGetch/Levels/Lobby/Materials/MI_Lobby_Ice': ('MI_Hub_PaleBlue', (0.55, 0.72, 0.95)),
             '/Game/REBoarGetch/Levels/Lobby/Materials/MI_Lobby_Cyan': ('MI_Hub_Blue', (0.02, 0.26, 0.80))}
NEON_OLD = '/Game/REBoarGetch/Levels/Lobby/Materials/M_Lobby_CyanEdge'
NEON_NEW = '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate/MI_HubGate_NeonBlue'
ENTRANCE = 'Stage01_UIEntrance'
COPY_PROPS = ['bRequiresInteraction', 'bOverrideTransition', 'Transition', 'StageConfig', 'StageCatalog']
eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
EA = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
rep = {}


def world_is(path):
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(path + '.'), w.get_path_name()


def label_map():
    return {a.get_actor_label(): a for a in EA.get_all_level_actors()}


def save_level():
    assert LES.save_current_level()


try:
    # 1. copy (only when it does not exist yet, so a re-run never overwrites later work)
    if not eal.does_asset_exist(DST):
        assert LES.new_level_from_template(DST, SRC)
        rep['copied'] = True
    # 2. take the look pass back out of L_Lobby
    unreal.EditorLoadingAndSavingUtils.load_map(SRC)
    world_is(SRC)
    neon_old = unreal.load_asset(NEON_OLD)
    undone = 0
    for a in EA.get_all_level_actors():
        if not isinstance(a, unreal.StaticMeshActor):
            continue
        c = a.static_mesh_component
        mesh = c.get_editor_property('static_mesh')
        for i, m in enumerate(c.get_materials()):
            if m and m.get_path_name().startswith(NEON_NEW + '.'):
                default = mesh.get_material(i) if mesh else None
                c.set_material(i, None if (default and default.get_path_name().startswith(NEON_OLD + '.')) else neon_old)
                undone += 1
    rep['lobby_neon_restored'] = undone
    lm = label_map()
    if 'LobbyArt_FloorEmblem' in lm:
        EA.destroy_actor(lm['LobbyArt_FloorEmblem'])
        rep['lobby_emblem_removed'] = True
    for a in EA.get_all_level_actors():
        if isinstance(a, unreal.PostProcessVolume):
            s = a.get_editor_property('settings')
            s.set_editor_property('override_auto_exposure_bias', False)
            s.set_editor_property('auto_exposure_bias', 1.0)
            s.set_editor_property('override_color_saturation', False)
            s.set_editor_property('color_saturation', unreal.Vector4(1, 1, 1, 1))
            s.set_editor_property('override_color_contrast', False)
            s.set_editor_property('color_contrast', unreal.Vector4(1, 1, 1, 1))
            a.set_editor_property('settings', s)
        if isinstance(a, unreal.RectLight) and a.get_actor_label().startswith('Architecture_AtriumFill'):
            a.get_component_by_class(unreal.RectLightComponent).set_editor_property('intensity', 1200.0)
    save_level()

    # 3. redesign-only copies
    if not eal.does_asset_exist(BP_DST):
        assert eal.duplicate_asset(BP_SRC, BP_DST)
    bp = unreal.load_asset(BP_DST)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    frame = next(lib.get_object(lib.get_data(h)) for h in sds.k2_gather_subobject_data_for_blueprint(bp)
                 if lib.get_object(lib.get_data(h)) and lib.get_object(lib.get_data(h)).get_name().startswith('FrameMesh'))
    frame.set_editor_property('static_mesh', unreal.load_asset(GATE))
    frame.set_editor_property('relative_rotation', unreal.Rotator(roll=0, pitch=0, yaw=0))
    frame.set_editor_property('relative_scale3d', unreal.Vector(1, 1, 1))
    frame.set_editor_property('override_materials', [])  # the Meshy frame carried a texture override on slot 0
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert eal.save_loaded_asset(bp, False)
    copies = {}
    for src, (name, col) in MI_COPIES.items():
        path = MAT_DIR + '/' + name
        if not eal.does_asset_exist(path):
            assert eal.duplicate_asset(src, path)
        mi = unreal.load_asset(path)
        mel.set_material_instance_vector_parameter_value(mi, 'Base Color', unreal.LinearColor(*col, 1.0))
        mel.update_material_instance(mi)
        eal.save_loaded_asset(mi)
        copies[src] = mi

    # 4. point the copy at them
    unreal.EditorLoadingAndSavingUtils.load_map(DST)
    world_is(DST)
    lm = label_map()
    old = lm.get(ENTRANCE)
    if old is not None and old.get_class().get_path_name().startswith(BP_SRC + '.'):
        cls = unreal.load_object(None, BP_DST + '.BP_StageEntrance_Stage01_Redesign_C')
        new = EA.spawn_actor_from_class(cls, old.get_actor_location(), old.get_actor_rotation())
        assert new, 'spawn failed'
        rep['entrance_props'] = {}
        for p in COPY_PROPS:
            try:
                new.set_editor_property(p, old.get_editor_property(p))
                rep['entrance_props'][p] = 'copied'
            except Exception as ex:
                rep['entrance_props'][p] = 'skip: %s' % ex
        folder = old.get_folder_path()
        EA.destroy_actor(old)
        new.set_actor_label(ENTRANCE)
        new.set_folder_path(folder)
    swapped = 0
    for a in EA.get_all_level_actors():
        for c in a.get_components_by_class(unreal.StaticMeshComponent):
            for i, m in enumerate(c.get_materials()):
                if not m:
                    continue
                key = m.get_path_name().split('.')[0]
                if key in copies:
                    c.set_material(i, copies[key])
                    swapped += 1
    rep['redesign_material_slots_swapped'] = swapped
    ent = label_map()[ENTRANCE]
    rep['redesign_entrance'] = {'class': ent.get_class().get_path_name(),
                                'frame': [c.get_editor_property('static_mesh').get_path_name()
                                          for c in ent.get_components_by_class(unreal.StaticMeshComponent)
                                          if c.get_name().startswith('FrameMesh')]}
    save_level()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_make_lobby_redesign.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubGate] redesign COMPLETE')
