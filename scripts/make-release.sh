#!/usr/bin/env bash
# Build a GitHub-release zip of a title folder without the user's game data.
#
#   scripts/make-release.sh [title-folder] [output-dir]
# Defaults: dist-wide/PPSA99451 and releases/
#
# The zip contains the signed title folder, config, home-screen icon, README,
# rom/README.txt and licences. It never contains smw_assets.dat, a ROM, saves,
# logs or screenshots: the title builds smw_assets.dat on the console from the
# ROM the user puts in its rom/ folder (wide build), or the user follows the
# manual extraction instructions for the 4:3 fallback.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
title=${1:-"$root/dist-wide/PPSA99451"}
outdir=${2:-"$root/releases"}
title=$(cd -- "$title" 2>/dev/null && pwd) || { echo "no title folder: ${1:-$title}" >&2; exit 1; }
[ -f "$title/eboot.bin" ] || { echo "no eboot.bin in $title (build first)" >&2; exit 1; }
[ -f "$title/smw.ini" ] || { echo "no smw.ini in $title" >&2; exit 1; }
[ -f "$title/README.txt" ] || { echo "no README.txt in $title" >&2; exit 1; }
[ -d "$title/licenses" ] || { echo "no licenses/ in $title (rebuild with the current build script)" >&2; exit 1; }
mkdir -p "$outdir"
outdir=$(cd -- "$outdir" && pwd)
ver=$(git -C "$root" rev-parse --short HEAD 2>/dev/null || echo dev)
aspect=$(sed -n 's/^[[:space:]]*ExtendedAspectRatio[[:space:]]*=[[:space:]]*\([0-9]*\).*/\1/p' "$title/smw.ini" | head -1)
if [ "${aspect:-0}" = "0" ]; then label=4x3; else label=wide; fi
out="$outdir/smw-ps5-$label-$ver.zip"
rm -f "$out"
title_name=$(basename -- "$title")
# Keep the title as a PPSA99451/ folder at the zip root (the folder users copy
# to /data/homebrew), and exclude anything that came from the user's ROM.
( cd "$(dirname -- "$title")" && zip -q -r "$out" "$title_name" \
    -x "$title_name/smw_assets.dat" "$title_name/smw_assets.bps" "$title_name/*.sfc" \
       "$title_name/*.smc" "$title_name/*.srm" "$title_name/*.sav" "$title_name/saves/*" "$title_name/*.log" )
# Refuse to publish a zip that picked up game data.
if unzip -Z1 "$out" | grep -Eq '(^|/)(smw_assets\.dat|.*\.(sfc|smc|srm|sav))$|(^|/)saves/'; then
    echo "refusing: $out contains game data" >&2
    rm -f "$out"
    exit 1
fi
if command -v sha256sum >/dev/null 2>&1; then sum=$(sha256sum "$out" | awk '{print $1}'); else sum=$(shasum -a 256 "$out" | awk '{print $1}'); fi
echo "$sum  $out"
