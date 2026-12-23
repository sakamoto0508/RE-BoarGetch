"""剣の柄の取り込み・材質・判定点Socket・装備用BPを用意します（headless commandlet、再実行可）。

  MSYS_NO_PATHCONV=1 bash Tools/Verification/run_ue_py.sh "$PWD/SourceArt/EnergyBlade/Scripts/ue_setup_sword_gadget.py"

- SM_EnergyBlade_Handle：未取り込みのときだけ FBX から Import（Collision・Lightmap UV・Nanite なし）
- 柄の材質：白・青・黄・発光はボアレーダーの MI を共用し、濃紺ラバーと暗色金属だけ新しい MI を作る
- SM_EnergyBlade_Blade：BladeBase / BladeMid / BladeTip の Socket を付ける（+Z が刃先）。形状と材質は変えない
- BP_SwordGadget：AGadgetBase を親にした見た目だけのBP。効果・当たり判定・ガジェット定義は持たず、Catalog にも登録しない
    DefaultSceneRoot > GripRoot（手に対する握り位置。位置と角度の調整はここだけ） > HandleMesh > BladeMesh
    装備先は hand_r の骨。プレイヤーの Mesh・Skeleton・アミ用Socketは変更しない
Log: SourceArt/EnergyBlade/Logs/ue_setup_sword_gadget.json
"""
import json, os, traceback, unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = '/Game/REBoarGetch/Art/Meshes/EnergyBlade'
RADAR = '/Game/REBoarGetch/Art/Meshes/BoarRadar'
SOLID_MASTER = '/Game/REBoarGetch/Art/Meshes/RecoveryBattery/M_RecoveryBatteryCell'
BP_DIR, BP_NAME = '/Game/REBoarGetch/BP/Gadget', 'BP_SwordGadget'
HANDLE, BLADE = 'SM_EnergyBlade_Handle', 'SM_EnergyBlade_Blade'

# 握り位置：装備先の骨 hand_r に対する握り中心（cm、UE の骨の軸）。
# 位置：待機・走り・ジャンプの右手の Mesh と柄を照合し、指の内側に柄が収まり、手への食い込みが浅い点を選んだ。
# 向き：刃先をアミの柄と同じ方向（手に対する hand_r_net_socket の +Z）へ向け、刃の広い面は指の向きに沿わせる。
# 既存の待機・歩き・空中アニメーションの右手はこの方向に棒を持つ姿勢で、手に垂直に立てると刃が顔を通る。
GRIP_LOC = (-0.28, -4.51, 4.98)
GRIP_QUAT = (-0.251846, 0.575787, -0.660737, 0.41045)
BLADE_OFFSET_Z = 24.52     # 柄の原点（握り中心）から刃の発生口まで
BLADE_LENGTH = 68.0
BLADE_SOCKETS = {'BladeBase': 0.0, 'BladeMid': BLADE_LENGTH * 0.5, 'BladeTip': BLADE_LENGTH}

SHARED = {'Body_White': 'MI_BoarRadar_White', 'Panel_Blue': 'MI_BoarRadar_Blue',
          'Accent_Yellow': 'MI_BoarRadar_Yellow', 'Glow': 'MI_BoarRadar_Glow'}
# 色と質感は EnergyBlade.blend の材質と同じ（色は sRGB）。
OWN = {'Dark_Rubber': ('MI_EnergyBlade_DarkRubber', '252941', {'Metallic': 0.0, 'Roughness': 0.61}),
       'Dark_Metal': ('MI_EnergyBlade_DarkMetal', '394458', {'Metallic': 0.35, 'Roughness': 0.37})}
SELF_ILLUMINATION = 0.05   # 暗い室内で濃色部が黒くつぶれないための下限。他のガジェットの濃色部と同じ値

E, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
BEL = unreal.BlueprintEditorLibrary
rep = {'created': []}


