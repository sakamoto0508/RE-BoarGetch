"""Hub palette pass: white / neon blue / yellow (headless; run with the editor closed). Re-runnable.
- Shared hub material instances: Ivory -> white, Ice -> pale blue, Cyan -> blue. These MIs are used by every hub
  level (Lobby, Archive, Gadget Lab), so all three move to the same palette.
- L_Lobby only: level meshes using M_Lobby_CyanEdge switch to MI_HubGate_NeonBlue, the floor emblem is placed on the
  plaza in front of the player start, exposure is pulled down so the white no longer blows out, the atrium fill
  lights are dimmed for contrast. Blueprint components are not touched.
Writes Logs/ue_apply_lobby_look.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
mel, eal = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
PALETTE = {'/Game/REBoarGetch/Levels/Lobby/Materials/MI_Lobby_Ivory': (0.84, 0.88, 0.93),
           '/Game/REBoarGetch/Levels/Lobby/Materials/MI_Lobby_Ice': (0.55, 0.72, 0.95),
           '/Game/REBoarGetch/Levels/Lobby/Materials/MI_Lobby_Cyan': (0.02, 0.26, 0.80)}
NEON_OLD = '/Game/REBoarGetch/Levels/Lobby/Materials/M_Lobby_CyanEdge'
NEON_NEW = '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate/MI_HubGate_NeonBlue'
EMBLEM = '/Game/REBoarGetch/Levels/Lobby/Meshes/SM_HubFloorEmblem'
EMBLEM_LABEL, EMBLEM_LOC = 'LobbyArt_FloorEmblem', unreal.Vector(-330, 0, 31.3)
rep = {'palette': {}, 'neon_swapped': [], 'level': {}}
try:
    for p, c in PALETTE.items():
        mi = unreal.load_asset(p)
        old = mel.get_material_instance_vector_parameter_value(mi, 'Base Color')
        mel.set_material_instance_vector_parameter_value(mi, 'Base Color', unreal.LinearColor(*c, 1.0))
        mel.update_material_instance(mi)
        eal.save_loaded_asset(mi)
        rep['palette'][p] = {'old': [round(old.r, 3), round(old.g, 3), round(old.b, 3)], 'new': c,
                             'referencers': [str(r) for r in eal.find_package_referencers_for_asset(p, False)][:20]}

    unreal.EditorLoadingAndSavingUtils.load_map('/Game/REBoarGetch/Levels/Unused/L_Lobby')
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert world.get_path_name().startswith('/Game/REBoarGetch/Levels/Unused/L_Lobby'), world.get_path_name()
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actors = ea.get_all_level_actors()
    neon = unreal.load_asset(NEON_NEW)
    for a in actors:
        if not isinstance(a, unreal.StaticMeshActor):
            continue
        c = a.static_mesh_component
        for i, m in enumerate(c.get_materials()):
            if m and m.get_path_name().startswith(NEON_OLD + '.'):
                c.set_material(i, neon)
                rep['neon_swapped'].append(a.get_actor_label())

    emblem = next((a for a in actors if a.get_actor_label() == EMBLEM_LABEL), None)
    if emblem is None:
        emblem = ea.spawn_actor_from_class(unreal.StaticMeshActor, EMBLEM_LOC, unreal.Rotator(roll=0, pitch=0, yaw=0))
        emblem.set_actor_label(EMBLEM_LABEL)
    emblem.set_actor_location(EMBLEM_LOC, False, False)
    emblem.set_folder_path('Lobby_Visual/HubGate')
    emblem.static_mesh_component.set_static_mesh(unreal.load_asset(EMBLEM))
    emblem.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    emblem.static_mesh_component.set_editor_property('can_ever_affect_navigation', False)
    emblem.static_mesh_component.set_editor_property('cast_shadow', False)
    rep['level']['emblem'] = emblem.get_path_name()

    for a in actors:
        if isinstance(a, unreal.PostProcessVolume):
            s = a.get_editor_property('settings')
            s.set_editor_property('override_auto_exposure_bias', True)
            s.set_editor_property('auto_exposure_bias', 0.4)
            # 下限の理由は ue_apply_facility_exposure.py
            s.set_editor_property('override_auto_exposure_min_brightness', True)
            s.set_editor_property('auto_exposure_min_brightness', 3.8)
            s.set_editor_property('override_color_saturation', True)
            s.set_editor_property('color_saturation', unreal.Vector4(1.12, 1.12, 1.12, 1.0))
            s.set_editor_property('override_color_contrast', True)
            s.set_editor_property('color_contrast', unreal.Vector4(1.08, 1.08, 1.08, 1.0))
            a.set_editor_property('settings', s)
            rep['level']['pp'] = a.get_actor_label()
        if isinstance(a, unreal.RectLight) and a.get_actor_label().startswith('Architecture_AtriumFill'):
            a.get_component_by_class(unreal.RectLightComponent).set_editor_property('intensity', 850.0)
            rep['level'].setdefault('fill', []).append(a.get_actor_label())
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_lobby_look.json'), 'w').write(json.dumps(rep, indent=1))
unreal.log_warning('[HubGate] lobby COMPLETE')
