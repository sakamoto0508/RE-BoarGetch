"""Camera wall of the three return portals. Re-runnable; run inside the editor (py "<this file>") or headless with the
editor closed. Opens no level.
The player arrives about 1.5 m in front of these portals while the camera sits 3.4 m behind, so the camera ended up on
the far side of the portal field. Each portal BP gets CameraWall: an invisible box on the PortalSurface plane that blocks
only the Camera channel (no pawn, projectile, overlap or navigation effect), so the camera stops in front of the field.
To tune how close the camera comes, move CameraWall along X in the BP (-X = further from the player).
PORTALCAM_DRY=1 changes the BPs in memory only and saves nothing. Writes Logs/ue_apply_portal_camera_wall.json."""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DRY = os.environ.get('PORTALCAM_DRY') == '1'
BPS = ['BP_Portal_LabReturnToLobby_GadgetArtPass', 'BP_Portal_ReturnToLobby_ArchiveArtPass', 'BP_Portal_TestReturnToLab']
NAME = 'CameraWall'
HALF_THICKNESS = 5.0
MARGIN = 10.0        # cm the wall reaches into the gate frame around the opening
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
lib = unreal.SubobjectDataBlueprintFunctionLibrary
rep = {'dry': DRY}


def handles(bp):
    out = {}
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        o = lib.get_object(lib.get_data(h))
        if o:
            out[o.get_name().replace('_GEN_VARIABLE', '')] = (h, o)
    return out


def apply(name):
    bp = unreal.load_asset('/Game/REBoarGetch/BP/Lobby/' + name)
    hs = handles(bp)
    if NAME not in hs:
        h, fail = sds.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=hs['PortalTrigger'][0], new_class=unreal.BoxComponent, blueprint_context=bp))
        assert not str(fail), fail
        assert sds.rename_subobject(h, unreal.Text(NAME))
        hs = handles(bp)
    wall, surf = hs[NAME][1], hs['PortalSurface'][1]
    # the field mesh is only yawed by 0 / 180 degrees, so its extents map straight to Y / Z
    box = surf.get_editor_property('static_mesh').get_bounding_box()
    s, l = surf.get_editor_property('relative_scale3d'), surf.get_editor_property('relative_location')
    half_y, half_z = (box.max.y - box.min.y) / 2 * s.y, (box.max.z - box.min.z) / 2 * s.z
    wall.set_editor_property('relative_location', unreal.Vector(l.x, l.y, l.z + (box.max.z + box.min.z) / 2 * s.z))
    wall.set_editor_property('box_extent', unreal.Vector(HALF_THICKNESS, half_y + MARGIN, half_z + MARGIN))
    wall.set_collision_profile_name('Custom')
    wall.set_collision_object_type(unreal.CollisionChannel.ECC_WORLD_STATIC)
    wall.set_collision_response_to_all_channels(unreal.CollisionResponseType.ECR_IGNORE)
    wall.set_collision_response_to_channel(unreal.CollisionChannel.ECC_CAMERA, unreal.CollisionResponseType.ECR_BLOCK)
    wall.set_collision_enabled(unreal.CollisionEnabled.QUERY_ONLY)
    wall.set_editor_property('generate_overlap_events', False)
    wall.set_editor_property('can_ever_affect_navigation', False)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    if not DRY:
        assert unreal.EditorAssetLibrary.save_loaded_asset(bp, False), 'save failed'
    return {'loc': str(wall.get_editor_property('relative_location')), 'extent': str(wall.get_editor_property('box_extent'))}


try:
    for n in BPS:
        rep[n] = apply(n)
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
open(os.path.join(ROOT, 'Logs', 'ue_apply_portal_camera_wall.json'), 'w').write(json.dumps(rep, indent=1))
unreal.log_warning('[HubGate] portal camera wall %s' % ('COMPLETE' if rep.get('ok') else rep['error']))
