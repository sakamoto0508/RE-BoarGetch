#!/usr/bin/env bash
# 他のプロジェクトの Plugins に置ける配布物を作る（Git Bash、Windows用）。
#   Scripts/BuildDistribution.sh [--engine DIR] <出力先フォルダ（まだ無いもの）>
# BuildPlugin でビルドした後、中間ファイルとデバッグ情報を除き、EnabledByDefault を戻す。
# BuildPlugin は EnabledByDefault を必ず消す。無いと、Blueprint専用プロジェクトのパッケージにプラグインのコードが入らず、起動に失敗する。
set -eu
export MSYS_NO_PATHCONV=1
ENGINE="${UE_ROOT:-C:/Program Files/Epic Games/UE_5.8}"
[ "${1:-}" = --engine ] && { ENGINE="$2"; shift 2; }
OUT="${1:?output folder required}"
[ -e "$OUT" ] && { echo "$OUT already exists." >&2; exit 2; }
mkdir -p "$OUT"; OUT="$(cygpath -m "$(cd "$OUT" && pwd)")"; WORK="$OUT.build"
PLUGIN="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")/RetroRender.uplugin"
"$ENGINE/Engine/Build/BatchFiles/RunUAT.bat" BuildPlugin -Plugin="$PLUGIN" -Package="$WORK" -TargetPlatforms=Win64 -Rocket > "$OUT.log" 2>&1 || { echo "BuildPlugin failed: $OUT.log" >&2; exit 1; }
cp -r "$WORK"/{Binaries,Content,Resources,Scripts,Shaders,Source,README.md,RetroRender.uplugin} "$OUT/"
find "$OUT/Binaries" -name '*.pdb' -delete
sed -i 's/"CanContainContent": true,/"EnabledByDefault": false,\n\t&/' "$OUT/RetroRender.uplugin"
grep -q '"EnabledByDefault": false' "$OUT/RetroRender.uplugin" || { echo "Could not set EnabledByDefault." >&2; exit 1; }
echo "Done: $OUT  (build files: $WORK, log: $OUT.log)"
