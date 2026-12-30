#!/bin/sh
# Usage: build.sh [Target] [Configuration]  既定は REBoarGetchEditor Development。エラーと結果だけを表示する。
ROOT=$(cd "$(dirname "$0")/../.." && pwd); T=${1:-REBoarGetchEditor}; C=${2:-Development}
ENGINE=$(cygpath -u "$(powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$ROOT/Tools/Verification/FindEngine.ps1")" | tr -d '\r')")
L=$ROOT/Saved/Verification/RR_build_$T$C.log
"$ENGINE/Engine/Build/BatchFiles/Build.bat" $T Win64 $C -Project="$(cygpath -m "$ROOT/REBoarGetch.uproject")" -WaitMutex -NoHotReload > "$L" 2>&1; S=$?
grep -E "error|warning C|Result:|Total execution" "$L" | sort -u | head -40; exit $S
