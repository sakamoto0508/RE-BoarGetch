#!/bin/sh
# 起動フローをゲーム（-game）で実際に動かし、verify_title_flow.py で状態遷移の記録と連番PNGを撮る（PIEは使わない）。
# Usage: sh SourceArt/TitleScreen/Scripts/verify_title_flow.sh <normal|skip|race|perf|timing> [-ResX=960 -ResY=540]
# perf・timing 以外は -benchmark -fps=30（固定タイムステップ 1/30秒）で動かすので、撮影が遅くてもゲーム内の時間は飛ばない。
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
case "$SCENARIO" in perf|timing) TIMING="" ;; esac
# GameDefaultMap（L_Title）から起動する。Mapを引数で指定しないので、実際の起動と同じ経路になる。
MSYS_NO_PATHCONV=1 timeout 2400 "$ENGINE/Engine/Binaries/Win64/UnrealEditor.exe" "$(cygpath -m "$ROOT/REBoarGetch.uproject")" \
    -game $TIMING -unattended -nosplash -RenderOffscreen -Windowed $RES \
    "-ExecCmds=py $(cygpath -m "$HERE/verify_title_flow.py") -TitleVerify=$SCENARIO" -abslog="$(cygpath -m "$LOG")" > /dev/null 2>&1
echo "exit $?"
grep -h -E "\[TitleVerify\]|\[Title\]|LogREBoarGetch: (Error|Warning)|Ensure condition|Fatal" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//'
