#!/bin/sh
# Usage: run_baseline.sh <tag> [state] [views] [game]   既定は3つ全部。title だけの撮り直しもできる（同時に動かすときは RR_SUFFIX で保存先を分ける）。
# 出力: Saved/RetroRender/Baseline/<tag>/。比較は node compare.js <tagA> <tagB>。
# 独立した撮影は2プロセスずつ並列に動かす（VRAM 8GB・メモリ32GBで安全な数）。
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../../.." && pwd)
TAG=$1; shift; [ -n "$TAG" ] || { echo "tag required"; exit 2; }
WHAT=${*:-state views game}
ENGINE=$(cygpath -u "$(powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$ROOT/Tools/Verification/FindEngine.ps1")" | tr -d '\r')")
P=$(cygpath -m "$ROOT/REBoarGetch.uproject"); H=$(cygpath -m "$HERE")
OUT=$(cygpath -m "$ROOT")/Saved/RetroRender/Baseline/$TAG; mkdir -p "$OUT/views" "$OUT/game"
export MSYS_NO_PATHCONV=1
views() { timeout 900 "$ENGINE/Engine/Binaries/Win64/UnrealEditor.exe" "$P" /Engine/Maps/Entry -ExecutePythonScript="$H/capture_views.py" -RRTag=$TAG -RRSet=$1 -benchmark -fps=30 \
    -unattended -nosplash -RenderOffscreen -Windowed -ResX=1280 -ResY=720 -NoSound -abslog="$OUT/views_$2.log" >/dev/null 2>&1; echo "views $1: exit $? $(grep -c 'RetroBaseline\] COMPLETE' "$OUT/views_$2.log") complete"; }
game() { rm -f "$OUT/game/game_$1_"*.png; timeout 600 "$ENGINE/Engine/Binaries/Win64/UnrealEditor.exe" "$P" "$2" -game -benchmark -fps=30 -deterministic -unattended -nosplash -RenderOffscreen -Windowed -ForceRes -ResX=1280 -ResY=720 -NoSound \
    -saveddirsuffix=RRBase_$1$RR_SUFFIX "-ExecCmds=py $H/capture_game.py" -RRName=$1 -RROut="$OUT/game" -abslog="$OUT/game_$1.log" >/dev/null 2>&1; echo "game $1: exit $? $(grep -c "RetroBaseline\] $1 COMPLETE" "$OUT/game_$1.log") complete"; }
state() { timeout 600 "$ENGINE/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$P" -run=pythonscript -script="$H/dump_state.py" -RRTag=$TAG -unattended -nosplash -NullRHI -abslog="$OUT/state.log" >/dev/null 2>&1; echo "state: exit $? $(grep -c 'state COMPLETE' "$OUT/state.log") complete"; }
L=/Game/REBoarGetch/Levels
for w in $WHAT; do case $w in
  state) state ;;
  title) game title $L/Title/L_Title ;; # 雲のゆらぎを調べるときの、タイトルだけの撮り直し
  views) views stage1,features a & views lobby,gadgetlab b & wait; views stage2 c & views archive d & wait ;;
  game) game stage1 $L/Stage01/L_Stage01 & game lobby $L/Lobby/L_Lobby_Redesign & wait
        game stage2 $L/Stage02/L_Stage02 & game title $L/Title/L_Title & wait
        game gadgetlab $L/GadgetLab/L_GadgetLab_Redesign_ArtPass & game archive $L/Archive/L_Archive_Redesign_ArtPass & wait ;;
esac; done
