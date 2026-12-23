"""Gadget Lab art pass, step 4: the test bay and the test gate on L_GadgetLab_Redesign_ArtPass (headless; run with the
editor closed). Re-runnable. L_GadgetLab_Redesign and BP_Portal_GadgetTest are never changed.
1. Import FBX/SM_GadTestBay (build_gadget_testbay.py) -> /Game/REBoarGetch/Levels/Lobby/Meshes/HubGadget (no collision). Every Bay_*
   blockout primitive loses its visuals only; its collision stays exactly as it was.
2. BP_Portal_GadgetTest_GadgetArtPass is duplicated from BP_Portal_GadgetTest (only when it does not exist):
   - FrameMesh: the Meshy neon frame -> SM_HubGate_GadgetLab with its gear and both robot arms, the gate the lobby
     shows on the Gadget Lab side. The bay is 640 cm high and 400 cm deep, so the gate is scaled to 0.70 (605 cm high,
     opening 280 x 350 cm) and to 0.60 in depth, and sits 50 cm forward of the actor, facing the room (-X).
   - PortalSurface: the old data-tunnel plane -> SM_HubPortal_Field with MI_HubPortal_Field_Default, fitted to the
     opening. Its component tags (shown only when the test level is ready) are kept.
   - TestBarrier (tagged; the code hides it and drops its collision when the test is ready): fitted to the new
     opening (270 x 340 cm, in the field plane) and given the gate glass, so the closed gate reads as a glass
     shutter with the field glowing behind it.
   - TestPad (tagged): a thin neon strip on the platform in front of the gate instead of the cyan slab inside it.
   - TestSign (the test label text, tagged): moved from the back wall, where the new gate would hide it, to the front
     of the bay's door header, centred vertically.
   The trigger, sound and all portal settings are the duplicated ones, unchanged.
3. In the level the HubTestTrigger actor is replaced by the copy at the same transform, label and folder, with every
   instance-editable portal setting copied over, and every FacilitySign that took its proximity from the old actor is
   pointed at the new one.
4. Place GadTestBay at the origin (folder GadgetLab_ArtPass/TestBay, NoCollision) and read everything back.
Also checks L_Archive_Redesign_ArtPass, whose return portal was replaced the same way: any FacilitySign there whose
proximity source was lost is pointed back at the portal with the label it had in L_Archive_Redesign (read only).
Writes Logs/ue_apply_gadget_testbay.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/GadgetLab/L_GadgetLab_Redesign_ArtPass'
ARCH_SRC, ARCH_DST = '/Game/REBoarGetch/Levels/Unused/L_Archive_Redesign', '/Game/REBoarGetch/Levels/Archive/L_Archive_Redesign_ArtPass'
BP_SRC, BP_DST = '/Game/REBoarGetch/BP/Lobby/BP_Portal_GadgetTest', '/Game/REBoarGetch/BP/Lobby/BP_Portal_GadgetTest_GadgetArtPass'
MESH_DIR, MAT_DIR = '/Game/REBoarGetch/Levels/Lobby/Meshes/HubGadget', '/Game/REBoarGetch/Levels/Lobby/Materials/HubGate'
G = '/Game/REBoarGetch/Levels/Lobby/Meshes/HubGates/'
FIELD_MI = '/Game/REBoarGetch/Levels/Lobby/Materials/HubPortal/MI_HubPortal_Field_Default'
BUILD = json.load(open(os.path.join(ROOT, 'Logs', 'build_lobby_gates.json')))
LABEL = 'HubTestTrigger'
HIDE_PREFIX = ('Bay_',)
MESH = 'SM_GadTestBay'
K, DEPTH = 0.70, 0.60
FRAME_LOC = (-50.0, 0.0, -140.0)   # actor root is 140 cm above the platform
OPEN_BOTTOM, OPEN_W, OPEN_H = 20.0, 400.0, 500.0  # gate opening at scale 1 (bottom in gate space)
FIELD_SCALE = 0.8 * K
SIGN_LOC = (-384.0, 0.0, 560.0)     # front of the door header (x 1016, z 760)
COPY_PROPS = ['GadgetId', 'Label', 'Action', 'DestinationAsset', 'Destination', 'TransitionStyle', 'bOverrideTransition',
              'Transition', 'TestVisualActors', 'TestBarrierActors', 'bClearTestTargetOnTravel', 'bRequiresInteraction',
              'TestLabel', 'GadgetLabels', 'TestPreviewClasses']
eal = unreal.EditorAssetLibrary
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
lib = unreal.SubobjectDataBlueprintFunctionLibrary
EA = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
tools = unreal.AssetToolsHelpers.get_asset_tools()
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


def setup_bp():
    if not eal.does_asset_exist(BP_DST):
        assert eal.duplicate_asset(BP_SRC, BP_DST)
    bp = unreal.load_asset(BP_DST)
    hs = handles(bp)
    fh, frame = hs['FrameMesh']
    frame.set_editor_property('static_mesh', unreal.load_asset(G + 'SM_HubGate_GadgetLab'))
    frame.set_editor_property('override_materials', [])
    set_rel(frame, FRAME_LOC, (0, 0, 0), (DEPTH, K, K))
    for mesh, t in BUILD['gates']['GadgetLab'].get('parts_relative_to_gate', {}).items():
        part(bp, fh, mesh.replace('SM_HubGate_', 'Gate_'), mesh, t['loc'], t['rot_pyr'])
    for side, d in BUILD['gates']['GadgetLab']['robot_arms'].items():
        for seg, mesh in (('base', 'ArmBase'), ('upper', 'ArmUpper'), ('fore', 'ArmFore'), ('gripper', 'ArmGripper')):
            p = d['pivots'][seg]
            part(bp, fh, 'Gate_Arm%s_%s' % (side, mesh.replace('Arm', '')), 'SM_HubGate_GadgetLab_' + mesh, p['loc'], p['rot_pyr'])
    surf = hs['PortalSurface'][1]
    surf.set_editor_property('static_mesh', unreal.load_asset(G + 'SM_HubPortal_Field'))
    surf.set_editor_property('override_materials', [unreal.load_asset(FIELD_MI)])
    set_rel(surf, (FRAME_LOC[0], 0.0, FRAME_LOC[2] + OPEN_BOTTOM * K), (0, 0, 0), (FIELD_SCALE,) * 3)
    surf.set_editor_property('cast_shadow', False)
    surf.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    bottom, top = FRAME_LOC[2] + OPEN_BOTTOM * K, FRAME_LOC[2] + (OPEN_BOTTOM + OPEN_H) * K
    bar = hs['TestBarrier'][1]
    set_rel(bar, (FRAME_LOC[0] + 6, 0.0, (bottom + top) / 2), (0, 0, 0), (0.06, (OPEN_W * K - 10) / 100.0, (top - bottom - 10) / 100.0))
    bar.set_editor_property('override_materials', [unreal.load_asset(MAT_DIR + '/M_HubGate_Glass')])
    pad = hs['TestPad'][1]
    set_rel(pad, (-240.0, 0.0, -139.4), (0, 0, 0), (0.6, OPEN_W * K / 100.0, 0.012))
    pad.set_editor_property('override_materials', [unreal.load_asset(MAT_DIR + '/MI_HubGate_NeonBlue')])
    sign = hs['TestSign'][1]
    info = {}
    for k in ('text', 'world_size', 'horizontal_alignment', 'vertical_alignment', 'text_render_color'):
        try:
            info[k] = str(sign.get_editor_property(k))
        except Exception as ex:
            info[k] = 'n/a'
    set_rel(sign, SIGN_LOC, (0, 180, 0))
    try:
        sign.set_editor_property('vertical_alignment', unreal.VerticalTextAligment.EVRTA_TEXT_CENTER)
    except Exception as ex:
        info['valign_error'] = str(ex)
    for n, (h, o) in hs.items():
        if isinstance(o, unreal.PrimitiveComponent):
            info.setdefault('tags', {})[n] = [str(t) for t in o.get_editor_property('component_tags')]
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert eal.save_loaded_asset(bp, False)
    info['components'] = sorted(handles(bp).keys())
    return info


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
    mats = {k: unreal.load_asset(MAT_DIR + '/MI_HubGate_' + k) for k in ['White', 'Navy', 'Yellow', 'NeonBlue', 'PanelWhite', 'BluePanel']}
    mats.update({'CeilLight': unreal.load_asset(MAT_DIR + '/MI_GadCeil_Light'),
                 'Floor': unreal.load_asset('/Game/REBoarGetch/Levels/Lobby/Materials/HubFloor/MI_HubFloor_Tile')})
    assert all(mats.values()), [k for k, v in mats.items() if not v]
    rep['import'] = import_mesh(MESH, mats)

    level_world(LEVEL)
    rep['signs_before'] = sign_sources()
    have = {a.get_actor_label(): a for a in EA.get_all_level_actors()}
    rep['hidden'] = {}
    for lab, a in have.items():
        if lab.startswith(HIDE_PREFIX) and isinstance(a, unreal.StaticMeshActor):
            c = a.static_mesh_component
            c.set_editor_property('visible', False)
            c.set_editor_property('hidden_in_game', True)
            rep['hidden'][lab] = coll(c)
    old = have[LABEL]
    cls = unreal.load_object(None, BP_DST + '.BP_Portal_GadgetTest_GadgetArtPass_C')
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
    a = have.get('GadTestBay') or EA.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(roll=0, pitch=0, yaw=0))
    a.set_actor_label('GadTestBay')
    a.set_folder_path('GadgetLab_ArtPass/TestBay')
    a.set_actor_location(unreal.Vector(0, 0, 0), False, False)
    a.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=0), False)
    c = a.static_mesh_component
    c.set_static_mesh(unreal.load_asset(MESH_DIR + '/' + MESH))
    c.set_collision_profile_name('NoCollision')
    c.set_editor_property('can_ever_affect_navigation', False)
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()

    level_world(LEVEL)  # read back after the save
    back = {}
    for a in EA.get_all_level_actors():
        lab = a.get_actor_label()
        if lab.startswith(HIDE_PREFIX) and isinstance(a, unreal.StaticMeshActor):
            k = 'visible=%s %s' % (a.static_mesh_component.get_editor_property('visible'), coll(a.static_mesh_component))
            back[k] = back.get(k, 0) + 1
        elif lab == 'GadTestBay':
            back[lab] = str(a.static_mesh_component.get_collision_profile_name())
        elif lab == LABEL:
            back[lab] = {'class': a.get_class().get_name(), 'loc': str(a.get_actor_location()),
                         'action': str(a.get_editor_property('Action')), 'transition': str(a.get_editor_property('Transition'))}
    rep['readback'] = back
    rep['signs_after'] = sign_sources()

    # Archive copy: signs whose proximity source was lost when its return portal was replaced
    level_world(ARCH_SRC)
    arch_src = sign_sources()
    level_world(ARCH_DST)
    arch_dst = sign_sources()
    rep['archive_signs'] = {'original': arch_src, 'copy_before': arch_dst}
    fix = {lab: src for lab, src in arch_src.items() if src and arch_dst.get(lab) is None and lab in arch_dst}
    if fix:
        by_label = {a.get_actor_label(): a for a in EA.get_all_level_actors()}
        for lab, src in fix.items():
            by_label[lab].set_editor_property('proximity_source', by_label[src])
        assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
        level_world(ARCH_DST)
        rep['archive_signs']['copy_after'] = sign_sources()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
open(os.path.join(ROOT, 'Logs', 'ue_apply_gadget_testbay.json'), 'w').write(json.dumps(rep, indent=1, default=str))
unreal.log_warning('[HubGadget] testbay COMPLETE')
