"""CRT UI：常時Overlay（走査線・微細ノイズ・走査帯・横ノイズ）のWeak／Medium Material Instanceの値を更新します。

エディタ起動中はエディタのコンソール（Cmd）で実行します:
  py "C:/UnrealGames/REBoarGetch/SourceArt/CRTUI/Scripts/tune_overlay.py"
setup_crt_ui.py・apply_crt_polish.py も同じ値（OVERLAY_VALUES）を使います。値を変えるときはここだけを直してください。

  Scanline*   Intensity=暗い線の濃さ / Period=線の間隔（1080p基準px） / Width=間隔に対する線の太さの割合 / Glow=線の間の明るさ
  Roll*       走査帯。Intensity=明暗の強さ / Darkness=暗い側の割合 / Width=帯の半分の幅（Panel高さ比） / Speed=1秒に進む割合（0.2で5秒1周）
  LineNoise*  横ノイズ。Interval=平均間隔（秒） / Duration=最長の継続時間（秒、実際は60〜100%） / Length=最長の長さ（Panel幅比）
              Thickness=最大の太さ（1080p基準px） / Count=同時に出る最大本数。同時に起きる横ずれの強さは Project Settings の Normal Noise
"""
import unreal

OVERLAY_VALUES = {
    # Weak（ゲームの既定）：走査線が常に見え、走査帯と横ノイズがときどき分かる。文字の読みやすさは落とさない。
    '/Game/REBoarGetch/UI/CRT/MI_UI_CRT_Overlay_Weak': {
        'ScanlineIntensity': 0.42, 'ScanlinePeriod': 3.0, 'ScanlineWidth': 0.4, 'ScanlineGlow': 0.05, 'ScanlineSpeed': 0.0,
        'NoiseIntensity': 0.07, 'NoiseScale': 2.0, 'NoiseSpeed': 20.0,
        'RollIntensity': 0.2, 'RollDarkness': 1.4, 'RollWidth': 0.24, 'RollSpeed': 0.2, 'FlickerIntensity': 0.0,
        'LineNoiseIntensity': 1.0, 'LineNoiseInterval': 2.0, 'LineNoiseDuration': 0.28, 'LineNoiseLength': 0.8,
        'LineNoiseThickness': 3.0, 'LineNoiseCount': 8.0},
    # Medium：ブラウン管の質感が前に出る強さ。走査線がゆっくり流れ、わずかに明滅する。
    '/Game/REBoarGetch/UI/CRT/MI_UI_CRT_Overlay_Medium': {
        'ScanlineIntensity': 0.58, 'ScanlinePeriod': 3.0, 'ScanlineWidth': 0.4, 'ScanlineGlow': 0.07, 'ScanlineSpeed': 6.0,
        'NoiseIntensity': 0.14, 'NoiseScale': 2.0, 'NoiseSpeed': 24.0,
        'RollIntensity': 0.24, 'RollDarkness': 1.4, 'RollWidth': 0.24, 'RollSpeed': 0.2, 'FlickerIntensity': 0.05,
        'LineNoiseIntensity': 1.0, 'LineNoiseInterval': 1.7, 'LineNoiseDuration': 0.3, 'LineNoiseLength': 0.9,
        'LineNoiseThickness': 3.0, 'LineNoiseCount': 10.0},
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
