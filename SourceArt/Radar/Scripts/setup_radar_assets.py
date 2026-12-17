"""ボアレーダーの検証用アセットを用意する（何度実行しても同じ結果になる）。

- DA_Gadget_BoarRadar : ガジェット定義（表示名・役割・GadgetId・解放条件）。本番Catalogには登録しない。
- BP_BoarRadarGadget  : ABoarRadarGadgetを親にした検証用BP。仮Meshは付けない（未完成モデルを完成品に見せない）。
- IMC_Default         : IA_Gadgetの左クリックからPressed Triggerを外し、R2と同じ押下中（Down）扱いにする。
                        Pressedは押した次のフレームにCompletedとなり、Hold型が押した直後に終わるため。

使い方: sh Tools/Verification/run_ue_py.sh <このファイルの絶対パス>
結果: SourceArt/Radar/Logs/setup_radar_assets.json
"""
import json
import os
import unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
LOG_DIR = os.path.join(ROOT, 'SourceArt', 'Radar', 'Logs')
DA_DIR = '/Game/REBoarGetch/DataAssets/Gadget'
DA_NAME = 'DA_Gadget_BoarRadar'
BP_DIR = '/Game/REBoarGetch/BP/Gadget'
BP_NAME = 'BP_BoarRadarGadget'
IMC_PATH = '/Game/REBoarGetch/Input/IMC_Default'

result = {'ok': False, 'changed': []}
assets = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.EditorAssetLibrary


def find_asset(name, cls_name=None):
    for p in lib.list_assets('/Game', recursive=True):
        if p.split('.')[-1] == name:
            return unreal.load_asset(p)
    return None


# 1) ガジェット定義
da_path = f'{DA_DIR}/{DA_NAME}'
da = unreal.load_asset(da_path) if lib.does_asset_exist(da_path) else None
if da is None:
    da = assets.create_asset(DA_NAME, DA_DIR, unreal.GadgetDataAsset, None)
    result['changed'].append(da_path)
wanted = {
    'display_name': unreal.Text('ボアレーダー'),
    'role_text': unreal.Text('探索'),
    'description': unreal.Text('使用ボタンを押している間、近くのイノシシに反応する。正面に捉えるほど反応が強くなる。'),
    'gadget_id': 'BoarRadar',
    'initially_unlocked': False,
    'required_special_coin_count': 1,
}
for key, value in wanted.items():
    current = da.get_editor_property(key)
    if str(current) != str(value):
        da.set_editor_property(key, value)
        if da_path not in result['changed']:
            result['changed'].append(da_path)
if da_path in result['changed']:
    lib.save_asset(da_path, only_if_is_dirty=False)

# 2) 検証用BP
bp_path = f'{BP_DIR}/{BP_NAME}'
if lib.does_asset_exist(bp_path):
    bp = unreal.load_asset(bp_path)
else:
    factory = unreal.BlueprintFactory()
    factory.set_editor_property('parent_class', unreal.BoarRadarGadget)
    bp = assets.create_asset(BP_NAME, BP_DIR, unreal.Blueprint, factory)
    result['changed'].append(bp_path)
cdo = unreal.get_default_object(bp.generated_class())
if cdo.get_editor_property('gadget_definition') != da:
    cdo.set_editor_property('gadget_definition', da)
    if bp_path not in result['changed']:
        result['changed'].append(bp_path)
if bp_path in result['changed']:
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    lib.save_asset(bp_path, only_if_is_dirty=False)

# 3) 左クリックのPressed Triggerを外す
imc = unreal.load_asset(IMC_PATH) or find_asset('IMC_Default')
removed = []
# Pythonから取得した構造体は複製なので、変更した配列を構造体ごと書き戻す。
key_mappings = imc.get_editor_property('default_key_mappings')
mappings = list(key_mappings.get_editor_property('mappings'))
for m in mappings:
    action = m.get_editor_property('action')
    key = str(m.get_editor_property('key').get_editor_property('key_name'))
    if action and action.get_name() == 'IA_Gadget' and key == 'LeftMouseButton':
        triggers = list(m.get_editor_property('triggers'))
        kept = [t for t in triggers if t.get_class().get_name() != 'InputTriggerPressed']
        if len(kept) != len(triggers):
            m.set_editor_property('triggers', kept)
            removed.append(key)
if removed:
    imc.modify()
    key_mappings.set_editor_property('mappings', mappings)
    imc.set_editor_property('default_key_mappings', key_mappings)
    lib.save_loaded_asset(imc, only_if_is_dirty=False)
    result['changed'].append(imc.get_path_name())

# 読み戻し
imc = unreal.load_asset(imc.get_path_name())
gadget_maps = []
for m in imc.get_editor_property('default_key_mappings').get_editor_property('mappings'):
    action = m.get_editor_property('action')
    if action and action.get_name() == 'IA_Gadget':
        gadget_maps.append([str(m.get_editor_property('key').get_editor_property('key_name')),
                            [t.get_class().get_name() for t in m.get_editor_property('triggers')]])
cdo = unreal.get_default_object(unreal.load_asset(bp_path).generated_class())
result.update({
    'ok': True,
    'gadget_mappings': gadget_maps,
    'bp_definition': cdo.get_editor_property('gadget_definition').get_path_name(),
    'bp_use_style': str(cdo.get_editor_property('use_style')),
    'bp_cooldown': cdo.get_editor_property('cooldown_seconds'),
    'bp_can_move': cdo.get_editor_property('can_move_while_using'),
    'bp_range': cdo.get_editor_property('signal_settings').get_editor_property('max_detection_range'),
    'da_id': str(da.get_editor_property('gadget_id')),
    'da_required': da.get_editor_property('required_special_coin_count'),
    'da_initially_unlocked': da.get_editor_property('initially_unlocked'),
})
os.makedirs(LOG_DIR, exist_ok=True)
with open(os.path.join(LOG_DIR, 'setup_radar_assets.json'), 'w', encoding='utf-8') as f:
    json.dump(result, f, ensure_ascii=False, indent=1)
print('COMPLETE')
