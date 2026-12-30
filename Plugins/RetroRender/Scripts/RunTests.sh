#!/usr/bin/env bash
# RetroRender の Automation Test を実行し、結果を判定する。
#   Scripts/RunTests.sh [--project FILE] [--engine DIR] [--rendered] [--game] [filter]
#   filter     テスト名（既定 RetroRender）
#   --rendered 描画ありで実行する（既定は -NullRHI。描画結果を調べるテストは、描画なしだと自分を飛ばす）
#   --game     Editorではなく -game で実行する（Editor用のテストは含まれない）
set -u
export MSYS_NO_PATHCONV=1
FILTER=RetroRender; PROJECT=""; ENGINE="${UE_ROOT:-C:/Program Files/Epic Games/UE_5.8}"; RHI=-NullRHI; GAME=""
while [ $# -gt 0 ]; do case "$1" in
	--project) PROJECT="$2"; shift 2 ;;
	--engine) ENGINE="$2"; shift 2 ;;
	--rendered) RHI="-RenderOffscreen -Windowed -ResX=1280 -ResY=720"; shift ;;
	--game) GAME="-game"; shift ;;
	*) FILTER="$1"; shift ;;
esac; done
D="$(cd "$(dirname "$0")" && pwd)"
while [ -z "$PROJECT" ] && [ "$D" != / ]; do D="$(dirname "$D")"; PROJECT="$(ls "$D"/*.uproject 2>/dev/null | head -1)"; done
[ -f "$PROJECT" ] || { echo "No .uproject found (use --project)." >&2; exit 2; }
command -v cygpath >/dev/null && PROJECT="$(cygpath -m "$PROJECT")"
LOG="$(dirname "$PROJECT")/Saved/Logs/RetroRenderTests$GAME$([ "$RHI" = -NullRHI ] || echo -rendered).log"; rm -f "$LOG"
"$ENGINE/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$PROJECT" /Engine/Maps/Entry $GAME $RHI -unattended -nosplash -nosound -saveddirsuffix=_RetroTests \
	"-ExecCmds=Automation RunTests $FILTER" "-TestExit=Automation Test Queue Empty" "-abslog=$LOG" >/dev/null 2>&1
CODE=$?
rm -rf "${PROJECT%/*}/Saved__RetroTests" # このテスト専用の保存先。ログは Saved/Logs に残る
TOTAL=$(grep -oE "Automation Test Queue Empty [0-9]+ tests" "$LOG" | grep -oE "[0-9]+" | tail -1); TOTAL=${TOTAL:-0}
PASS=$(grep -c "Test Completed. Result={Success}" "$LOG"); BAD=$(grep -cE "Fatal error|Ensure condition failed|Unhandled Exception" "$LOG")
grep -E "LogAutomationController: (Error|Warning)|Result=\{Fail" "$LOG" | sed 's/^\[[^]]*\]\[[^]]*\]//' | head -40
echo "$PASS/$TOTAL passed, exit $CODE, crash/ensure $BAD  ($LOG)"
[ "$TOTAL" -gt 0 ] && [ "$PASS" = "$TOTAL" ] && [ "$BAD" = 0 ]
