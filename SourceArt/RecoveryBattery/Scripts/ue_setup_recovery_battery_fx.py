"""ミニバッテリーセル（回復アイテム）の演出を接続します（headless commandlet、Editorを閉じて実行、再実行可）。

  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/RecoveryBattery/Scripts/ue_setup_recovery_battery_fx.py"

1. NS_HealPickupRestore：NS_CageRestoreRing（足元から広がるリング＋立ち上る小さな粒子、User変数で大きさ・色・寿命を変えられる）を
   複製して作る。色・大きさ・寿命はC++（UHealPickupPresentationComponent）が出すたびに渡すので、ここでは複製だけ。
   既にあれば作り直さない（檻の演出の調整が回復VFXへ波及しないよう、別Assetにしておく）。
2. BP_RecoveryBatteryCell：PickupCollision（Root）→ Visual（UHealPickupPresentationComponent）→ BatteryMesh に組み替え、
   Visual.RestoreEffect = NS_HealPickupRestore。取得判定は動かさず、見た目だけを動かすため。
3. BP_BoarGameMode.HealPickupClass：未設定のときだけ BP_RecoveryBatteryCell を入れる（設定済みなら変えない）。
   出現確率 HealItemDropChance は既存値のまま読むだけ。
4. WBP_PlayerHUD_CRT：HPPanel に緑の発光 HPRecoverGlow（MI_UI_CRT_Glow_Recover、HPWarningGlowと同じ位置・大きさ）を足し、
   HealthRecoverGlowWidgetName に設定する。
Log: SourceArt/RecoveryBattery/Logs/ue_setup_recovery_battery_fx.json
"""
import os, json, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
E = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
LIB = unreal.SubobjectDataBlueprintFunctionLibrary
UI = unreal.BoarUIAuthoringLibrary

RING_SRC = '/Game/REBoarGetch/Art/VFX/Cage/NS_CageRestoreRing'
VFX_DIR = '/Game/REBoarGetch/Art/VFX/HealPickup'
RESTORE = VFX_DIR + '/NS_HealPickupRestore'
BP = '/Game/REBoarGetch/BP/Item/BP_RecoveryBatteryCell'
GAMEMODE = '/Game/REBoarGetch/BP/GameMode/BP_BoarGameMode'
HUD = '/Game/REBoarGetch/BP/Widget/WBP_PlayerHUD_CRT'
CRT = '/Game/REBoarGetch/UI/CRT'
RECOVER_MI = 'MI_UI_CRT_Glow_Recover'
rep = {}


def ensure_restore_vfx():
    if not E.does_asset_exist(RESTORE):
        assert E.duplicate_asset(RING_SRC, RESTORE), 'duplicate ' + RING_SRC
        assert E.save_asset(RESTORE, False), 'save ' + RESTORE
        return {'created': True}
    return {'created': False}


def handles(bp):
    out = {}
    for h in SDS.k2_gather_subobject_data_for_blueprint(bp):
        o = LIB.get_object(LIB.get_data(h))
        if o:
            out[o.get_name().replace('_GEN_VARIABLE', '')] = (h, o)
    return out


def setup_bp():
    bp = unreal.load_asset(BP)
    assert bp, 'load ' + BP
    hs = handles(bp)
    if 'Visual' not in hs:
        h, fail = SDS.add_new_subobject(unreal.AddNewSubobjectParams(
            parent_handle=hs['PickupCollision'][0], new_class=unreal.HealPickupPresentationComponent, blueprint_context=bp))
        assert not str(fail), fail
        SDS.rename_subobject(h, unreal.Text('Visual'))
        hs = handles(bp)
    vis_h, vis = hs['Visual']
    mesh_h, mesh = hs['BatteryMesh']
    if mesh.get_attach_parent() != vis:
        assert SDS.attach_subobject(vis_h, mesh_h), 'attach BatteryMesh to Visual'
    vis.set_editor_property('restore_effect', unreal.load_asset(RESTORE))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    assert E.save_loaded_asset(bp, False), 'save BP'

    hs = handles(bp)
    vis = hs['Visual'][1]
    mesh = hs['BatteryMesh'][1]
    return {'components': sorted(hs.keys()),
            'mesh_parent': mesh.get_attach_parent().get_name() if mesh.get_attach_parent() else None,
            'restore_effect': vis.get_editor_property('restore_effect').get_path_name(),
            'glow_slot_index': mesh.get_material_index(vis.get_editor_property('glow_slot_name'))}


