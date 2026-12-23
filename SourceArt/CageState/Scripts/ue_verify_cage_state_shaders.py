"""檻の状態演出Materialのシェーダーを実際にCompileして、HLSLの誤りが無いことを確かめる（読むだけ。保存しない）。

使い方（Editorを閉じて実行。NullRHIでは確かめられないので、描画ありのcommandletで実行する）:
  UnrealEditor-Cmd <uproject> -run=pythonscript -script="<this file>" -unattended -nosplash -AllowCommandletRendering -abslog=<log>
  ログに "Failed to compile Material" が無ければ成功。
"""
import unreal

ML = unreal.MaterialEditingLibrary
PATHS = [
    '/Game/REBoarGetch/Art/Materials/Cage/M_CageFrameState',
    '/Game/REBoarGetch/Art/VFX/Cage/M_CageElectricArc',
    '/Game/REBoarGetch/Art/VFX/Cage/M_CageDataBit',
]
for p in PATHS:
    mat = unreal.load_asset(p)
    if not mat:
        unreal.log_error('[CageStateShaders] missing %s' % p)
        continue
    ML.recompile_material(mat)
    unreal.log_warning('[CageStateShaders] compiled %s' % p)
unreal.log_warning('[CageStateShaders] COMPLETE')
