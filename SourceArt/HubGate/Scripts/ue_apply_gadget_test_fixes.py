"""ガジェット試用の帰還と装備HUDに関わるアセット設定を適用する（ヘッドレス・再実行しても同じ結果）。

1. レーダー試用マップに置いた帰還Portal（BP_Portal_TestReturnToLab）を、他の移動用Portalと同じく「触れたら遷移」にする。
   Interact必須のままだと操作の案内が出ず、触れても帰れない。bRequiresInteractionは配置ごとの設定（EditInstanceOnly）。
2. 施設用PlayerController（BP_PC_Lobby）に、試用中だけ使う装備HUD（ステージと同じWBP_PlayerHUD_CRT）を設定する。
3. WBP_PlayerHUD_CRTに、選べないスロットを暗くする枠（GadgetSlot{N}Background）の名前を設定する。

実行: sh Tools/Verification/run_ue_py.sh <このファイルの絶対パス>（エディタを閉じた状態で）
"""
import unreal

LOBBY_PC_BP = "/Game/REBoarGetch/BP/Lobby/BP_PC_Lobby"
PLAYER_HUD_WBP = "/Game/REBoarGetch/BP/WBP/Gameplay/WBP_PlayerHUD_CRT"
RADAR_TEST_MAP = "/Game/REBoarGetch/Levels/Test/L_GadgetTest_Radar"
SLOT_FRAMES = [f"GadgetSlot{i}Background" for i in range(1, 5)]

failed = []


def log(msg):
    unreal.log_warning(f"[GadgetTestFix] {msg}")


def cdo_of(path):
    bp = unreal.load_asset(path)
    if not bp:
        failed.append(f"missing {path}")
        return None, None
    cls = unreal.EditorAssetLibrary.load_blueprint_class(path)
    return bp, unreal.get_default_object(cls)


def set_and_save(path, prop, value, same):
    bp, cdo = cdo_of(path)
    if not cdo:
        return
    current = cdo.get_editor_property(prop)
    if same(current, value):
        log(f"{path}.{prop} は設定済み")
        return
    cdo.set_editor_property(prop, value)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    if not unreal.EditorAssetLibrary.save_loaded_asset(bp, only_if_is_dirty=False):
        failed.append(f"save {path}")
    log(f"{path}.{prop}: {current} -> {value}")


# 2. 施設用PlayerController
hud_class = unreal.EditorAssetLibrary.load_blueprint_class(PLAYER_HUD_WBP)
set_and_save(LOBBY_PC_BP, "gadget_test_hud_widget_class", hud_class,
             lambda a, b: a is not None and a.get_path_name() == b.get_path_name())

# 3. HUDの枠名
set_and_save(PLAYER_HUD_WBP, "gadget_slot_frame_widget_names", [unreal.Name(n) for n in SLOT_FRAMES],
             lambda a, b: [str(x) for x in a] == [str(x) for x in b])

# 1. レーダー試用マップの帰還Portal（配置ごとの設定）。
unreal.EditorLoadingAndSavingUtils.load_map(RADAR_TEST_MAP)
world = unreal.EditorLevelLibrary.get_editor_world()
for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.HubPortal):
    if actor.get_editor_property("action") != unreal.HubPortalAction.TRAVEL:
        continue
    req = actor.get_editor_property("requires_interaction")
    log(f"{RADAR_TEST_MAP} {actor.get_actor_label()} requires_interaction={req}")
    if req:
        actor.set_editor_property("requires_interaction", False)
        unreal.EditorLoadingAndSavingUtils.save_current_level()
        log("  触れたら遷移に変更して保存")

_, pc = cdo_of(LOBBY_PC_BP)
_, hud = cdo_of(PLAYER_HUD_WBP)
log(f"readback pc.gadget_test_hud={pc.get_editor_property('gadget_test_hud_widget_class')}")
log(f"readback hud.frames={[str(n) for n in hud.get_editor_property('gadget_slot_frame_widget_names')]}")

if failed:
    raise RuntimeError(f"[GadgetTestFix] failed: {failed}")
log("done")