def setup_gamemode():
    bp = unreal.load_asset(GAMEMODE)
    gm = unreal.get_default_object(bp.generated_class())
    before = gm.get_editor_property('heal_pickup_class')
    out = {'before': before.get_path_name() if before else None}
    if before is None:
        gm.set_editor_property('heal_pickup_class', unreal.load_class(None, BP + '.BP_RecoveryBatteryCell_C'))
        assert E.save_loaded_asset(bp, False), 'save GameMode'
    after = gm.get_editor_property('heal_pickup_class')
    out['after'] = after.get_path_name() if after else None
    out['heal_item_drop_chance'] = gm.get_editor_property('heal_item_drop_chance')
    return out


def setup_hud():
    path = CRT + '/' + RECOVER_MI
    mi = unreal.load_asset(path) if E.does_asset_exist(path) else TOOLS.create_asset(
        RECOVER_MI, CRT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property('parent', unreal.load_asset(CRT + '/M_UI_CRT_Glow'))
    MEL.clear_all_material_instance_parameters(mi)
    # HPWarningGlow（赤）と同じMask・広がりで、色だけシアン寄りの緑。1回復なので警告より少し弱く光らせる。
    MEL.set_material_instance_vector_parameter_value(mi, 'GlowColor', unreal.LinearColor(0.2, 1.0, 0.55, 1.0))
    MEL.set_material_instance_scalar_parameter_value(mi, 'GlowIntensity', 0.55)
    MEL.set_material_instance_scalar_parameter_value(mi, 'BaseGlow', 0.35)
    MEL.set_material_instance_scalar_parameter_value(mi, 'SweepWidth', 0.2)
    MEL.set_material_instance_texture_parameter_value(mi, 'Mask', unreal.load_asset(CRT + '/Textures/T_CRT_PanelGlowMask'))
    MEL.update_material_instance(mi)
    assert E.save_loaded_asset(mi, False), 'save MI'

    wbp = unreal.load_asset(HUD)
    warn = UI.find_blueprint_widget(wbp, 'HPWarningGlow')
    assert warn, 'HPWarningGlow not found'
    img = UI.ensure_widget(wbp, unreal.BoarCRTImage, 'HPRecoverGlow', 'HPPanel', False)
    img.set_editor_property('use_level_overlay_material', False)
    img.set_editor_property('intensity_scale', warn.get_editor_property('intensity_scale'))
    img.set_editor_property('pulse_parameter_name', 'Pulse')
    b = warn.get_editor_property('brush')
    b.set_editor_property('resource_object', mi)
    img.set_editor_property('brush', b)
    img.set_visibility(unreal.SlateVisibility.HIT_TEST_INVISIBLE)
    assert UI.set_canvas_slot_layout(wbp, 'HPRecoverGlow', unreal.Vector2D(0, 0), unreal.Vector2D(370, 94), False), 'layout'
    unreal.BlueprintEditorLibrary.compile_blueprint(wbp)
    cdo = unreal.get_default_object(wbp.generated_class())
    cdo.set_editor_property('health_recover_glow_widget_name', 'HPRecoverGlow')
    assert E.save_loaded_asset(wbp, False), 'save HUD'
    return {'recover_glow': str(cdo.get_editor_property('health_recover_glow_widget_name')),
            'warning_glow': str(cdo.get_editor_property('health_warning_glow_widget_name'))}


try:
    rep['vfx'] = ensure_restore_vfx()
    rep['bp'] = setup_bp()
    rep['gamemode'] = setup_gamemode()
    rep['hud'] = setup_hud()
    rep['ok'] = True
except Exception:
    rep['ok'] = False
    rep['error'] = traceback.format_exc()
    unreal.log_error(rep['error'])
os.makedirs(os.path.join(ROOT, 'Logs'), exist_ok=True)
with open(os.path.join(ROOT, 'Logs', 'ue_setup_recovery_battery_fx.json'), 'w') as f:
    json.dump(rep, f, indent=1, ensure_ascii=False)
unreal.log_warning('[RecoveryBatteryFX] COMPLETE ' + json.dumps(rep, ensure_ascii=False))
