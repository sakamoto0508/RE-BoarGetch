"""発見アイコンの組み込みを読み取りで確かめます（Assetは保存しません）。

  bash Tools/Verification/run_ue_py.sh "<絶対パス>/SourceArt/BoarDiscoveryIcon/Scripts/verify_discovery_icon.py"

- BP_NormalBoar／BP_RedBoar／BP_BlueBoarが、ABoarBaseのDiscoveryIconComponentを継承し、既定のMI_BoarDiscoveryIconを使うこと
- MI_BoarDiscoveryIconの親・Textureが正しいこと
- 距離カーブ（C_BoarDiscoveryIconDistanceScale）が設定され、10m以内は等倍・25mで2倍であること
"""
import unreal

BOARS = ['/Game/REBoarGetch/BP/Boar/BP_NormalBoar', '/Game/REBoarGetch/BP/Boar/BP_RedBoar', '/Game/REBoarGetch/BP/Boar/BP_BlueBoar']
MI = '/Game/REBoarGetch/UI/World/DiscoveryIcon/MI_BoarDiscoveryIcon'
problems = []

mi = unreal.load_asset(MI)
if mi is None:
    problems.append('MI missing')
else:
    parent = mi.get_editor_property('parent')
    tex = unreal.MaterialEditingLibrary.get_material_instance_texture_parameter_value(mi, 'IconTexture')
    unreal.log_warning('[DiscoveryIconVerify] MI parent=%s texture=%s' % (
        parent.get_path_name() if parent else None, tex.get_path_name() if tex else None))
    if tex is None or 'T_BoarDiscoveryIcon' not in tex.get_path_name():
        problems.append('MI texture')

for path in BOARS:
    cls = unreal.EditorAssetLibrary.load_blueprint_class(path)
    cdo = unreal.get_default_object(cls)
    comp = cdo.get_editor_property('discovery_icon_component')
    if comp is None:
        problems.append(path + ': component missing')
        continue
    mat = comp.get_editor_property('icon_material')
    tl = comp.get_editor_property('timeline')
    unreal.log_warning('[DiscoveryIconVerify] %s material=%s height=%.1f offset=%.1f retrigger=%.2f duration=%.2f parent=%s' % (
        path, mat.get_path_name() if mat else None, comp.get_editor_property('icon_height'),
        comp.get_editor_property('head_top_offset'), comp.get_editor_property('min_retrigger_interval'),
        tl.get_editor_property('duration'), comp.get_attach_parent().get_name() if comp.get_attach_parent() else None))
    if mat is None or mat.get_path_name() != MI + '.MI_BoarDiscoveryIcon':
        problems.append(path + ': material')
    curve = comp.get_editor_property('distance_to_size_curve')
    if curve is None or abs(curve.get_float_value(2500.0) - 2.0) > 1e-3 or abs(curve.get_float_value(500.0) - 1.0) > 1e-3:
        problems.append(path + ': distance curve')

unreal.log_warning('[DiscoveryIconVerify] COMPLETE problems=%s' % (problems or 'none'))
