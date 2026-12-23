"""通常移動の大股の早歩き（build_brisk_walk.py）をUEへ組み込む。何度実行しても同じ結果になる。

1. A_Player_BriskWalk / _Net を /Game/REBoarGetch/Animation/Player/Locomotion へImport（60fps、Root Motion無し）し、足音Notifyを置く。
2. 外部アセットのBlendSpace（/Game/REBoarGetch/Characters/Player/Imported/BS_Player_Ground・_Net）を同じフォルダへ複製し、
   X=1.0（MaxWalkSpeed 500cm/s）のサンプルを Run×1.149 から BriskWalk×1.0 へ替える。ほかのサンプルは元のまま
   （Idle 0、Walk 0.163（81cm/s）、Run 2.0×2.069（ダッシュ 900cm/s））。区間データを作り直して重みを確かめる。
   元のBlendSpaceは変更しない。
3. ABP_Player のBlendSpace Playerを複製したBlendSpaceへ向け直し、コンパイルして保存する。

Editorを閉じた状態で、Git Bashでプロジェクトのルートから実行する：
  Tools/Verification/run_ue_py.sh "$PWD/SourceArt/Player/Scripts/setup_brisk_walk.py"
結果：Saved/Verification/setup_brisk_walk.json"""
import unreal, json
E = unreal.EditorAssetLibrary
A = unreal.AnimationLibrary
L = unreal.BoarAnimAuthoringLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
SRC = 'C:/UnrealGames/REBoarGetch/SourceArt/Player/Animation/'
DST = '/Game/REBoarGetch/Animation/Player/Locomotion'
SKEL = '/Game/REBoarGetch/Characters/Player/Imported/GreatSwordSlash_UE_Skeleton'
ABP = '/Game/REBoarGetch/Animation/Player/ABP_Player'
# 複製元 → 複製先、X=1.0に置くアニメーション
BLEND_SPACES = {
    '/Game/REBoarGetch/Characters/Player/Imported/BS_Player_Ground': (DST + '/BS_Player_Locomotion', 'A_Player_BriskWalk'),
    '/Game/REBoarGetch/Characters/Player/Imported/BS_Player_Ground_Net': (DST + '/BS_Player_Locomotion_Net', 'A_Player_BriskWalk_Net'),
}
WALK_X = 1.0
# 足音：かかと接地の1フレーム後（build_brisk_walk.py：左は u=0、右は u=0.5 で接地。1周期 26/60秒）
LENGTH = 26 / 60.0
FOOTSTEPS = [(1 / 60.0, 'foot_l'), (LENGTH / 2 + 1 / 60.0, 'foot_r')]
OUT = {}


def log(msg):
    OUT.setdefault('steps', []).append(msg)
    unreal.log_warning('[BriskWalk] ' + msg)


def import_anim(name):
    t = unreal.AssetImportTask()
    t.filename = SRC + name + '.fbx'
    t.destination_path = DST
    t.destination_name = name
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
    ui.skeleton = unreal.load_asset(SKEL)
    ad = ui.anim_sequence_import_data
    ad.set_editor_property('animation_length', unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    ad.set_editor_property('import_bone_tracks', True)
    ad.set_editor_property('remove_redundant_keys', False)
    ad.set_editor_property('use_default_sample_rate', False)
    ad.set_editor_property('custom_sample_rate', 60)
    t.options = ui
    tools.import_asset_tasks([t])
    anim = unreal.load_asset(DST + '/' + name)
    assert anim and anim.get_editor_property('skeleton').get_path_name().startswith(SKEL), 'import failed: ' + name
    assert abs(anim.get_play_length() - LENGTH) < 0.002, 'length %.4f' % anim.get_play_length()
    anim.set_editor_property('enable_root_motion', False)
    if A.is_valid_anim_notify_track_name(anim, 'Footstep'):
        A.remove_animation_notify_events_by_track(anim, 'Footstep')
    else:
        A.add_animation_notify_track(anim, 'Footstep')
    for time, bone in FOOTSTEPS:
        n = A.add_animation_notify_event(anim, 'Footstep', time, unreal.AnimNotify_BoarFootstep)
        n.set_editor_property('foot_bone', bone)
    E.save_loaded_asset(anim, only_if_is_dirty=False)
    log('imported %s (%.4fs)' % (name, anim.get_play_length()))
    return anim


def rows(bs):
    return [(s.get_editor_property('animation').get_name(), round(s.get_editor_property('sample_value').x, 3),
             round(s.get_editor_property('rate_scale'), 4)) for s in bs.get_editor_property('sample_data')]


def setup_blend_space(src_path, dst_path, walk):
    src = unreal.load_asset(src_path)
    if not E.does_asset_exist(dst_path):
        E.duplicate_asset(src_path, dst_path)
    bs = unreal.load_asset(dst_path)
    # 毎回、元のBlendSpaceのサンプルから組み直す
    samples = src.get_editor_property('sample_data')
    for i in range(len(samples)):
        s = samples[i]
        if abs(s.get_editor_property('sample_value').x - WALK_X) < 1e-3:
            s.set_editor_property('animation', walk)
            s.set_editor_property('rate_scale', 1.0)
            samples[i] = s
    bs.modify()
    bs.set_editor_property('sample_data', samples)
    assert L.resample_blend_space(bs)
    info = {'source': rows(src), 'samples': rows(bs),
            'weights': {str(x): L.describe_blend_weights(bs, x) for x in (0.0, 0.163, 0.5, 1.0, 1.5, 2.0)}}
    assert sum(1 for r in info['samples'] if r[0] == walk.get_name()) == 1, 'walk sample at X=1.0 not found'
    E.save_loaded_asset(bs, only_if_is_dirty=False)
    log('%s %s' % (dst_path, json.dumps(info)))
    return bs, info


def repoint_abp(mapping):
    bp = unreal.load_asset(ABP)
    prefix = bp.get_path_name() + ':'
    changed = []
    for n in unreal.ObjectIterator(unreal.AnimGraphNode_BlendSpacePlayer):
        if not n.get_path_name().startswith(prefix):
            continue
        node = n.get_editor_property('node')
        cur = node.get_editor_property('blend_space')
        cur_path = cur.get_path_name().split('.')[0] if cur else None
        new = mapping.get(cur_path)
        if new is None and cur_path in [b.get_path_name().split('.')[0] for b in mapping.values()]:
            changed.append((n.get_name(), cur_path, 'already'))
            continue
        if new is None:
            changed.append((n.get_name(), cur_path, 'unknown'))
            continue
        n.modify()
        node.set_editor_property('blend_space', new)
        n.set_editor_property('node', node)
        after = n.get_editor_property('node').get_editor_property('blend_space')
        changed.append((n.get_name(), cur_path, after.get_path_name()))
    bp.modify()
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    saved = E.save_asset(ABP, only_if_is_dirty=False)
    assert saved, 'ABP_Player was not saved'
    log('ABP saved=%s %s' % (saved, sorted(set(changed))))
    return changed


unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
try:
    anims = {n: import_anim(n) for n in ('A_Player_BriskWalk', 'A_Player_BriskWalk_Net')}
finally:
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
mapping = {}
for src_path, (dst_path, walk) in BLEND_SPACES.items():
    bs, OUT[dst_path] = setup_blend_space(src_path, dst_path, anims[walk])
    mapping[src_path] = bs
OUT['abp'] = repoint_abp(mapping)
open(unreal.Paths.project_saved_dir() + 'Verification/setup_brisk_walk.json', 'w').write(json.dumps(OUT, indent=1, ensure_ascii=False))
log('COMPLETE')