def srgb(h):
    def lin(c):
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    return unreal.LinearColor(*[lin(int(h[i:i + 2], 16) / 255.0) for i in (0, 2, 4)], 1.0)


def save(asset):
    assert E.save_loaded_asset(asset, False), 'save failed: ' + asset.get_name()


def import_handle():
    path = ART + '/' + HANDLE
    if E.does_asset_exist(path):
        return unreal.load_asset(path)
    ui = unreal.FbxImportUI()
    for k, v in dict(import_mesh=True, import_materials=False, import_textures=False, import_as_skeletal=False).items():
        ui.set_editor_property(k, v)
    sd = ui.get_editor_property('static_mesh_import_data')
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False,
                     normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        sd.set_editor_property(k, v)
    t = unreal.AssetImportTask()
    for k, v in dict(filename=os.path.join(ROOT, 'FBX', HANDLE + '.fbx'), destination_path=ART, destination_name=HANDLE,
                     replace_existing=False, automated=True, save=False, options=ui).items():
        t.set_editor_property(k, v)
    TOOLS.import_asset_tasks([t])
    sm = unreal.load_asset(path)
    assert sm, 'import failed: ' + HANDLE
    rep['created'].append(HANDLE)
    return sm


def materials():
    out = {slot: unreal.load_asset(RADAR + '/' + n) for slot, n in SHARED.items()}
    master = unreal.load_asset(SOLID_MASTER)
    for slot, (name, color, scalars) in OWN.items():
        path = ART + '/' + name
        if not E.does_asset_exist(path):
            mi = TOOLS.create_asset(name, ART, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            MEL.set_material_instance_parent(mi, master)
            MEL.set_material_instance_vector_parameter_value(mi, 'BaseColor', srgb(color))
            for k, v in dict(scalars, SelfIllumination=SELF_ILLUMINATION, EmissiveStrength=0.0).items():
                MEL.set_material_instance_scalar_parameter_value(mi, k, v)
            MEL.update_material_instance(mi)
            save(mi)
            rep['created'].append(name)
        out[slot] = unreal.load_asset(path)
    assert all(out.values()), 'missing material'
    return out


def setup_handle(sm, mats):
    changed = HANDLE in rep['created']
    for i, s in enumerate(sm.get_editor_property('static_materials')):
        want = mats[str(s.get_editor_property('material_slot_name'))]
        if sm.get_material(i) != want:
            sm.set_material(i, want)
            changed = True
    nan = sm.get_editor_property('nanite_settings')
    if nan.get_editor_property('enabled'):
        nan.set_editor_property('enabled', False)
        sm.set_editor_property('nanite_settings', nan)
        changed = True
    if changed:
        save(sm)


def setup_blade_sockets(sm):
    changed = False
    for name, z in BLADE_SOCKETS.items():
        s = sm.find_socket(name)
        if s is None:
            s = unreal.new_object(unreal.StaticMeshSocket, sm)
            s.set_editor_property('socket_name', name)
            sm.add_socket(s)
            changed = True
        if abs(s.get_editor_property('relative_location').z - z) > 0.001:
            s.set_editor_property('relative_location', unreal.Vector(0.0, 0.0, z))
            changed = True
    if changed:
        save(sm)


def components(bp):
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    out = {}
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        o = lib.get_object(lib.get_data(h))
        out[o.get_name().replace('_GEN_VARIABLE', '')] = (h, o)
    return out


def add(bp, parent, cls, name):
    have = components(bp)
    if name not in have:
        sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
        h, fail = sds.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=have[parent][0], new_class=cls, blueprint_context=bp))
        assert not str(fail), str(fail)
        sds.rename_subobject(h, unreal.Text(name))
        have = components(bp)
    return have[name][1]


