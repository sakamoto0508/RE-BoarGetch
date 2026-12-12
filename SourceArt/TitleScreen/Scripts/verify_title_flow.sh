#!/bin/sh
# 起動フローをゲーム（-game）で実際に動かし、verify_title_flow.py で状態遷移の記録と連番PNGを撮る（PIEは使わない）。
# Usage: sh SourceArt/TitleScreen/Scripts/verify_title_flow.sh <normal|skip|race|perf|timing|options|options_restart> [-ResX=960 -ResY=540]
# options はセーブデータの削除まで試すので、Savedフォルダを Saved_TitleOptions へ分け、手元のセーブの写しで動かす（手元のセーブと設定には触れない）。
# 録音して音量を比べるので、非アクティブなウィンドウを消音する既定の設定も切る。
# options_restart は options の直後に実行し、同じフォルダで起動し直した後の状態を確かめる。終わったら Saved_TitleOptions を消す。
# perf・timing・options 以外は -benchmark -fps=30（固定タイムステップ 1/30秒）で動かすので、撮影が遅くてもゲーム内の時間は飛ばない。
# Log: Saved/TitleScreen/verify_<scenario>.log
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
SCENARIO=${1:-normal}
shift
RES=${*:--ResX=960 -ResY=540}
ENGINE=$(powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$ROOT/Tools/Verification/FindEngine.ps1")") || exit 1
ENGINE=$(cygpath -u "$(printf '%s' "$ENGINE" | tr -d '\r')")
mkdir -p "$ROOT/Saved/TitleScreen"
LOG=$ROOT/Saved/TitleScreen/verify_$SCENARIO.log
TIMING="-benchmark -fps=30"
case "$SCENARIO" in perf|timing|options*) TIMING="" ;; esac
SAVED=""
case "$SCENARIO" in options*) SAVED="-saveddirsuffix=TitleOptions -ForceRes -ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0" ;; esac
if [ "$SCENARIO" = options ]; then
    rm -rf "${ROOT:?}/Saved_TitleOptions"
    mkdir -p "$ROOT/Saved_TitleOptions/SaveGames"
    cp "$ROOT"/Saved/SaveGames/REBoarGetch_Progress.sav "$ROOT/Saved_TitleOptions/SaveGames/"
fi
# GameDefaultMap（L_Title）から起動する。Mapを引数で指定しないので、実際の起動と同じ経路になる。
MSYS_NO_PATHCONV=1 timeout 2400 "$ENGINE/Engine/Binaries/Win64/UnrealEditor.exe" "$(cygpath -m "$ROOT/REBoarGetch.uproject")" \
    -game $TIMING $SAVED -unattended -nosplash -RenderOffscreen -Windowed $RES \
    "-ExecCmds=py $(cygpath -m "$HERE/verify_title_flow.py") -TitleVerify=$SCENARIO" -abslog="$(cygpath -m "$LOG")" > /dev/null 2>&1
echo "exit $?"
grep -h -E "\[TitleVerify\]|\[Title\]|LogREBoarGetch: (Error|Warning)|Ensure condition|Fatal" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//'
if [ "$SCENARIO" = options_restart ]; then rm -rf "${ROOT:?}/Saved_TitleOptions"; fi
