"""レトロ描画の設定・プリセット値・MPC・パッチ済みMaterialのグラフ・参照関係をJSONに書き出します（何も保存しません）。

NullRHIのコマンドレットで実行します。 -RRTag=<出力名>  出力: Saved/RetroRender/Baseline/<tag>/state.json
"""
import json, os, unreal

args = unreal.SystemLibrary.get_command_line().split()
arg = lambda k, d: next((t.split('=', 1)[1].strip('"') for t in args if t.startswith('-' + k + '=')), d)
root = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT = os.path.join(root, 'Saved/RetroRender/Baseline', arg('RRTag', 'test'))
mel, lib = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
reg = unreal.AssetRegistryHelpers.get_asset_registry()
reg.scan_paths_synchronous(['/RetroRender'], True)
pkg = lambda o: o.get_path_name().split('.')[0] if o else None
out = {}


def describe(e):
    d = {'class': e.get_class().get_name(), 'desc': str(e.get_editor_property('desc'))}
    for prop in ('parameter_name', 'default_value', 'code', 'mip_value_mode', 'input_name', 'output_name', 'coordinate_index', 'world_position_shader_offset'):
        try:
            v = e.get_editor_property(prop)
            d[prop] = v.export_text() if hasattr(v, 'export_text') else str(v)
        except Exception:
            pass
    for prop in ('collection', 'material_function'):
        try:
            d[prop] = pkg(e.get_editor_property(prop))
        except Exception:
            pass
    return d


def graph(m):
    nodes = mel.get_material_expressions(m)
    g = {}
    for e in nodes:
        d = describe(e)
        d['inputs'] = [[str(n), s.get_name() if s else None] for n, s in zip(mel.get_material_expression_input_names(e), mel.get_inputs_for_material_expression(m, e))]
        g[e.get_name()] = d
    wpo = mel.get_material_property_input_node(m, unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    return {'wpo': wpo.get_name() if wpo else None, 'nodes': g}


opts = unreal.AssetRegistryDependencyOptions(True, True, False, False, False)
paths = sorted({str(a.package_name) for a in reg.get_assets_by_path('/RetroRender', True)})
out['plugin_assets'] = {p: {'depends': sorted(str(d) for d in reg.get_dependencies(p, opts) or []),
                            'referencers': sorted(str(d) for d in reg.get_referencers(p, opts) or [])} for p in paths}
out['presets'] = [p.export_text() for p in unreal.load_asset('/RetroRender/DA_RetroPresets').get_editor_property('presets')]
out['collections'] = {}
for p in ('/RetroRender/MPC_Retro', '/Game/ThirdParty/LPRiverForest/Materials/Common/MPC_UnlitStrength'):
    a = unreal.load_asset(p)
    out['collections'][p] = {str(s.get_editor_property('parameter_name')): s.get_editor_property('default_value') for s in a.get_editor_property('scalar_parameters')} if a else None
out['functions'] = {p: sorted(json.dumps(describe(e), sort_keys=True) for e in mel.get_material_function_expressions(unreal.load_asset(p)))
                    for p in paths if p.split('/')[-1].startswith('MF_')}
users = {r for p in paths for r in out['plugin_assets'][p]['referencers'] if r.startswith('/Game/')}
out['materials'], out['material_instances'] = {}, {}
for p in sorted(users):
    a = unreal.load_asset(p)
    if isinstance(a, unreal.Material):
        out['materials'][p] = graph(a)
record = json.load(open(os.path.join(root, 'Config/RetroRender/PatchRecord.json'), encoding='utf-8'))
for p in record.get('reparented', []):
    a = unreal.load_asset(p)
    out['material_instances'][p] = pkg(a.get_editor_property('parent')) if a else 'missing'
ini = open(os.path.join(root, 'Config/DefaultGame.ini'), encoding='utf-8', errors='replace').read()
out['settings_ini'] = ini.split('[/Script/RetroRender.RetroRenderSettings]')[1].split('\n[')[0].strip().splitlines()
os.makedirs(OUT, exist_ok=True)
json.dump(out, open(os.path.join(OUT, 'state.json'), 'w', encoding='utf-8'), indent=1, ensure_ascii=False, sort_keys=True)
unreal.log_warning('[RetroBaseline] state COMPLETE materials=%d' % len(out['materials']))
