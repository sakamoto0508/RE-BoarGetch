"""Dela Gothic One を管理対象のFont Assetにして、既存UIの参照を移します。何度実行しても同じ結果になります。

  bash Plugins/ActionCameraFramework/Scripts/RunEditorPython.sh SourceArt/CRTUI/Scripts/setup_fonts.py
  （エディタを閉じた状態で実行）

- SourceArt/Fonts/DelaGothicOne/DelaGothicOne-Regular.ttf（取得元は同じフォルダの SOURCE.md）から
  /Game/REBoarGetch/UI/Fonts/DelaGothicOne-Regular（FontFace）と /Game/REBoarGetch/UI/Fonts/DelaGothicOne_Font（Font）を作成。
  Typeface名は旧Font（git管理外の /Game/ThirdParty/...）と同じにし、各Widgetの書体指定をそのまま使えるようにする。
- 旧Fontを参照しているAssetの参照を新Fontへ置き換え、Blueprintを再コンパイルして保存（旧Font Assetは削除しない）。
結果は Saved/Verification/CRTUI/setup_fonts_result.json。
"""
import json
import pathlib
import traceback
import unreal

ROOT = pathlib.Path(unreal.Paths.project_dir()).resolve()
TTF = ROOT / 'SourceArt/Fonts/DelaGothicOne/DelaGothicOne-Regular.ttf'
OLD_FONT = '/Game/REBoarGetch/UI/Fonts/Dela_Gothic_One/DelaGothicOne-Regular_Font'
FACE = '/Game/REBoarGetch/UI/Fonts/DelaGothicOne-Regular'
FONT = '/Game/REBoarGetch/UI/Fonts/DelaGothicOne_Font'
E = unreal.EditorAssetLibrary
L = unreal.BoarUIAuthoringLibrary
OUT = {'errors': [], 'replaced': {}}


def typeface_names(font):
    """旧Fontの既定Typeface名を読みます（Widgetの書体指定と一致させるため）。読めなければ 'Regular'。"""
    try:
        composite = font.get_editor_property('composite_font')
        typeface = composite.get_editor_property('default_typeface')
        names = [str(entry.get_editor_property('name')) for entry in typeface.get_editor_property('fonts')]
        return names or ['Regular']
    except Exception as e:  # 構造を読めない場合も新Fontは作る
        OUT['typeface_read_error'] = str(e)
        return ['Regular']


def referencers(path):
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    options = unreal.AssetRegistryDependencyOptions()
    return sorted(set(str(r) for r in registry.get_referencers(path, options)))


def main():
    old = unreal.load_asset(OLD_FONT)
    names = typeface_names(old) if old else ['Regular']
    OUT['typefaces'] = names
    face = L.ensure_font_face_from_file(FACE, str(TTF))
    if face is None:
        raise RuntimeError('font face failed')
    font = L.ensure_composite_font(FONT, names, [face] * len(names))
    if font is None:
        raise RuntimeError('composite font failed')
    OUT['saved_face'] = E.save_loaded_asset(face, False)
    OUT['saved_font'] = E.save_loaded_asset(font, False)

    if old is None:
        OUT['note'] = 'old font missing; nothing to migrate'
        return
    for path in referencers(OLD_FONT):
        if path.startswith('/Game/REBoarGetch/UI/Fonts/'):
            continue
        asset = unreal.load_asset(path)
        count = L.replace_object_references_in_asset(asset, old, font)
        if isinstance(asset, unreal.Blueprint):
            unreal.BlueprintEditorLibrary.compile_blueprint(asset)
        OUT['replaced'][path] = [count, E.save_loaded_asset(asset, False)]
    OUT['remaining_referencers'] = [p for p in referencers(OLD_FONT) if not p.startswith('/Game/REBoarGetch/UI/Fonts/')]
    OUT['new_referencers'] = referencers(FONT)


try:
    main()
except Exception:
    OUT['errors'].append(traceback.format_exc())
    unreal.log_error(OUT['errors'][-1])
finally:
    out = ROOT / 'Saved/Verification/CRTUI/setup_fonts_result.json'
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(OUT, ensure_ascii=False, indent=1), encoding='utf-8')
    unreal.log_warning('[CRTFonts] COMPLETE errors=%d' % len(OUT['errors']))
