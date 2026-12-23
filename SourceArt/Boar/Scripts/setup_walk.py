"""Normal Boar wander walk: imports A_Boar_Walk (SourceArt/Boar/Scripts/build_walk.py, 150cm/s at rate 1.0),
adds the front-hoof footstep notifies and swaps it into BS_BoarLocomotion_V2 at the existing walk position.
- Walk sample: A_Boar_Walk_Fixed x1.786 -> A_Boar_Walk x1.0 (position unchanged, so the runtime blend data stays valid).
- Idle sample RateScale: set so the idle cycle equals the walk cycle. A_Boar_Idle is 1 frame; with RateScale 0.01 its cycle
  (3.3s) dragged the blended cadence while starting/stopping and the hooves skated. Equal cycles keep hoof speed = body speed.
Movement speeds and AI are not touched. Idempotent. Run with the editor closed:
  Tools/Verification/run_ue_py.sh "$PWD/SourceArt/Boar/Scripts/setup_walk.py"
Log: Saved/BoarWalkSetupAssets.json"""
import unreal, json
E = unreal.EditorAssetLibrary
A = unreal.AnimationLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
SRC = 'C:/UnrealGames/REBoarGetch/SourceArt/Boar/FBX/'
DST = '/Game/REBoarGetch/Animation/Boar'
NAME = 'A_Boar_Walk'
BS = DST + '/BS_BoarLocomotion_V2'
# 前脚の接地フレーム（build_walk.py：60fps・28フレーム、FLは7、FRは21フレーム目に着地）
FOOTSTEPS = [(7 / 60.0, 'frontleg2'), (21 / 60.0, 'R_frontleg2')]
OUT = {}


def log(msg):
    OUT.setdefault('steps', []).append(msg)
    unreal.log_warning('[BoarWalk] ' + msg)


skeleton = unreal.load_asset(DST + '/A_Boar_Trot').get_editor_property('skeleton')
t = unreal.AssetImportTask()
t.filename = SRC + NAME + '.fbx'
t.destination_path = DST
t.destination_name = NAME
t.automated = True
t.replace_existing = True
t.save = False
ui = unreal.FbxImportUI()
ui.import_mesh = False
ui.import_animations = True
ui.import_materials = False
ui.import_textures = False
ui.import_as_skeletal = True
ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
ui.skeleton = skeleton
ad = ui.anim_sequence_import_data
ad.set_editor_property('animation_length', unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
ad.set_editor_property('import_bone_tracks', True)
ad.set_editor_property('remove_redundant_keys', False)
ad.set_editor_property('use_default_sample_rate', False)
ad.set_editor_property('custom_sample_rate', 60)
t.options = ui
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
tools.import_asset_tasks([t])
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
walk = unreal.load_asset(DST + '/' + NAME)
assert walk and walk.get_editor_property('skeleton') == skeleton, 'import failed'
walk.set_editor_property('enable_root_motion', False)
if A.is_valid_anim_notify_track_name(walk, 'Footstep'):
    A.remove_animation_notify_events_by_track(walk, 'Footstep')
else:
    A.add_animation_notify_track(walk, 'Footstep')
for time, bone in FOOTSTEPS:
    n = A.add_animation_notify_event(walk, 'Footstep', time, unreal.AnimNotify_BoarFootstep)
    n.set_editor_property('foot_bone', bone)
OUT['walk_length'] = walk.get_play_length()
OUT['walk_saved'] = E.save_loaded_asset(walk, only_if_is_dirty=False)
log('imported %s (%.3fs) with %d footsteps' % (NAME, OUT['walk_length'], len(FOOTSTEPS)))

bs = unreal.load_asset(BS)
samples = bs.get_editor_property('sample_data')
OUT['before'] = [(s.get_editor_property('animation').get_name(), round(s.get_editor_property('sample_value').x, 3),
                  round(s.get_editor_property('rate_scale'), 4)) for s in samples]
for i in range(len(samples)):
    s = samples[i]
    name = s.get_editor_property('animation').get_name()
    if name in ('A_Boar_Walk_Fixed', NAME):
        s.set_editor_property('animation', walk)
        s.set_editor_property('rate_scale', 1.0)
    elif name == 'A_Boar_Idle':
        s.set_editor_property('rate_scale', round(s.get_editor_property('animation').get_play_length() / OUT['walk_length'], 4))
    samples[i] = s
bs.modify()
bs.set_editor_property('sample_data', samples)
OUT['after'] = [(s.get_editor_property('animation').get_name(), round(s.get_editor_property('sample_value').x, 3),
                 round(s.get_editor_property('rate_scale'), 4)) for s in bs.get_editor_property('sample_data')]
assert [r[1] for r in OUT['after']] == [r[1] for r in OUT['before']], 'sample positions must not change'
OUT['bs_saved'] = E.save_loaded_asset(bs, only_if_is_dirty=False)
log('BlendSpace %s -> %s' % (OUT['before'], OUT['after']))
open(unreal.Paths.project_saved_dir() + 'BoarWalkSetupAssets.json', 'w').write(json.dumps(OUT, indent=1))
log('COMPLETE')
