"""Anim Sequenceの姿勢を読み取る。"""
import unreal

from . import motion as core


def sample(sequence):
    """Anim Sequenceの全キーの姿勢を読み取る。"""
    poses = unreal.AnimPoseExtensions
    # 圧縮後ではなく元のデータを調べる。ルートの移動は、姿勢に含めたまま読む
    options = unreal.AnimPoseEvaluationOptions(
        evaluation_type=unreal.AnimDataEvalType.RAW, should_retarget=False,
        extract_root_motion=False, incorporate_root_motion_into_pose=True)
    count = sequence.get_editor_property("number_of_sampled_keys")
    length = sequence.get_editor_property("sequence_length")
    if count < 1:
        raise ValueError("キーがありません")

    frames = [poses.get_anim_pose_at_frame(sequence, i, options) for i in range(count)]
    names = [str(n) for n in poses.get_bone_names(frames[0])]
    if not names:
        raise ValueError("ボーンを読み取れません")
    root, feet = names[0], core.find_feet(names)
    bones = [n for n in names if not core.is_helper(n)]

    rotations, translations = {}, {}
    for bone in bones:
        local = [poses.get_bone_pose(f, bone, unreal.AnimPoseSpaces.LOCAL) for f in frames]
        rotations[bone] = [(t.rotation.x, t.rotation.y, t.rotation.z, t.rotation.w) for t in local]
        translations[bone] = [_vector(t.translation) for t in local]

    name = sequence.get_name()
    return core.Motion(
        name=name,
        times=[length * i / max(count - 1, 1) for i in range(count)],
        rotations=rotations, translations=translations,
        root=[_vector(poses.get_bone_pose(f, root, unreal.AnimPoseSpaces.WORLD).translation) for f in frames], root_bone=root,
        feet={b: [_vector(poses.get_bone_pose(f, b, unreal.AnimPoseSpaces.WORLD).translation) for f in frames] for b in feet},
        # Blend Spaceなどで繰り返す場合はloopがオフのままなので、名前からも判断する
        is_loop=bool(sequence.get_editor_property("loop")) or core.looks_like_loop(name),
        path=sequence.get_path_name().split(".", 1)[0])


def _vector(v):
    return v.x, v.y, v.z
