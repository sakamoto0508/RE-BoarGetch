"""ガジェットギアの装備画面：短くした文章に合わせて、各欄の位置と大きさを詰めるセットアップスクリプト。

  sh Tools/Verification/run_ue_py.sh SourceArt/CRTUI/Scripts/setup_gadget_loadout_fit.py

空いた高さを使い、枠の縁に重なっていた操作ガイドを枠の内側へ入れます。setup_gadget_loadout_tabs.py の後に実行します。文章は変えません。
"""
import pathlib
import sys

import unreal

sys.path.insert(0, str(pathlib.Path(__file__).parent))
import crt_common as C

LOADOUT = '/Game/REBoarGetch/BP/WBP/Gameplay/WBP_GadgetLoadout_CRT'
# 詳細欄の上端・高さ・紹介画像の一辺。高さは「名前＋状態1行＋説明2行」が切れずに入る値にする。
DETAIL_Y, DETAIL_H, PORTRAIT = 522, 146, 128
DETAIL_LINE_HEIGHT = 0.85
DETAIL_RECT = ((48, DETAIL_Y), (1024, DETAIL_H))
LAYOUT = {
    # 見出し：タブと重ならない高さへ上げる。
    'LabCaption': ((62, 38), (400, 20)),
    'Heading': ((58, 54), (760, 40)),
    # 一覧：4行ちょうどの高さにする。
    'CandidatesList': ((528, 218), (544, 296)),
    'SlotsArea': ((48, 188), (440, 326)),
    'SlotsList': ((0, 30), (440, 296)),
    'InfoArea': ((48, 188), (440, 326)),
    'InfoPanelBg': ((0, 30), (440, 296)),
    'Text_InfoBody': ((14, 126), (412, 192)),
    'Text_PreviewCaption': ((16, 286), (408, 26)),
    # 詳細欄：説明が短くなった分だけ低くする。
    'DetailPanel': DETAIL_RECT,
    'DetailScanGlow': DETAIL_RECT,
    'UnlockGlow': DETAIL_RECT,
    'EquipGlow': DETAIL_RECT,
    'Image_DetailIcon': ((69, DETAIL_Y + 9), (PORTRAIT, PORTRAIT)),
    'Image_PortraitLock': ((169, DETAIL_Y + 11), (26, 26)),
    'PortraitBadgeBox': ((69, DETAIL_Y + 113), (PORTRAIT, 24)),
    'Text_DetailName': ((222, DETAIL_Y + 8), (530, 36)),
    'Text_DetailRole': ((760, DETAIL_Y + 16), (292, 24)),
    'DetailDescriptionScroll': ((222, DETAIL_Y + 46), (830, 96)),
    # 最下段：操作ガイドまで枠の内側に収める。
    'Text_Status': ((58, 676), (586, 48)),
    'BackEntry': ((660, 674), (400, 50)),
    'Guide': ((60, 730), (1000, 22)),
}


def main():
    wbp = unreal.load_asset(LOADOUT)
    for name, (pos, size) in LAYOUT.items():
        C.layout(wbp, name, pos, size)
    # 左の情報欄：文が短いので、欄の中央に大きめに出す。
    C.text(wbp, 'Text_InfoBody', None, 18, (0.94, 0.98, 1.0, 1.0), 'ExtraBold', C.CENTER)
    # 詳細の説明：2行がスクロールなしで収まる行間にする。長い文はこれまでどおりスクロールで読める。
    C.find(wbp, 'Text_DetailDescription').set_editor_property('line_height_percentage', DETAIL_LINE_HEIGHT)
    C.compile_and_save(wbp)
    unreal.log_warning('[LoadoutFit] COMPLETE')


if __name__ == '__main__':
    main()
