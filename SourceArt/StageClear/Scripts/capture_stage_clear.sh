#!/bin/sh
# L_Stage01 をゲーム（-game、固定タイムステップ 1/30秒）で開き、capture_stage_clear.py でステージクリア演出をUI込みの連番PNGに撮り、MP4にする。
# Usage: sh SourceArt/StageClear/Scripts/capture_stage_clear.sh <label> [-StageClearSpot=<name>]
# 出力: SourceArt/StageClear/Preview/frames/<label>/f0000.png …、SourceArt/StageClear/Preview/StageClear_<label>.mp4（Preview/ はGit管理外）
# Log: Saved/StageClear/capture_<label>.log（[StageClearCapture] trace に各Tickのカメラ・Montage位置）
# 進行セーブ（Saved/SaveGames）は撮影の前後で退避・復元する（撮影中のClearで進行が書き換わらないように）。
LABEL=${1:?label}
shift
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
ENGINE=$(powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$ROOT/Tools/Verification/FindEngine.ps1")") || exit 1
ENGINE=$(cygpath -u "$(printf '%s' "$ENGINE" | tr -d '\r')")
mkdir -p "$ROOT/Saved/StageClear"
LOG=$ROOT/Saved/StageClear/capture_$LABEL.log
SHOTS=$ROOT/Saved/Screenshots/WindowsEditor
FRAMES=$ROOT/SourceArt/StageClear/Preview/frames/$LABEL
SAVE_BACKUP=$ROOT/Saved/StageClear/SaveGamesBackup
MARKER=$ROOT/Saved/StageClear/capture.marker
rm -rf "$SAVE_BACKUP" && cp -r "$ROOT/Saved/SaveGames" "$SAVE_BACKUP" || exit 1
touch "$MARKER"
MSYS_NO_PATHCONV=1 timeout 1800 "$ENGINE/Engine/Binaries/Win64/UnrealEditor.exe" "$(cygpath -m "$ROOT/REBoarGetch.uproject")" /Game/REBoarGetch/Levels/Stage01/L_Stage01 \
    -game -benchmark -fps=30 -unattended -nosplash -RenderOffscreen -Windowed -ResX=960 -ResY=540 -NoSound \
    "-ExecCmds=py $(cygpath -m "$HERE/capture_stage_clear.py") $*" -abslog="$(cygpath -m "$LOG")" > /dev/null 2>&1
echo "exit $?"
rm -rf "$ROOT/Saved/SaveGames" && cp -r "$SAVE_BACKUP" "$ROOT/Saved/SaveGames" && echo "SaveGames restored"
# shot showui はファイル名を指定できないため、この撮影で増えた分を撮影順に連番へ付け直す。
rm -rf "$FRAMES" && mkdir -p "$FRAMES"
i=0
for f in $(find "$SHOTS" -newer "$MARKER" -name 'ScreenShot*.png' | sort -V); do
    mv "$f" "$FRAMES/$(printf 'f%04d.png' $i)"
    i=$((i + 1))
done
echo "frames $i"
grep -h "\[StageClearCapture\]\|\[StageClear\]" "$LOG" | grep -v "trace f" | sed 's/^.*\(\[StageClearCapture\]\|\[StageClear\]\)/\1/'
BLENDER=${BLENDER:-"/c/Program Files/Blender Foundation/Blender 5.2/blender.exe"}
"$BLENDER" -b --factory-startup --python "$(cygpath -w "$HERE/encode_sequence.py")" -- "$(cygpath -w "$FRAMES")" \
    "$(cygpath -w "$ROOT/SourceArt/StageClear/Preview/StageClear_$LABEL.mp4")" 30 f 2>&1 | grep ENCODED
