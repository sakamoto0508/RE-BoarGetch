"""施設（ロビー・ガジェット研究所・図鑑）の自動露出に下限を付ける（入室直後の白飛び対策）。何度実行しても同じ結果になる。

    sh Tools/Verification/run_ue_py.sh "$PWD/SourceArt/HubGate/Scripts/ue_apply_facility_exposure.py"

読込直後の暗いコマに露出が合い、そこから数秒かけて戻る間だけ画面が明るすぎる。各施設で落ち着く明るさの
少し下を下限にすれば、普段の見た目を変えずに最初の白飛びだけを防げる。
照明を変えたら ShowFlag.VisualizeHDR 1 の「Average Scene EV100」で測り直す。
"""
import unreal

ROOT = '/Game/REBoarGetch/Levels/'
# Level: (PostProcessVolumeのラベル, 下限のEV100)。コメントは室内の各方向で落ち着いた値。
FACILITIES = {
    'GadgetLab/L_GadgetLab_Redesign_ArtPass': ('GadgetLabPostProcess', 2.0),  # 2.4〜3.4
    'Archive/L_Archive_Redesign_ArtPass': ('ArchivePostProcess', 2.5),        # 3.0〜3.9
    'Lobby/L_Lobby_Redesign': ('LobbyPostProcess', 3.8),                      # 4.1〜4.7
}


def apply(level, label, min_ev100):
    unreal.EditorLoadingAndSavingUtils.load_map(level)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    assert world.get_path_name().startswith(level + '.'), world.get_path_name()
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    volumes = [a for a in actors if isinstance(a, unreal.PostProcessVolume) and a.get_actor_label() == label]
    assert len(volumes) == 1, (level, len(volumes))
    s = volumes[0].get_editor_property('settings')
    if s.get_editor_property('override_auto_exposure_min_brightness') \
            and abs(s.get_editor_property('auto_exposure_min_brightness') - min_ev100) < 1e-4:
        unreal.log_warning('[FacilityExposure] %s: unchanged' % level)
        return
    s.set_editor_property('override_auto_exposure_min_brightness', True)
    s.set_editor_property('auto_exposure_min_brightness', min_ev100)
    volumes[0].set_editor_property('settings', s)
    assert unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
    unreal.log_warning('[FacilityExposure] %s: %d actors, min EV100 %s' % (level, len(actors), min_ev100))


if __name__ == '__main__':
    for name, (label, value) in FACILITIES.items():
        apply(ROOT + name, label, value)
    unreal.log_warning('[FacilityExposure] COMPLETE')
