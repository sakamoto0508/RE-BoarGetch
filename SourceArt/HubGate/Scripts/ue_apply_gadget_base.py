"""Gadget Lab art pass, step 1 (headless; run with the editor closed). Works only on a copy:
1. /Game/REBoarGetch/Levels/GadgetLab/L_GadgetLab_Redesign_ArtPass is created from L_GadgetLab_Redesign (only when it does not exist yet, so a
   re-run never overwrites later work). L_GadgetLab_Redesign itself is only read.
2. The potted bushes, their planters and soil discs are removed: the lab has no nature. The planters had collision,
   so four small floor obstacles go away with them.
3. Every level mesh slot using the old shared lobby materials, or the Clinic pack's pod materials, gets a
   per-component override to the hub palette (the shared materials are not changed):
     M_Architecture_SoftWhite -> MI_HubGate_White (Floor_Main -> MI_HubFloor_Tile)
     M_Architecture_CeilingWhite -> MI_HubGate_PanelWhite, MI_Lobby_Navy -> MI_HubGate_Navy,
     MI_Lobby_Yellow -> MI_HubGate_Yellow, MI_Lobby_Ice -> MI_Hub_PaleBlue, M_Lobby_CyanEdge / MI_Lobby_Cyan ->
     MI_HubGate_NeonBlue, Clinic MI_Glass -> M_HubGate_Glass (clear pale blue), Clinic MI_LightGrey -> MI_HubGate_White.
   Blueprint actors (portals, terminal, collection pod, displays, test targets) keep their own materials.
4. An unbound post process volume with the lobby's look (exposure bias 0.4, bloom 0.35, saturation 1.12,
   contrast 1.08).
Re-runnable: every value is set absolutely. Writes Logs/ue_apply_gadget_base.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC, DST = '/Game/REBoarGetch/Levels/Unused/L_GadgetLab_Redesign', '/Game/REBoarGetch/Levels/GadgetLab/L_GadgetLab_Redesign_ArtPass'
NATURE_PREFIX = ('Plant-1', 'Plant1', 'Plant_Extra_', 'Planter_')
FLOORS = ('Floor_Main',)
HG = '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate/'
CLINIC = '/Game/ThirdParty/Clinic/Materials/MaterialInstances/'
REMAP = {'/Game/REBoarGetch/Levels/Lobby/Materials/M_Architecture_SoftWhite': HG + 'MI_HubGate_White',
         '/Game/REBoarGetch/Levels/Lobby/Materials/M_Architecture_CeilingWhite': HG + 'MI_HubGate_PanelWhite',
         '/Game/REBoarGetch/Levels/Lobby/Materials/MI_Lobby_Navy': HG + 'MI_HubGate_Navy',
         '/Game/REBoarGetch/Levels/Lobby/Materials/MI_Lobby_Yellow': HG + 'MI_HubGate_Yellow',
         '/Game/REBoarGetch/Levels/Lobby/Materials/MI_Lobby_Ice': HG + 'MI_Hub_PaleBlue',
         '/Game/REBoarGetch/Levels/Lobby/Materials/M_Lobby_CyanEdge': HG + 'MI_HubGate_NeonBlue',
         '/Game/REBoarGetch/Levels/Lobby/Materials/MI_Lobby_Cyan': HG + 'MI_HubGate_NeonBlue',
         CLINIC + 'MI_Glass': HG + 'M_HubGate_Glass',
         CLINIC + 'MI_LightGrey': HG + 'MI_HubGate_White'}
FLOOR_TILE = '/Game/REBoarGetch/Levels/Lobby/Materials/HubFloor/MI_HubFloor_Tile'
PP_LABEL = 'GadgetLabPostProcess'
eal = unreal.EditorAssetLibrary
LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
EA = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
rep = {'removed': [], 'swapped': {}}

try:
    if not eal.does_asset_exist(DST):
        assert LES.new_level_from_template(DST, SRC)
        rep['copied'] = True
    unreal.EditorLoadingAndSavingUtils.load_map(DST)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(DST + '.'), w.get_path_name()

    for a in EA.get_all_level_actors():
        if a.get_actor_label().startswith(NATURE_PREFIX) and isinstance(a, unreal.StaticMeshActor):
            rep['removed'].append(a.get_actor_label())
            EA.destroy_actor(a)

    new = {k: unreal.load_asset(v) for k, v in REMAP.items()}
    tile = unreal.load_asset(FLOOR_TILE)
    assert all(new.values()) and tile, [k for k, v in new.items() if not v]
    for a in EA.get_all_level_actors():
        if not isinstance(a, unreal.StaticMeshActor):
            continue
        lab = a.get_actor_label()
        c = a.static_mesh_component
        done = []
        for i, m in enumerate(c.get_materials()):
            key = m.get_path_name().split('.')[0] if m else None
            if lab in FLOORS:
                c.set_material(i, tile)
                done.append('MI_HubFloor_Tile')
            elif key in new:
                c.set_material(i, new[key])
                done.append(REMAP[key].rsplit('/', 1)[1])
        if done:
            rep['swapped'][lab] = sorted(set(done))

    ppv = next((a for a in EA.get_all_level_actors() if isinstance(a, unreal.PostProcessVolume)), None)
    if ppv is None:
        ppv = EA.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 300))
        ppv.set_actor_label(PP_LABEL)
        ppv.set_folder_path('GadgetLab_ArtPass/Look')
    ppv.set_editor_property('unbound', True)
    s = ppv.get_editor_property('settings')
    for k, v in (('auto_exposure_bias', 0.4), ('auto_exposure_min_brightness', 2.0),  # 下限の理由は ue_apply_facility_exposure.py
                 ('bloom_intensity', 0.35),
                 ('color_saturation', unreal.Vector4(1.12, 1.12, 1.12, 1.0)),
                 ('color_contrast', unreal.Vector4(1.08, 1.08, 1.08, 1.0))):
        s.set_editor_property('override_' + k, True)
        s.set_editor_property(k, v)
    ppv.set_editor_property('settings', s)
    rep['pp'] = ppv.get_actor_label()
    assert LES.save_current_level()
    rep['swapped_count'] = len(rep['swapped'])
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_gadget_base.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubGadget] base COMPLETE')
