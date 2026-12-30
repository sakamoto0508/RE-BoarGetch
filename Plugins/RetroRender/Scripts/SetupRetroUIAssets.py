"""Creates/refreshes /RetroRender/M_RetroUI, the effect material of the Retro UI Retainer Box, from Shaders/RetroUI.hlsl.

UnrealEditor-Cmd <Project>.uproject -run=pythonscript -script=<this> -unattended -nosplash -AllowCommandletRendering
"""
from pathlib import Path
import sys
import unreal

HERE = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE))
import retro_project  # noqa: E402

retro_project.scan_plugin_content()
lib, mel, tool = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.RetroRenderEditorLibrary
PATH = retro_project.PLUGIN_ROOT + '/M_RetroUI'
# 名前と既定値。実行時の値は URetroUIRetainerBox が全て書き込む（名前は GetRetroUIParameterDescriptors と同じ）。
SCALARS = {'Pixelation': 0, 'PixelSize': 2, 'ColorQuantization': 0, 'ColorLevels': 8, 'DitheringStrength': 0, 'ScanlineStrength': 0,
           'ScanlineSpacing': 3, 'PhosphorMask': 0, 'ChromaticAberration': 0, 'ColorBleed': 0, 'Glow': 0, 'Curvature': 0, 'Vignette': 0,
           'Noise': 0, 'Flicker': 0, 'Monochrome': 0, 'Saturation': 1, 'Brightness': 1, 'Contrast': 1,
           'EffectStrength': 1, 'DpiScale': 1}

material = unreal.load_asset(PATH) if lib.does_asset_exist(PATH) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(
    'M_RetroUI', retro_project.PLUGIN_ROOT, unreal.Material, unreal.MaterialFactoryNew())
tool.remove_retro_expressions(material, [])
material.set_editor_property('material_domain', unreal.MaterialDomain.MD_UI)
material.set_editor_property('blend_mode', unreal.BlendMode.BLEND_ALPHA_COMPOSITE)


def node(cls, y, **props):
    e = mel.create_material_expression(material, getattr(unreal, 'MaterialExpression' + cls), -900, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def link(a, out, b, pin):
    assert mel.connect_material_expressions(a, out, b, pin), '%s -> %s' % (a.get_name(), pin)


inputs = {'UV': node('TextureCoordinate', -400), 'Time': node('Time', -300, ignore_pause=True),
          'Tex': node('TextureObjectParameter', -200, parameter_name='Texture', texture=unreal.load_asset('/Engine/EngineResources/Black'))}
for i, (name, value) in enumerate(SCALARS.items()):
    inputs[name] = node('ScalarParameter', i * 80, parameter_name=name, default_value=float(value), group='Retro UI')
inputs['TintColor'] = node('VectorParameter', len(SCALARS) * 80, parameter_name='TintColor', default_value=unreal.LinearColor(1, 1, 1, 1), group='Retro UI')

custom = mel.create_material_expression(material, unreal.MaterialExpressionCustom, -300, 0)
custom.set_editor_property('code', (HERE.parent / 'Shaders' / 'RetroUI.hlsl').read_text(encoding='utf-8'))
custom.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT4)
custom.set_editor_property('description', 'RetroRender UI effect')
pins = []
for name in inputs:
    pin = unreal.CustomInput()
    pin.set_editor_property('input_name', name)
    pins.append(pin)
custom.set_editor_property('inputs', pins)
for name, source in inputs.items():
    link(source, '', custom, name)
for y, (channels, prop) in enumerate(((dict(r=True, g=True, b=True, a=False), unreal.MaterialProperty.MP_EMISSIVE_COLOR),
                                      (dict(r=False, g=False, b=False, a=True), unreal.MaterialProperty.MP_OPACITY))):
    mask = mel.create_material_expression(material, unreal.MaterialExpressionComponentMask, 0, y * 150)
    for k, v in channels.items():
        mask.set_editor_property(k, v)
    link(custom, '', mask, '')
    assert mel.connect_material_property(mask, '', prop)
mel.recompile_material(material)
errors, checked = tool.get_material_compile_errors(material)
if errors:
    raise RuntimeError('M_RetroUI: %s' % [str(e) for e in errors])
assert lib.save_loaded_asset(material, only_if_is_dirty=False)
unreal.log_warning('[RetroUI] M_RetroUI ok, shader checked=%s COMPLETE' % checked)
