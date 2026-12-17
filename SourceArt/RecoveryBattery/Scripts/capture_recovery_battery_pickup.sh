# Usage: sh SourceArt/RecoveryBattery/Scripts/capture_recovery_battery_pickup.sh
# ミニバッテリーセルの出現・取得・回復演出を -game（固定タイムステップ 1/30秒）で連番PNGに撮る。PIEは使わない。
# 続けて "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup --python SourceArt/RecoveryBattery/Scripts/encode_preview.py でMP4にする。
# Log: Saved/RecoveryBattery/capture_recovery_battery_pickup.log
# 進行セーブ（Saved/SaveGames）は撮影の前後で退避・復元する。
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
ENGINE=$(powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$ROOT/Tools/Verification/FindEngine.ps1")") || exit 1
ENGINE=$(cygpath -u "$(printf '%s' "$ENGINE" | tr -d '\r')")
mkdir -p "$ROOT/Saved/RecoveryBattery"
LOG=$ROOT/Saved/RecoveryBattery/capture_recovery_battery_pickup.log
SAVE_BACKUP=$ROOT/Saved/RecoveryBattery/SaveGamesBackup
SHOTS=$ROOT/Saved/Screenshots/WindowsEditor
FRAMES=$ROOT/SourceArt/RecoveryBattery/Preview/frames/pickup
mkdir -p "$SHOTS" && MARK=$ROOT/Saved/RecoveryBattery/shot_marker && touch "$MARK"
rm -rf "$SAVE_BACKUP" && cp -r "$ROOT/Saved/SaveGames" "$SAVE_BACKUP" || exit 1
MSYS_NO_PATHCONV=1 timeout 1800 "$ENGINE/Engine/Binaries/Win64/UnrealEditor.exe" "$(cygpath -m "$ROOT/REBoarGetch.uproject")" /Game/REBoarGetch/Levels/Stage01/L_Stage01 \
    -game -benchmark -fps=30 -unattended -nosplash -RenderOffscreen -Windowed -ResX=1920 -ResY=1080 -NoSound $CAPTURE_EXTRA \
    "-ExecCmds=py $(cygpath -m "$HERE/capture_recovery_battery_pickup.py")" -abslog="$(cygpath -m "$LOG")" > /dev/null 2>&1
echo "exit $?"
# 撮影中に出たスクリーンショット（UI込み）だけを、撮った順に frames/pickup/f0000.png … へ移す。
mkdir -p "$FRAMES" && rm -f "$FRAMES"/*.png
i=0; for f in $(find "$SHOTS" -maxdepth 1 -name "*.png" -newer "$MARK" | sort); do mv "$f" "$(printf "%s/f%04d.png" "$FRAMES" $i)"; i=$((i+1)); done
echo "frames $i"
rm -rf "$ROOT/Saved/SaveGames" && cp -r "$SAVE_BACKUP" "$ROOT/Saved/SaveGames" && echo "SaveGames restored"
grep -h "\[BatteryCapture\]\|Error:.*Python\|Traceback" "$LOG" | sed 's/^.*LogPython: //'
