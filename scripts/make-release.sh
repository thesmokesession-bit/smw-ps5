#!/usr/bin/env bash
# Build a GitHub-release zip of a title folder without the user's game data.
#
#   scripts/make-release.sh [title-folder] [output-dir]
# Defaults: dist-wide/PPSA99451 and releases/
#
# The zip contains the signed title, config, home-screen icon, README, licences
# and an extract/ folder with the matching Python asset extractor. It never
# contains smw_assets.dat, the ROM, saves, logs or screenshots: every user
# makes smw_assets.dat from their own ROM with the instructions in README.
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
# Add the asset extractor (source only, never a ROM) at the zip root.
if [ "$label" = "4x3" ]; then extractor="$root/smw/assets"; else extractor="$root/wide/assets"; fi
[ -d "$extractor" ] || { echo "no extractor folder at $extractor" >&2; exit 1; }
tmp=$(mktemp -d)
cp -R "$extractor" "$tmp/extract"
find "$tmp/extract" -type d -name __pycache__ -prune -exec rm -rf {} + 2>/dev/null || true
find "$tmp/extract" -type f -name '*.pyc' -delete 2>/dev/null || true
( cd "$tmp" && zip -q -r "$out" extract )
rm -rf "$tmp"
# Refuse to publish a zip that picked up game data.
if unzip -Z1 "$out" | grep -Eq '(^|/)(smw_assets\.dat|.*\.(sfc|smc|srm|sav))$|(^|/)saves/'; then
    echo "refusing: $out contains game data" >&2
    rm -f "$out"
    exit 1
fi
if command -v sha256sum >/dev/null 2>&1; then sum=$(sha256sum "$out" | awk '{print $1}'); else sum=$(shasum -a 256 "$out" | awk '{print $1}'); fi
echo "$sum  $out"
