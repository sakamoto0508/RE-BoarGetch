#!/bin/sh
# ロビーをゲーム（-game、固定タイムステップ 1/30秒）で開き、capture_player_transfer.py で3つの遷移の転送演出を連番PNGに撮る。
# Usage: sh SourceArt/PlayerTransfer/Scripts/capture_player_transfer.sh [-PlayerTransferRes=960x540] [-PlayerTransferClips=stage_to_lobby,lobby_to_stage,title_to_lobby]
# Log: Saved/PlayerTransfer/capture_player_transfer.log
# 到着先を最初のLevelとして直接撮る場合は、開くLevelを PT_MAP で渡し -PlayerTransferDirect=title|return|stage を付ける
#   例: PT_MAP='/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign?BoarArrival=Stage' sh capture_player_transfer.sh -PlayerTransferDirect=return
# 進行セーブ（Saved/SaveGames）は撮影の前後で退避・復元する（撮影中のステージ開始・帰還で進行が書き換わらないように）。
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
ENGINE=$(powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$ROOT/Tools/Verification/FindEngine.ps1")") || exit 1
ENGINE=$(cygpath -u "$(printf '%s' "$ENGINE" | tr -d '\r')")
mkdir -p "$ROOT/Saved/PlayerTransfer"
LOG=$ROOT/Saved/PlayerTransfer/capture_player_transfer.log
SAVE_BACKUP=$ROOT/Saved/PlayerTransfer/SaveGamesBackup
rm -rf "$SAVE_BACKUP" && cp -r "$ROOT/Saved/SaveGames" "$SAVE_BACKUP" || exit 1
MSYS_NO_PATHCONV=1 timeout 2400 "$ENGINE/Engine/Binaries/Win64/UnrealEditor.exe" "$(cygpath -m "$ROOT/REBoarGetch.uproject")" "${PT_MAP:-/Game/REBoarGetch/Levels/Lobby/L_Lobby_Redesign?BoarArrival=Title}" \
    -game -benchmark -fps=30 -unattended -nosplash -RenderOffscreen -Windowed -ResX=960 -ResY=540 -NoSound \
    "-ExecCmds=py $(cygpath -m "$HERE/capture_player_transfer.py") $*" -abslog="$(cygpath -m "$LOG")" > /dev/null 2>&1
echo "exit $?"
rm -rf "$ROOT/Saved/SaveGames" && cp -r "$SAVE_BACKUP" "$ROOT/Saved/SaveGames" && echo "SaveGames restored"
grep -h "\[PlayerTransfer\]\|\[LobbyArrival\]\|\[StageIntro\]\|\[Presentation\]" "$LOG" | sed 's/^.*\(\[PlayerTransfer\]\|\[LobbyArrival\]\|\[StageIntro\]\|\[Presentation\]\)/\1/'
