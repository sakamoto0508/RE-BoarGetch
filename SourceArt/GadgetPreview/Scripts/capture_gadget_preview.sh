#!/bin/sh
# 装備画面の「試用プレビュー」に使うガジェットの実演を、-game（固定タイムステップ 1/60秒）で連番PNGに撮る。PIEは使わない。
# Usage: sh SourceArt/GadgetPreview/Scripts/capture_gadget_preview.sh [GadgetId]   （省略時は全部）
# 出力: SourceArt/GadgetPreview/Preview/<GadgetId>/<nn>.png（Preview/ はGit管理外）  Log: Saved/Verification/GadgetPreview/capture.log
# 進行セーブには触れない：Saved_GadgetPreview へ複製したセーブで起動する。
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
ENGINE=$(powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$ROOT/Tools/Verification/FindEngine.ps1")") || exit 1
ENGINE=$(cygpath -u "$(printf '%s' "$ENGINE" | tr -d '\r')")
WORK=$ROOT/Saved_GadgetPreview
LOG=$WORK/capture.log
rm -rf "$WORK"
mkdir -p "$WORK"
[ -d "$ROOT/Saved/SaveGames" ] && cp -r "$ROOT/Saved/SaveGames" "$WORK/SaveGames"
MSYS_NO_PATHCONV=1 timeout 1200 "$ENGINE/Engine/Binaries/Win64/UnrealEditor.exe" "$(cygpath -m "$ROOT/REBoarGetch.uproject")" /Game/REBoarGetch/Levels/Stage01/L_Stage01 \
    -game -benchmark -fps=60 -unattended -nosplash -RenderOffscreen -Windowed -ResX=1280 -ResY=720 -NoSound -saveddirsuffix=GadgetPreview \
    -GadgetPreviewTake="${1:-all}" \
    "-ExecCmds=py $(cygpath -m "$HERE/capture_gadget_preview.py")" -abslog="$(cygpath -m "$LOG")" > /dev/null 2>&1
echo "exit $?"
grep -h "\[GadgetPreview\]\|\[Net\]" "$LOG" | sed 's/^.*\(\[GadgetPreview\]\|\[Net\]\)/\1/'
# 複製したSavedは残さず、ログだけ確認用の場所へ移す。
mkdir -p "$ROOT/Saved/Verification/GadgetPreview"
mv -f "$LOG" "$ROOT/Saved/Verification/GadgetPreview/capture.log" && rm -rf "$WORK"
