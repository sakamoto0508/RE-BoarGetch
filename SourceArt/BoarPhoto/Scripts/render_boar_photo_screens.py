"""ボア個体写真が、図鑑・展示選択・リザルトの実際のWidgetでどう表示されるかをPNGへ描きます（PIEを使いません。何も保存しません）。

  sh Tools/Verification/run_ue_gui.sh "$PWD/SourceArt/BoarPhoto/Scripts/render_boar_photo_screens.py"
出力: Saved/Verification/BoarPhoto/screens/<画面>_<内容>.png

- 図鑑・展示選択はGameInstanceの進行データ（捕獲済みID）とStageCatalogを読むため、BoarUIAuthoringLibrary.begin_verification_progressで
  メモリ上だけの仮の進行データをEditor Worldへ設定します。ディスクのセーブは読み書きしません。
  一覧の行・展示カードはGetOwningPlayer()で作られるため、attach_verification_playerで一時的なPlayerControllerを付けます。
- 図鑑・展示選択は2通り描きます。
    current_*: BP_BoarGameInstanceのStageCatalogそのまま（ゲームと同じ参照。空のため各Widgetの旧StageCatalogが使われます）
    catalog_*: 検証のためだけにStage01とStage02のStageConfigを並べたStageCatalog（Stage02個体の写真表示の確認用）
- リザルトの全画面はStageConfigをGameModeから引くため、Editorでは個体を解決できません。代わりにリザルトのカードWidget
  （WBP_ResultBoarCard_CRT）へ、BoarResultWidgetと同じくStageConfigのEncyclopediaPhotoをSetBoarEntryで渡して描きます。
- 写真が無い場合の既存の表示（未捕獲の「???」、StageConfigに無い個体の「写真未登録」・仮画像）も描きます。
"""
import os
import unreal

L = unreal.BoarUIAuthoringLibrary
DT = 1.0 / 60.0
ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT = os.path.join(ROOT, 'Saved/Verification/BoarPhoto/screens').replace(chr(92), '/')
BACKGROUND = os.path.join(ROOT, 'Saved/Screenshots/Retro/20261023_183456_plaza_mid_ps1.png').replace(chr(92), '/')
SCREEN = unreal.Vector2D(1920, 1080)
CARD = unreal.Vector2D(206, 380)
GAME_INSTANCE = '/Game/REBoarGetch/BP/Core/BP_BoarGameInstance.BP_BoarGameInstance_C'
CONFIGS = ['/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage01Config', '/Game/REBoarGetch/DataAssets/StageConfig/DA_Stage02StageConfig']
ALL = ['Stage01_Boar_001', 'Stage01_Boar_002', 'Stage01_Boar_003',
       'Stage02_Boar_001', 'Stage02_Boar_002', 'Stage02_Boar_003', 'Stage02_Boar_004']
# StageConfigに存在しない個体ID（写真・個体情報が無いときの既存の表示を確認するため）。
UNKNOWN = 'Stage01_Boar_999'


def widget_class(path):
    return unreal.load_class(None, path + '.' + path.split('/')[-1] + '_C')


def draw(widget, name, seconds, size=SCREEN, background=BACKGROUND):
    frames = max(1, int(round(seconds / DT)))
    path = '%s/%s.png' % (OUT, name)
    ok = L.render_widget_to_png(widget, size, path, DT, frames, background, 1.0)
    unreal.log_warning('[BoarPhotoScreens] %s (%s)' % (path, ok))


def with_progress(widget_path, captured, catalog, body):
    # Widgetは仮のGameInstanceを設定する前に作り、Outerを確実にEditor Worldにしておく。
    w = L.create_verification_widget(widget_class(widget_path))
    gi = unreal.load_class(None, GAME_INSTANCE)
    assert L.begin_verification_progress(gi, captured, catalog), 'begin_verification_progress failed'
    try:
        assert L.attach_verification_player(w), 'attach_verification_player failed'
        body(w)
    finally:
        w.remove_from_parent()
        L.end_verification_progress()


def select_each(prefix, function, indices):
    def body(w):
        draw(w, '%s_idle' % prefix, 1.5)
        for i in indices:
            assert L.call_verification_function_with_int(w, function, i)
            draw(w, '%s_%d' % (prefix, i), 1.0)
    return body


def encyclopedia(prefix, captured, catalog, indices):
    with_progress('/Game/REBoarGetch/BP/Widget/WBP_BoarEncyclopedia_CRT', captured, catalog, select_each(prefix, 'SelectEntry', indices))


def archive(prefix, captured, catalog, indices):
    with_progress('/Game/REBoarGetch/BP/Widget/WBP_ArchiveDisplaySelection_CRT', captured, catalog, select_each(prefix, 'ChooseBoar', indices))


def definitions():
    defs = {}
    for path in CONFIGS:
        config = unreal.load_asset(path)
        for index, d in enumerate(config.get_editor_property('boar_spawn_definitions')):
            defs[str(d.get_editor_property('boar_unique_id'))] = (config, index, d)
    return defs


def result_cards(defs):
    cls = widget_class('/Game/REBoarGetch/BP/Widget/WBP_ResultBoarCard_CRT')
    for bid in ALL + [UNKNOWN]:
        card = L.create_verification_widget(cls)
        draw(card, 'result_card_%s' % bid, DT, CARD, '')
        entry = defs.get(bid)
        # BoarResultWidgetと同じ値：番号はStageConfig内の順番、写真はEncyclopediaPhoto、名前は未登録ならID、副題はStage名。
        photo = entry[2].get_editor_property('encyclopedia_photo') if entry else None
        number = unreal.Text('No.%03d' % (entry[1] + 1) if entry else 'No.---')
        stage = entry[0].get_editor_property('display_name') if entry else unreal.Text('')
        card.set_boar_entry(photo, number, unreal.Text(bid), stage, True)
        draw(card, 'result_card_%s' % bid, 1.0, CARD, '')
        card.remove_from_parent()


def main():
    os.makedirs(OUT, exist_ok=True)
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT 1')
    catalog = [unreal.load_asset(p) for p in CONFIGS]
    encyclopedia('current_encyclopedia', ALL, [], range(3))
    archive('current_archive', ALL, [], range(len(ALL)))
    encyclopedia('catalog_encyclopedia', ALL, catalog, range(len(ALL)))
    archive('catalog_archive', ALL, catalog, range(len(ALL)))
    result_cards(definitions())
    # 既存のフォールバック：未捕獲は「???」、StageConfigに無い個体は「写真未登録」・仮画像のまま。
    encyclopedia('fallback_encyclopedia', ['Stage01_Boar_002', UNKNOWN], catalog, [0, 1])
    archive('fallback_archive', ['Stage01_Boar_002', UNKNOWN], catalog, [0, 1])
    unreal.SystemLibrary.execute_console_command(None, 'Boar.UI.CRT -1')
    unreal.log_warning('[BoarPhotoScreens] COMPLETE')


try:
    main()
finally:
    if '-RetroQuit' in unreal.SystemLibrary.get_command_line():
        unreal.SystemLibrary.quit_editor()
