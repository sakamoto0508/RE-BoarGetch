"""Gadget Lab art pass, step 6: the return portal of L_GadgetLab_Redesign_ArtPass (headless; run with the editor
closed). Re-runnable. BP_Portal_LabReturnToLobby and L_GadgetLab_Redesign are never changed.
1. BP_Portal_LabReturnToLobby_GadgetArtPass is duplicated from BP_Portal_LabReturnToLobby (only when it does not exist):
   - FrameMesh: the Meshy neon frame -> SM_HubGate_GadgetLab with its gear and both robot arms, the same gate the
     lobby shows on the Gadget Lab side, so the player comes back through the gate they went in by. It stands on the
     entry deck in front of the navy portal surround (opening y +-270, up to z 690), scaled to 0.64 (opening 256 x
     320 cm) and to 0.60 in depth, facing the room (+X) 20 cm forward of the actor.
   - PortalSurface: the old data-tunnel plane -> SM_HubPortal_Field with MI_HubPortal_Field_Default, fitted to the
     opening. The trigger, sound and all portal settings are the duplicated ones, unchanged.
2. In the level the ReturnToLobby actor is replaced by the copy at the same transform, label and folder, with every
   instance-editable portal setting copied over, and every FacilitySign that took its proximity from the old actor is
   pointed at the new one. The return sign is lifted above the gate's gear so it does not cover it.
3. Everything is read back after the save.
Writes Logs/ue_apply_gadget_portal.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/GadgetLab/L_GadgetLab_Redesign_ArtPass'
BP_SRC, BP_DST = '/Game/REBoarGetch/BP/Lobby/BP_Portal_LabReturnToLobby', '/Game/REBoarGetch/BP/Lobby/BP_Portal_LabReturnToLobby_GadgetArtPass'
G = '/Game/REBoarGetch/Levels/Lobby/Meshes/HubGates/'
FIELD_MI = '/Game/REBoarGetch/Levels/Lobby/Materials/HubPortal/MI_HubPortal_Field_Default'
BUILD = json.load(open(os.path.join(ROOT, 'Logs', 'build_lobby_gates.json')))
LABEL, SIGN = 'ReturnToLobby', 'Sign_Return_MainLobby'
K, DEPTH = 0.64, 0.60
FRAME_LOC = (20.0, 0.0, -140.0)    # actor root is 140 cm above the entry deck (z 150)
OPEN_BOTTOM = 20.0                 # gate opening bottom in gate space
FIELD_SCALE = 0.8 * K
SIGN_Z = float(os.environ.get('GAD_SIGN_Z', '0')) or None   # world z for the return sign (None keeps it)
COPY_PROPS = ['GadgetId', 'Label', 'Action', 'DestinationAsset', 'Destination', 'TransitionStyle', 'bOverrideTransition',
              'Transition', 'TestVisualActors', 'TestBarrierActors', 'bClearTestTargetOnTravel', 'bRequiresInteraction',
              'TestLabel', 'GadgetLabels', 'TestPreviewClasses']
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


def set_rel(o, loc, rot_pyr=(0, 0, 0), scale=(1, 1, 1)):
    o.set_editor_property('relative_location', unreal.Vector(*loc))
    o.set_editor_property('relative_rotation', unreal.Rotator(pitch=rot_pyr[0], yaw=rot_pyr[1], roll=rot_pyr[2]))
    o.set_editor_property('relative_scale3d', unreal.Vector(*scale))


def part(bp, fh, name, mesh, loc, rot):
    hs = handles(bp)
    if name in hs:
        c = hs[name][1]
    else:
        h, fail = sds.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=fh, new_class=unreal.StaticMeshComponent, blueprint_context=bp))
        assert not str(fail), fail
        sds.rename_subobject(h, unreal.Text(name))
        c = lib.get_object(lib.get_data(h))
    c.set_editor_property('static_mesh', unreal.load_asset(G + mesh))
    c.set_editor_property('override_materials', [])
    c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    c.set_editor_property('can_ever_affect_navigation', False)
    set_rel(c, loc, rot)


def coll(c):
    return str(c.get_collision_enabled()).split('.')[-1].split(':')[0]


def setup_bp():
    if not eal.does_asset_exist(BP_DST):
        assert eal.duplicate_asset(BP_SRC, BP_DST)
    bp = unreal.load_asset(BP_DST)
    hs = handles(bp)
    before = {n: (o.get_class().get_name(), str(o.get_editor_property('relative_location'))) for n, (h, o) in hs.items()
              if isinstance(o, unreal.SceneComponent)}
    fh, frame = hs['FrameMesh']
    frame.set_editor_property('static_mesh', unreal.load_asset(G + 'SM_HubGate_GadgetLab'))
    frame.set_editor_property('override_materials', [])
    set_rel(frame, FRAME_LOC, (0, 180, 0), (DEPTH, K, K))
    for mesh, t in BUILD['gates']['GadgetLab'].get('parts_relative_to_gate', {}).items():
        part(bp, fh, mesh.replace('SM_HubGate_', 'Gate_'), mesh, t['loc'], t['rot_pyr'])
    for side, d in BUILD['gates']['GadgetLab']['robot_arms'].items():
        for seg, mesh in (('base', 'ArmBase'), ('upper', 'ArmUpper'), ('fore', 'ArmFore'), ('gripper', 'ArmGripper')):
            p = d['pivots'][seg]
            part(bp, fh, 'Gate_Arm%s_%s' % (side, mesh.replace('Arm', '')), 'SM_HubGate_GadgetLab_' + mesh, p['loc'], p['rot_pyr'])
    surf = hs['PortalSurface'][1]
    surf.set_editor_property('static_mesh', unreal.load_asset(G + 'SM_HubPortal_Field'))
    surf.set_editor_property('override_materials', [unreal.load_asset(FIELD_MI)])
    set_rel(surf, (FRAME_LOC[0], 0.0, FRAME_LOC[2] + OPEN_BOTTOM * K), (0, 180, 0), (FIELD_SCALE,) * 3)
    surf.set_editor_property('cast_shadow', False)
    surf.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert eal.save_loaded_asset(bp, False)
    hs = handles(bp)
    return {'before': before, 'frame_collision': coll(hs['FrameMesh'][1]), 'components': sorted(hs.keys())}


def sign_sources():
    out = {}
    for a in EA.get_all_level_actors():
        if isinstance(a, unreal.FacilitySign):
            src = a.get_editor_property('proximity_source')
            out[a.get_actor_label()] = src.get_actor_label() if src else None
    return out


def level_world(path):
    unreal.EditorLoadingAndSavingUtils.load_map(path)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(path + '.'), w.get_path_name()


try:
    rep['bp'] = setup_bp()
    level_world(LEVEL)
    rep['signs_before'] = sign_sources()
    have = {a.get_actor_label(): a for a in EA.get_all_level_actors()}
    old = have[LABEL]
    cls = unreal.load_object(None, BP_DST + '.BP_Portal_LabReturnToLobby_GadgetArtPass_C')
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
        rep['retargeted'] = []
        for a in EA.get_all_level_actors():
            if isinstance(a, unreal.FacilitySign) and a.get_editor_property('proximity_source') == old:
                a.set_editor_property('proximity_source', new)
                rep['retargeted'].append(a.get_actor_label())
        folder = old.get_folder_path()
        EA.destroy_actor(old)
        new.set_actor_label(LABEL)
        new.set_folder_path(folder)
    if SIGN_Z and SIGN in have:
        s = have[SIGN]
        l = s.get_actor_location()
        s.set_actor_location(unreal.Vector(l.x, l.y, SIGN_Z), False, False)
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()

    level_world(LEVEL)  # read back after the save
    by = {a.get_actor_label(): a for a in EA.get_all_level_actors()}
    a = by[LABEL]
    rep['readback'] = {'class': a.get_class().get_name(), 'loc': str(a.get_actor_location()), 'yaw': a.get_actor_rotation().yaw,
                       'action': str(a.get_editor_property('Action')), 'destination': str(a.get_editor_property('Destination')),
                       'transition_style': str(a.get_editor_property('TransitionStyle')),
                       'collision': {c.get_name(): coll(c) for c in a.get_components_by_class(unreal.PrimitiveComponent)},
                       'sign_loc': str(by[SIGN].get_actor_location()) if SIGN in by else None}
    rep['signs_after'] = sign_sources()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_gadget_portal.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubGadget] portal COMPLETE')
