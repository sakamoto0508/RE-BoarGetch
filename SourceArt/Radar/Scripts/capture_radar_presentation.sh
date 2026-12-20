#!/bin/sh
# ボアレーダーの反応演出（頭上HUD・端末）を -game（固定タイムステップ 1/30秒）でUI込みのPNGに撮る。PIEは使わない。
# Usage: sh SourceArt/Radar/Scripts/capture_radar_presentation.sh   （Editorを閉じて実行）
# 出力: SourceArt/Radar/Preview/ingame/*.png（Preview/ はGit管理外）  Log: Saved/Radar/capture_radar_presentation.log
# 進行セーブ（Saved/SaveGames）は撮影の前後で退避・復元する。音は -NoSound で鳴らさない（発音のタイミングはログのビープ回数で見る）。
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
ENGINE=$(powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$ROOT/Tools/Verification/FindEngine.ps1")") || exit 1
ENGINE=$(cygpath -u "$(printf '%s' "$ENGINE" | tr -d '\r')")
WORK=$ROOT/Saved/Radar
LOG=$WORK/capture_radar_presentation.log
BACKUP=$WORK/SaveGamesBackup
mkdir -p "$WORK" "$ROOT/Saved/SaveGames"
if [ -d "$BACKUP" ]; then echo "SaveGames backup already exists: $BACKUP (restore it first)"; exit 1; fi
cp -r "$ROOT/Saved/SaveGames" "$BACKUP" || exit 1
restore() { rm -rf "$ROOT/Saved/SaveGames" && cp -r "$BACKUP" "$ROOT/Saved/SaveGames" && rm -rf "$BACKUP" && echo "SaveGames restored"; }
trap restore EXIT
MSYS_NO_PATHCONV=1 timeout 1500 "$ENGINE/Engine/Binaries/Win64/UnrealEditor.exe" "$(cygpath -m "$ROOT/REBoarGetch.uproject")" /Game/REBoarGetch/Levels/Stage01/L_Stage01 \
    -game -benchmark -fps=30 -unattended -nosplash -RenderOffscreen -Windowed -ResX=1280 -ResY=720 -NoSound \
    "-ExecCmds=py $(cygpath -m "$HERE/capture_radar_presentation.py")" -abslog="$(cygpath -m "$LOG")" > /dev/null 2>&1
echo "exit $?"
grep -h "\[RadarCapture\]\|\[Radar\]" "$LOG" | sed 's/^.*\(\[RadarCapture\]\|\[Radar\]\)/\1/'
