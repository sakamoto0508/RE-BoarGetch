"""Gadget Lab：Test Portalの案内文（SELECT GADGET TO TEST / TEST : <Gadget名>）を、日本語を表示できるFacilitySignで出す（headless、Editorを閉じて実行）。
再実行可能。L_GadgetLab_Redesign_ArtPass だけを変更する。
1. 文字の元になるTextRenderActor「TestGuide_TextSource」を置き、HubTestTrigger（AHubPortal）の TestLabel に設定する。
   AHubPortal::RefreshTestTarget がTest対象の変更ごとにこの文字を書き換える。
2. FacilitySign「Sign_GadgetTest」をゲート上のドアヘッダー正面（部屋側 -X 向き）に置き、MirrorTextSource に1.を設定する。
   FacilitySignは元のTextRenderを非表示にし、その文字を背面パネル付きの看板として表示する。
3. BP側の TestSign（TextRender、PortalTestLabel タグ）は既定で非表示・日本語未対応のため変更しない。
Logs/ue_apply_gadget_test_guide.json に結果を書く。
  Tools/Verification/run_ue_py.sh "$PWD/SourceArt/HubGate/Scripts/ue_apply_gadget_test_guide.py"
"""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LEVEL = '/Game/REBoarGetch/Levels/GadgetLab/L_GadgetLab_Redesign_ArtPass'
PORTAL_LABEL = 'HubTestTrigger'
SOURCE_LABEL, SIGN_LABEL = 'TestGuide_TextSource', 'Sign_GadgetTest'
# 旧TestSign（x=1016, z=760）と同じドアヘッダーの正面。パネルの厚み分だけ部屋側へ出す。
SIGN_LOC = unreal.Vector(1008.0, 0.0, 760.0)
SIGN_ROT = unreal.Rotator(roll=0.0, pitch=0.0, yaw=180.0)
FOLDER = 'GadgetLab_ArtPass/TestBay'
rep = {}


def find(label):
    return next((a for a in unreal.EditorLevelLibrary.get_all_level_actors() if a.get_actor_label() == label), None)


def main():
    unreal.EditorLoadingAndSavingUtils.load_map(LEVEL)
    world = unreal.EditorLevelLibrary.get_editor_world()
    assert world.get_path_name().startswith(LEVEL), world.get_path_name()
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    portal = find(PORTAL_LABEL)
    assert portal and portal.get_editor_property('action') == unreal.HubPortalAction.GADGET_TEST

    source = find(SOURCE_LABEL)
    if not source:
        source = eas.spawn_actor_from_class(unreal.TextRenderActor, SIGN_LOC, SIGN_ROT)
        source.set_actor_label(SOURCE_LABEL)
    source.set_actor_location_and_rotation(SIGN_LOC, SIGN_ROT, False, False)
    source.set_folder_path(FOLDER)
    text = source.text_render
    text.set_text(unreal.Text('SELECT GADGET TO TEST'))
    text.set_editor_property('horizontal_alignment', unreal.HorizTextAligment.EHTA_CENTER)
    text.set_visibility(False)
    portal.set_editor_property('test_label', source)

    sign = find(SIGN_LABEL)
    if not sign:
        sign = eas.spawn_actor_from_class(unreal.FacilitySign, SIGN_LOC, SIGN_ROT)
        sign.set_actor_label(SIGN_LABEL)
    sign.set_actor_location_and_rotation(SIGN_LOC, SIGN_ROT, False, False)
    sign.set_folder_path(FOLDER)
    sign.set_editor_property('tier', unreal.FacilitySignTier.FACILITY_LABEL)
    # 看板の文字はLevel読込時のOnConstructionと、ゲーム中はBeginPlay後の差分ポーリングで元の文字から反映される。
    sign.set_editor_property('mirror_text_source', source)

    assert unreal.EditorLoadingAndSavingUtils.save_packages([world.get_outermost()], False)
    rep['portal_test_label'] = portal.get_editor_property('test_label').get_actor_label()
    rep['sign'] = {'loc': str(sign.get_actor_location()), 'rot': str(sign.get_actor_rotation()),
                   'mirror': sign.get_editor_property('mirror_text_source').get_actor_label(),
                   'tier': str(sign.get_editor_property('tier'))}


try:
    main()
    rep['ok'] = True
except Exception:
    rep['error'] = traceback.format_exc()
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
with open(os.path.join(ROOT, 'Logs', 'ue_apply_gadget_test_guide.json'), 'w', encoding='utf-8') as f:
    json.dump(rep, f, ensure_ascii=False, indent=1)
unreal.log_warning('COMPLETE ue_apply_gadget_test_guide ok=%s' % rep.get('ok'))
