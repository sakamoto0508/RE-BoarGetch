#!/bin/sh
# L_Title をゲーム（-game、固定タイムステップ 1/30秒）で開き、capture_title_movie.py で確認用の連番PNGを撮る。
# Usage: sh SourceArt/TitleMovie/Scripts/capture_title_movie.sh [-TitleMovieRes=960x540] [-TitleMovieSequences=intro,loop]
# Log: Saved/TitleMovie/capture_title_movie.log
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
ENGINE=$(powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$ROOT/Tools/Verification/FindEngine.ps1")") || exit 1
ENGINE=$(cygpath -u "$(printf '%s' "$ENGINE" | tr -d '\r')")
mkdir -p "$ROOT/Saved/TitleMovie"
LOG=$ROOT/Saved/TitleMovie/capture_title_movie.log
# GameModeをGameModeBaseに差し替えて開く。L_TitleのGameMode（BP_GM_Title）のままだと、タイトル画面の進行がSequenceの再生とカメラのフェードを動かしてしまう。
MSYS_NO_PATHCONV=1 timeout 2400 "$ENGINE/Engine/Binaries/Win64/UnrealEditor.exe" "$(cygpath -m "$ROOT/REBoarGetch.uproject")" "/Game/REBoarGetch/Levels/Title/L_Title?game=/Script/Engine.GameModeBase" \
    -game -benchmark -fps=30 -unattended -nosplash -RenderOffscreen -Windowed -ResX=960 -ResY=540 -NoSound \
    "-ExecCmds=py $(cygpath -m "$HERE/capture_title_movie.py") $*" -abslog="$(cygpath -m "$LOG")" > /dev/null 2>&1
echo "exit $?"
grep -h "\[TitleMovie\]" "$LOG" | sed 's/^.*\[TitleMovie\]/[TitleMovie]/'
