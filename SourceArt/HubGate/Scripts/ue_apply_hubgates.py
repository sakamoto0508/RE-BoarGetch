"""Apply the lobby gate series (SM_HubGate_StageSelect / _GadgetLab / _Archive) to L_Lobby_Redesign.
Headless; run with the editor closed. Re-runnable. L_Lobby and the original portal / entrance Blueprints are not touched.

- BP_StageEntrance_Stage01_Redesign (already a copy): FrameMesh -> SM_HubGate_StageSelect, adds the energy ring and
  planet symbol, fits the existing portal surface into the new 500 x 625 opening.
- BP_Portal_ToGadgetLab_Redesign / BP_Portal_ToArchive_Redesign: duplicated from the unplaced originals; FrameMesh ->
  the new gate (rotation 0, scale 1), moving parts added, portal surface fitted to the 400 x 500 opening, the old
  primitive floor-guide cubes hidden. Destination / interaction settings come from the originals unchanged.
- L_Lobby_Redesign: places the two side portals on the left (-Y) and right (+Y) wall, front facing the plaza, and
  removes from the level the two boundary bollards that would stand inside them. The side BPs keep their original
  orientation (trigger and approach along local Y); only the gate mesh is turned to face that way.
Part transforms come from Logs/build_lobby_gates.json (gate-local cm, rot = pitch/yaw/roll).
Writes Logs/ue_apply_hubgates.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign'
G = '/Game/REBoarGetch/Levels/Lobby/Meshes/HubGates/'
BUILD = json.load(open(os.path.join(ROOT, 'Logs', 'build_lobby_gates.json')))
SURF_W, SURF_Z0, SURF_H = 17.6, 3.0, 23.0  # SM_DataPortal_Surface local extent (x width, z 3..26)
eal = unreal.EditorAssetLibrary
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
lib = unreal.SubobjectDataBlueprintFunctionLibrary
rep = {}


def handles(bp):
    out = {}
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        o = lib.get_object(lib.get_data(h))
        if o:
            out[o.get_name().replace('_GEN_VARIABLE', '')] = (h, o)
    return out


def ensure_mesh_comp(bp, name, parent_handle):
    hs = handles(bp)
    if name in hs:
        return hs[name][1]
    params = unreal.AddNewSubobjectParams(parent_handle=parent_handle, new_class=unreal.StaticMeshComponent, blueprint_context=bp)
    h, fail = sds.add_new_subobject(params)
    assert not str(fail), 'add %s: %s' % (name, fail)
    sds.rename_subobject(h, unreal.Text(name))
    return lib.get_object(lib.get_data(h))


def set_rel(o, loc, rot_pyr=(0, 0, 0), scale=(1, 1, 1)):
    o.set_editor_property('relative_location', unreal.Vector(*loc))
    o.set_editor_property('relative_rotation', unreal.Rotator(pitch=rot_pyr[0], yaw=rot_pyr[1], roll=rot_pyr[2]))
    o.set_editor_property('relative_scale3d', unreal.Vector(*scale))


def part(bp, frame_handle, name, mesh, loc, rot):
    c = ensure_mesh_comp(bp, name, frame_handle)
    c.set_editor_property('static_mesh', unreal.load_asset(G + mesh))
    c.set_editor_property('override_materials', [])
    c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    c.set_editor_property('can_ever_affect_navigation', False)
    set_rel(c, loc, rot)
    return c


def setup_gate(bp_path, gate_key, gate_mesh, floor_z, scale, extra, frame_yaw=0, surf_yaw=-90):
    bp = unreal.load_asset(bp_path)
    hs = handles(bp)
    fh, frame = hs['FrameMesh']
    info = {'frame_before': frame.get_editor_property('static_mesh').get_path_name().split('/')[-1]}
    frame.set_editor_property('static_mesh', unreal.load_asset(G + gate_mesh))
    frame.set_editor_property('override_materials', [])
    set_rel(frame, (0, 0, floor_z), (0, frame_yaw, 0))
    # existing portal field, fitted to the gate opening (bottom z 20, 500 x 625 x gate scale)
    surf = hs['PortalSurface'][1]
    w, h = 500 * scale, 625 * scale
    sx, sz = w / SURF_W, h / SURF_H
    set_rel(surf, (0, 0, floor_z + 20 - SURF_Z0 * sz), (0, surf_yaw, 0), (sx, sx, sz))
    info['surface_scale'] = [round(sx, 2), round(sz, 2)]
    for n in [k for k in hs if k.startswith('FloorGuide')]:
        hs[n][1].set_editor_property('visible', False)
        hs[n][1].set_editor_property('hidden_in_game', True)
        info.setdefault('hidden', []).append(n)
    parts = BUILD['gates'][gate_key].get('parts_relative_to_gate', {})
    for mesh, t in parts.items():
        part(bp, fh, mesh.replace('SM_HubGate_', 'Gate_'), mesh, t['loc'], t['rot_pyr'])
    extra(bp, fh)
    trig = hs.get('PortalTrigger') or hs.get('Trigger')
    if trig:
        e = trig[1].get_editor_property('box_extent')
        info['trigger_extent'] = [round(e.x), round(e.y), round(e.z)]
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert eal.save_loaded_asset(bp, False)
    info['components'] = sorted(handles(bp).keys())
    return info


def arms(bp, fh):
    ra = BUILD['gates']['GadgetLab']['robot_arms']
    for side, d in ra.items():
        for seg, mesh in (('base', 'ArmBase'), ('upper', 'ArmUpper'), ('fore', 'ArmFore'), ('gripper', 'ArmGripper')):
            p = d['pivots'][seg]
            part(bp, fh, 'Gate_Arm%s_%s' % (side, mesh.replace('Arm', '')), 'SM_HubGate_GadgetLab_' + mesh, p['loc'], p['rot_pyr'])


try:
    rep['stage'] = setup_gate('/Game/REBoarGetch/BP/Lobby/BP_StageEntrance_Stage01_Redesign', 'StageSelect', 'SM_HubGate_StageSelect', -130, 1.0, lambda bp, fh: None)
    # The side portal BPs face local +Y (Gadget) / -Y (Archive): their trigger is 320 wide along X and the old floor
    # guides sit on that side. Keep the actor orientation and turn only the gate (front = local -X) to match.
    for src, key, mesh, extra, fyaw in (('BP_Portal_ToGadgetLab', 'GadgetLab', 'SM_HubGate_GadgetLab', arms, -90),
                                        ('BP_Portal_ToArchive', 'Archive', 'SM_HubGate_Archive', lambda bp, fh: None, 90)):
        dst = '/Game/REBoarGetch/BP/Lobby/%s_Redesign' % src
        if not eal.does_asset_exist(dst):
            assert eal.duplicate_asset('/Game/REBoarGetch/BP/Lobby/' + src, dst)
        rep[key] = setup_gate(dst, key, mesh, -140, 0.8, extra, frame_yaw=fyaw, surf_yaw=0)

    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert w.get_path_name().startswith(LEVEL + '.'), w.get_path_name()
    ea = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    have = {a.get_actor_label(): a for a in ea.get_all_level_actors()}
    rep['removed'] = []
    for lab in ['Port_BoundaryBollard_0_-1360', 'Port_BoundaryCap_0_-1360', 'Port_BoundaryBollard_0_1360', 'Port_BoundaryCap_0_1360']:
        if lab in have:
            ea.destroy_actor(have.pop(lab))
            rep['removed'].append(lab)
    # actor yaw 0: the Gadget portal opens towards +Y and the Archive portal towards -Y, i.e. both face the plaza;
    # root is 140 cm above the floor
    for label, bp_name, loc, yaw in (('GadgetLab_Portal', 'BP_Portal_ToGadgetLab_Redesign', (0, -1240, 140), 0),
                                     ('Archive_Portal', 'BP_Portal_ToArchive_Redesign', (0, 1240, 140), 0)):
        cls = unreal.load_object(None, '/Game/REBoarGetch/BP/Lobby/%s.%s_C' % (bp_name, bp_name))
        a = have.get(label)
        if a is None or a.get_class() != cls:
            if a is not None:
                ea.destroy_actor(a)
            a = ea.spawn_actor_from_class(cls, unreal.Vector(*loc), unreal.Rotator(roll=0, pitch=0, yaw=yaw))
        a.set_actor_label(label)
        a.set_folder_path('Lobby_Visual/HubPortals')
        a.set_actor_location(unreal.Vector(*loc), False, False)
        a.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=yaw), False)
        rep.setdefault('placed', []).append([label, bp_name, list(loc), yaw])
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_hubgates.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubGate] hubgates COMPLETE')
