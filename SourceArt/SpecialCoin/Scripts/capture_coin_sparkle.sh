#!/bin/sh
# 特別コインの待機中のきらきら（星・反射）を -game（固定タイムステップ 1/30秒）で連番PNGに撮り、MP4にする。PIEは使わない。
# Usage: sh SourceArt/SpecialCoin/Scripts/capture_coin_sparkle.sh   （Editorを閉じて実行）
# 出力: SourceArt/SpecialCoin/Preview/SpecialCoin_sparkle_ingame.mp4   Log: Saved/SpecialCoin/capture_coin_sparkle.log
# 取得済みのコインは出現しないため、進行セーブ（Saved/SaveGames）を退避して空の状態で撮り、後で復元する。
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
ENGINE=$(powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$ROOT/Tools/Verification/FindEngine.ps1")") || exit 1
ENGINE=$(cygpath -u "$(printf '%s' "$ENGINE" | tr -d '\r')")
WORK=$ROOT/Saved/SpecialCoin
LOG=$WORK/capture_coin_sparkle.log
BACKUP=$WORK/SaveGamesBackup
mkdir -p "$WORK" "$ROOT/Saved/SaveGames"
# 前回の中断で退避したままのセーブがあれば、それが本物なので上書きせずに止める。
if [ -d "$BACKUP" ]; then echo "SaveGames backup already exists: $BACKUP (restore it first)"; exit 1; fi
cp -r "$ROOT/Saved/SaveGames" "$BACKUP" || exit 1
restore() { rm -rf "$ROOT/Saved/SaveGames" && cp -r "$BACKUP" "$ROOT/Saved/SaveGames" && rm -rf "$BACKUP" && echo "SaveGames restored"; }
trap restore EXIT
rm -f "$ROOT/Saved/SaveGames"/*.sav
MSYS_NO_PATHCONV=1 timeout 1500 "$ENGINE/Engine/Binaries/Win64/UnrealEditor.exe" "$(cygpath -m "$ROOT/REBoarGetch.uproject")" /Game/REBoarGetch/Levels/Stage01/L_Stage01 \
    -game -benchmark -fps=30 -unattended -nosplash -RenderOffscreen -Windowed -ResX=1280 -ResY=720 -NoSound \
    "-ExecCmds=py $(cygpath -m "$HERE/capture_coin_sparkle.py")" -abslog="$(cygpath -m "$LOG")" > /dev/null 2>&1
echo "exit $?"
grep -h "\[CoinCapture\]" "$LOG" | sed 's/^.*LogPython: //'
BLENDER="C:/Program Files/Blender Foundation/Blender 5.2/blender.exe"
"$BLENDER" -b --factory-startup --python "$(cygpath -m "$HERE/concept_sparkle.py")" -- encode ingame_frames SpecialCoin_sparkle_ingame.mp4 2>&1 | grep "Concept"
