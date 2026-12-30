#!/bin/sh
# Usage: run_py.sh <script.py> [引数...]  描画できるコマンドレットでスクリプトを動かす（シェーダーのエラーまで調べられる）。
# RR_PROJECT=<uproject> で別プロジェクトを指定できる。ログ: Saved/Verification/RR_<script>.log（RR_LOG で名前を変更）
ROOT=$(cd "$(dirname "$0")/../.." && pwd); S=$(cygpath -m "$(realpath "$1")"); shift
ENGINE=$(cygpath -u "$(powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$ROOT/Tools/Verification/FindEngine.ps1")" | tr -d '\r')")
L=$ROOT/Saved/Verification/RR_${RR_LOG:-$(basename "$S" .py)}.log; rm -f "$L"
MSYS_NO_PATHCONV=1 "$ENGINE/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$(cygpath -m "${RR_PROJECT:-$ROOT/REBoarGetch.uproject}")" -run=pythonscript -script="$S" -unattended -nosplash \
  -AllowCommandletRendering -RenderOffscreen -NoSound -abslog="$(cygpath -m "$L")" "$@" >/dev/null 2>&1
echo "exit $?"; grep -E "LogPython: (Error|Warning)|Assertion failed|Fatal error|Ensure condition" "$L" | grep -v "Deprecation\|Display: LogPython\|Toolset\|AgentSkill\|toolset" | sed 's/^\[[^]]*\]\[[^]]*\]//' | tail -${RR_LINES:-45}
grep -q "Fatal error\|Assertion failed\|LogPython: Error: Traceback.*Retro" "$L" && exit 1; grep -q COMPLETE "$L"