def setup_bp(handle, blade):
    path = BP_DIR + '/' + BP_NAME
    if E.does_asset_exist(path):
        rep['bp'] = 'kept'      # 手で調整した握り位置を上書きしない。作り直すときはアセットを消してから実行する
        return unreal.load_asset(path)
    f = unreal.BlueprintFactory()
    f.set_editor_property('parent_class', unreal.GadgetBase)
    bp = TOOLS.create_asset(BP_NAME, BP_DIR, unreal.Blueprint, f)
    grip = add(bp, 'DefaultSceneRoot', unreal.SceneComponent, 'GripRoot')
    grip.set_editor_property('relative_location', unreal.Vector(*GRIP_LOC))
    grip.set_editor_property('relative_rotation', unreal.Quat(*GRIP_QUAT).rotator())
    for parent, name, mesh, z in (('GripRoot', 'HandleMesh', handle, 0.0), ('HandleMesh', 'BladeMesh', blade, BLADE_OFFSET_Z)):
        c = add(bp, parent, unreal.StaticMeshComponent, name)
        c.set_editor_property('static_mesh', mesh)
        c.set_editor_property('relative_location', unreal.Vector(0.0, 0.0, z))
        c.set_collision_profile_name('NoCollision')
        c.set_editor_property('generate_overlap_events', False)
        c.set_editor_property('can_character_step_up_on', unreal.CanBeCharacterBase.ECB_NO)
    components(bp)['BladeMesh'][1].set_editor_property('cast_shadow', False)   # 光の刃なので影を落とさない
    BEL.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property('equip_socket_name', 'hand_r')
    cdo.set_editor_property('cooldown_seconds', 0.0)     # 剣は攻撃硬直で連打を制限し、Cooldown を使わない
    BEL.compile_blueprint(bp)
    save(bp)
    rep['created'].append(BP_NAME)
    return bp


def mesh_info(sm):
    b, agg = sm.get_bounding_box(), sm.get_editor_property('body_setup').get_editor_property('agg_geom')
    return {'tris': sm.get_num_triangles(0), 'verts': sm.get_num_vertices(0),
            'min': [round(x, 2) for x in b.min.to_tuple()], 'max': [round(x, 2) for x in b.max.to_tuple()],
            'nanite': sm.get_editor_property('nanite_settings').get_editor_property('enabled'),
            'collision_shapes': sum(len(agg.get_editor_property(k)) for k in ('box_elems', 'sphere_elems', 'sphyl_elems', 'convex_elems')),
            'slots': {str(s.get_editor_property('material_slot_name')): s.get_editor_property('material_interface').get_name()
                      for s in sm.get_editor_property('static_materials')}}


def main():
    handle, blade = import_handle(), unreal.load_asset(ART + '/' + BLADE)
    setup_handle(handle, materials())
    setup_blade_sockets(blade)
    bp = setup_bp(handle, blade)
    rep['handle'], rep['blade'] = mesh_info(handle), mesh_info(blade)
    rep['sockets'] = {n: [round(x, 3) for x in blade.find_socket(n).get_editor_property('relative_location').to_tuple()] for n in BLADE_SOCKETS}
    cdo = unreal.get_default_object(bp.generated_class())
    rep['equip_socket'] = str(cdo.get_editor_property('equip_socket_name'))
    rep['cooldown'] = cdo.get_editor_property('cooldown_seconds')
    rep['components'] = {n: {'loc': [round(x, 3) for x in o.get_editor_property('relative_location').to_tuple()],
                             'rot_pyr': [round(x, 3) for x in (lambda r: (r.pitch, r.yaw, r.roll))(o.get_editor_property('relative_rotation'))]}
                         for n, (h, o) in components(bp).items() if isinstance(o, unreal.SceneComponent)}
    rep['ok'] = True


try:
    main()
except Exception:
    rep['ok'], rep['error'] = False, traceback.format_exc()
    unreal.log_error(rep['error'])
with open(os.path.join(ROOT, 'Logs', 'ue_setup_sword_gadget.json'), 'w', encoding='utf-8') as fp:
    json.dump(rep, fp, indent=1)
unreal.log_warning('[Sword] COMPLETE ok=%s' % rep['ok'])
