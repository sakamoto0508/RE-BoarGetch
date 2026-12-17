"""Archive art pass, step 3: the return portal of L_Archive_Redesign_ArtPass (headless; run with the editor closed).
Re-runnable. BP_Portal_ReturnToLobby (shared with L_Archive_Redesign) and L_Archive_Redesign are not touched.
1. BP_Portal_ReturnToLobby_ArchiveArtPass is duplicated from BP_Portal_ReturnToLobby (only when it does not exist):
   - FrameMesh: the Meshy neon frame -> SM_HubGate_Archive, the same gate the lobby shows on the Archive side, so the
     player comes back through the gate they went in by. The nave is only 700 cm high, so the gate is scaled to 0.64
     (567 cm with the medal; opening 256 x 320 cm) and flattened to 0.45 in depth so it stays clear of the wall and of
     the player start; it faces the room (+X) and sits 20 cm forward of the actor.
   - Gate_Archive_Medal on top, as on the lobby gate.
   - PortalSurface: the old data-tunnel plane -> SM_HubPortal_Field with MI_HubPortal_Field_Default, fitted to the
     opening. The trigger, sound and all portal settings are the duplicated ones, unchanged.
2. In the level the ReturnToLobby actor is replaced by the copy at the same transform, label and folder, with every
   instance-editable portal setting copied over.
Writes Logs/ue_apply_archive_portal.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Archive/L_Archive_Redesign_ArtPass'
BP_SRC, BP_DST = '/Game/REBoarGetch/BP/Lobby/BP_Portal_ReturnToLobby', '/Game/REBoarGetch/BP/Lobby/BP_Portal_ReturnToLobby_ArchiveArtPass'
G = '/Game/REBoarGetch/Levels/Lobby/Meshes/HubGates/'
FIELD_MI = '/Game/REBoarGetch/Levels/Lobby/Materials/HubPortal/MI_HubPortal_Field_Default'
LABEL = 'ReturnToLobby'
K, DEPTH = 0.64, 0.45          # gate scale (width / height) and depth scale
FRAME_LOC = (20.0, 0.0, -140.0)  # actor root is 140 cm above the floor
FIELD_SCALE = 0.8 * K           # SM_HubPortal_Field matches the gate opening at 0.8 x gate scale
OPEN_BOTTOM = 20.0              # opening bottom in gate space
MEDAL = ((-30.0, 0.0, 790.0), (0.0, 0.0, 0.0))  # gate space, from build_lobby_gates
COPY_PROPS = ['GadgetId', 'Label', 'Action', 'DestinationAsset', 'Destination', 'TransitionStyle', 'bOverrideTransition',
              'Transition', 'TestVisualActors', 'TestBarrierActors', 'bClearTestTargetOnTravel', 'bRequiresInteraction',
              'TestLabel', 'GadgetLabels']
eal = unreal.EditorAssetLibrary
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
lib = unreal.SubobjectDataBlueprintFunctionLibrary
EA = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
rep = {}


def handles(bp):
    out = {}
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        o = lib.get_object(lib.get_data(h))
        if o:
            out[o.get_name().replace('_GEN_VARIABLE', '')] = (h, o)
    return out


def set_rel(o, loc, yaw=0.0, scale=(1, 1, 1)):
    o.set_editor_property('relative_location', unreal.Vector(*loc))
    o.set_editor_property('relative_rotation', unreal.Rotator(roll=0, pitch=0, yaw=yaw))
    o.set_editor_property('relative_scale3d', unreal.Vector(*scale))


def setup_bp():
    if not eal.does_asset_exist(BP_DST):
        assert eal.duplicate_asset(BP_SRC, BP_DST)
    bp = unreal.load_asset(BP_DST)
    hs = handles(bp)
    fh, frame = hs['FrameMesh']
    frame.set_editor_property('static_mesh', unreal.load_asset(G + 'SM_HubGate_Archive'))
    frame.set_editor_property('override_materials', [])
    set_rel(frame, FRAME_LOC, 180.0, (DEPTH, K, K))
    if 'Gate_Archive_Medal' in hs:
        medal = hs['Gate_Archive_Medal'][1]
    else:
        h, fail = sds.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=fh, new_class=unreal.StaticMeshComponent, blueprint_context=bp))
        assert not str(fail), fail
        sds.rename_subobject(h, unreal.Text('Gate_Archive_Medal'))
        medal = lib.get_object(lib.get_data(h))
    medal.set_editor_property('static_mesh', unreal.load_asset(G + 'SM_HubGate_Archive_Medal'))
    medal.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    medal.set_editor_property('can_ever_affect_navigation', False)
    set_rel(medal, MEDAL[0])
    surf = hs['PortalSurface'][1]
    surf.set_editor_property('static_mesh', unreal.load_asset(G + 'SM_HubPortal_Field'))
    surf.set_editor_property('override_materials', [unreal.load_asset(FIELD_MI)])
    set_rel(surf, (FRAME_LOC[0], 0.0, FRAME_LOC[2] + OPEN_BOTTOM * K), 180.0, (FIELD_SCALE,) * 3)
    surf.set_editor_property('cast_shadow', False)
    surf.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert eal.save_loaded_asset(bp, False)
    return sorted(handles(bp).keys())


try:
    rep['components'] = setup_bp()
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    old = next(a for a in EA.get_all_level_actors() if a.get_actor_label() == LABEL)
    cls = unreal.load_object(None, BP_DST + '.BP_Portal_ReturnToLobby_ArchiveArtPass_C')
    if old.get_class() != cls:
        new = EA.spawn_actor_from_class(cls, old.get_actor_location(), old.get_actor_rotation())
        assert new, 'spawn failed'
        rep['props'] = {}
        for p in COPY_PROPS:
            try:
                new.set_editor_property(p, old.get_editor_property(p))
                rep['props'][p] = str(old.get_editor_property(p))[:120]
            except Exception as ex:
                rep['props'][p] = 'skip: %s' % ex
        folder = old.get_folder_path()
        EA.destroy_actor(old)
        new.set_actor_label(LABEL)
        new.set_folder_path(folder)
    a = next(a for a in EA.get_all_level_actors() if a.get_actor_label() == LABEL)
    rep['actor'] = {'class': a.get_class().get_path_name(), 'loc': str(a.get_actor_location()), 'yaw': a.get_actor_rotation().yaw,
                    'destination': str(a.get_editor_property('Destination')), 'transition_style': str(a.get_editor_property('TransitionStyle'))}
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_archive_portal.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubArchive] portal COMPLETE')
