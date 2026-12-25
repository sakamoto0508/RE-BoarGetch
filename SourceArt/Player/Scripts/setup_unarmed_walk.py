"""ガジェットを持っていないときの待機と歩き（build_unarmed_walk.py の出力）をUEへ取り込み、BS_Player_Locomotion で使う。

Editorを閉じて、Git Bashでプロジェクトのルートから実行する（再実行可）：
  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/Player/Scripts/setup_unarmed_walk.py"

1. A_Player_Unarmed_Idle・A_Player_Unarmed_Walk・A_Player_Unarmed_BriskWalk をImportし、元のアニメーションの足音Notifyを同じ時刻に写す。
2. BS_Player_Locomotion の A_Player_Idle・A_Player_Walk・A_Player_BriskWalk のサンプルを差し替える（位置・再生倍率は変えない）。
BS_Player_Locomotion_Net（網）と、レーダー・剣の右腕のBlendSpaceは変えない。ABP_Player も変えない。
setup_brisk_walk.py は BS_Player_Locomotion を元に戻すので、実行したらこのスクリプトも続けて実行する。
"""
import json, os, traceback
import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DST = '/Game/REBoarGetch/Animation/Player/Locomotion'
BS = DST + '/BS_Player_Locomotion'
SKEL = '/Game/REBoarGetch/Characters/Player/Imported/GreatSwordSlash_UE_Skeleton'
# 新しいアニメーション: (元のアニメーション, fps)
ANIMS = {
    'A_Player_Unarmed_Idle': ('/Game/REBoarGetch/Animation/Imported/A_Player_Idle', 30),
    'A_Player_Unarmed_Walk': ('/Game/REBoarGetch/Animation/Imported/A_Player_Walk', 30),
    'A_Player_Unarmed_BriskWalk': (DST + '/A_Player_BriskWalk', 60),
}
E = unreal.EditorAssetLibrary
A = unreal.AnimationLibrary
L = unreal.BoarAnimAuthoringLibrary
OUT = {'ok': False}


def footsteps(anim):
    return [(round(A.get_anim_notify_event_trigger_time(e), 4), str(e.get_editor_property('notify').get_editor_property('foot_bone')))
            for e in A.get_animation_notify_events(anim) if isinstance(e.get_editor_property('notify'), unreal.AnimNotify_BoarFootstep)]


def import_anim(name, src, fps):
    t = unreal.AssetImportTask()
    t.filename = os.path.join(ROOT, 'Animation', name + '.fbx')
    t.destination_path, t.destination_name = DST, name
    t.automated, t.replace_existing, t.save = True, True, False
    ui = unreal.FbxImportUI()
    ui.import_mesh = ui.import_materials = ui.import_textures = False
    ui.import_animations = ui.import_as_skeletal = True
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
    ui.skeleton = unreal.load_asset(SKEL)
    ad = ui.anim_sequence_import_data
    ad.set_editor_property('animation_length', unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    ad.set_editor_property('import_bone_tracks', True)
    ad.set_editor_property('remove_redundant_keys', False)
    ad.set_editor_property('use_default_sample_rate', False)
    ad.set_editor_property('custom_sample_rate', fps)
    t.options = ui
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    anim, base = unreal.load_asset(DST + '/' + name), unreal.load_asset(src)
    assert anim and anim.get_editor_property('skeleton').get_path_name().startswith(SKEL), 'import failed: ' + name
    assert abs(anim.get_play_length() - base.get_play_length()) < 0.002, '%s length %.4f != %.4f' % (name, anim.get_play_length(), base.get_play_length())
    anim.set_editor_property('enable_root_motion', False)
    if A.is_valid_anim_notify_track_name(anim, 'Footstep'):
        A.remove_animation_notify_events_by_track(anim, 'Footstep')
    else:
        A.add_animation_notify_track(anim, 'Footstep')
    steps = footsteps(base)
    assert len(steps) == (0 if name.endswith('Idle') else 2), 'footsteps of %s: %s' % (src, steps)
    for time, bone in steps:
        A.add_animation_notify_event(anim, 'Footstep', time, unreal.AnimNotify_BoarFootstep).set_editor_property('foot_bone', bone)
    assert E.save_loaded_asset(anim, only_if_is_dirty=False)
    OUT[name] = {'length': round(anim.get_play_length(), 4), 'footsteps': footsteps(anim), 'source_footsteps': steps,
                 'other_notifies_in_source': len(A.get_animation_notify_events(base)) - len(steps), 'hands': compare(anim, base)}


def compare(anim, base):
    """右肩から見た右手の前後位置の範囲（cm）と、足のずれの最大（cm）。体の正面は +Y。"""
    opt = unreal.AnimPoseEvaluationOptions()
    P, W = unreal.AnimPoseExtensions, unreal.AnimPoseSpaces.WORLD
    fwd, foot = {'new': [], 'old': []}, 0.0
    for k in range(8):
        time = base.get_play_length() * k / 8
        pose = {'new': P.get_anim_pose_at_time(anim, time, opt), 'old': P.get_anim_pose_at_time(base, time, opt)}
        for tag, p in pose.items():
            fwd[tag].append(P.get_bone_pose(p, 'hand_r', W).translation.y - P.get_bone_pose(p, 'upperarm_r', W).translation.y)
        for b in ('foot_l', 'foot_r', 'pelvis', 'head'):
            foot = max(foot, P.get_bone_pose(pose['new'], b, W).translation.distance(P.get_bone_pose(pose['old'], b, W).translation))
    assert foot < 0.5, 'body moved %.2f cm' % foot
    return {'hand_r_y': {t: [round(min(v), 1), round(max(v), 1)] for t, v in fwd.items()}, 'body_diff_cm': round(foot, 3)}


def rows(bs):
    return [(s.get_editor_property('animation').get_name(), round(s.get_editor_property('sample_value').x, 3),
             round(s.get_editor_property('rate_scale'), 4)) for s in bs.get_editor_property('sample_data')]


def swap_samples():
    bs = unreal.load_asset(BS)
    before = rows(bs)
    new_of = {src.split('/')[-1]: name for name, (src, _) in ANIMS.items()}
    for i, row in enumerate(before):
        if row[0] in new_of:
            assert L.set_blend_space_sample_animation(bs, i, unreal.load_asset(DST + '/' + new_of[row[0]])), 'replace failed: ' + row[0]
    L.resample_blend_space(bs)
    after = rows(bs)
    assert [r[1:] for r in before] == [r[1:] for r in after] and {r[0] for r in after} >= set(ANIMS), 'samples: %s' % after
    assert E.save_loaded_asset(bs, only_if_is_dirty=False)
    OUT['blendspace'] = {'before': before, 'after': after, 'weights': {str(x): L.describe_blend_weights(bs, x) for x in (0.0, 0.163, 0.5, 1.0, 1.5, 2.0)}}


unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
try:
    for n, (s, f) in ANIMS.items():
        import_anim(n, s, f)
    swap_samples()
    OUT['ok'] = True
except Exception:
    OUT['error'] = traceback.format_exc()
finally:
    unreal.log_warning('[UnarmedWalk] ' + json.dumps(OUT, ensure_ascii=False))
    unreal.log_warning('[UnarmedWalk] ' + ('COMPLETE' if OUT['ok'] else 'FAILED'))
if not OUT['ok']:
    raise RuntimeError(OUT['error'])
