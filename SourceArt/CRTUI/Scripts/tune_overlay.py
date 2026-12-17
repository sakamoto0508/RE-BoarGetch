"""CRT UI：常時Overlay（走査線・微細ノイズ）のWeak／Medium Material Instanceの値を更新します。

エディタ起動中はエディタのコンソール（Cmd）で実行します:
  py "C:/UnrealGames/REBoarGetch/SourceArt/CRTUI/Scripts/tune_overlay.py"
setup_crt_ui.py も同じ値（OVERLAY_VALUES）を使います。値を変えるときはここだけを直してください。
"""
import unreal

OVERLAY_VALUES = {
    # Weak：走査線とノイズがはっきり分かるが、文字の読みやすさは落とさない程度。
    '/Game/REBoarGetch/UI/CRT/MI_UI_CRT_Overlay_Weak': {
        'ScanlineIntensity': 0.30, 'ScanlinePeriod': 3.0, 'ScanlineSpeed': 0.0, 'NoiseIntensity': 0.09,
        'NoiseScale': 2.0, 'NoiseSpeed': 20.0, 'RollIntensity': 0.06, 'RollSpeed': 0.10, 'FlickerIntensity': 0.0},
    # Medium：ブラウン管の質感が前に出る強さ。走査線がゆっくり流れ、わずかに明滅する。
    '/Game/REBoarGetch/UI/CRT/MI_UI_CRT_Overlay_Medium': {
        'ScanlineIntensity': 0.48, 'ScanlinePeriod': 3.0, 'ScanlineSpeed': 6.0, 'NoiseIntensity': 0.14,
        'NoiseScale': 2.0, 'NoiseSpeed': 24.0, 'RollIntensity': 0.12, 'RollSpeed': 0.14, 'FlickerIntensity': 0.05},
}


def apply(save=True):
    """OVERLAY_VALUESをMaterial Instanceへ書き込みます。save=Falseなら保存しません（試し描き用）。"""
    mel = unreal.MaterialEditingLibrary
    result = {}
    for path, values in OVERLAY_VALUES.items():
        mi = unreal.load_asset(path)
        for name, value in values.items():
            mel.set_material_instance_scalar_parameter_value(mi, name, value)
        mel.update_material_instance(mi)
        result[path] = unreal.EditorAssetLibrary.save_loaded_asset(mi, False) if save else 'not saved'
    unreal.log_warning('[CRTTune] %s' % result)
    return result


if __name__ == '__main__':
    apply(save=True)
