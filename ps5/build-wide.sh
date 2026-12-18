#!/usr/bin/env bash
# Build the native PS5 Super Mario World title.
# Runs inside rush2-ps5-build (Linux):  bash ps5/build-ps5.sh
set -euo pipefail
workspace=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
port="$workspace/ps5"
root="$workspace/wide"
: "${RADV_ROOT:=/opt/ps5/PS5_Vulkan}"
: "${PACBREW:=/opt/pacbrew/user/homebrew}"
sdk="$RADV_ROOT/.deps/native/ps5-payload-sdk"
export RADV_ROOT PACBREW PS5_PAYLOAD_SDK="$sdk"
TITLE_ID=$(sed -n 's/.*"titleId"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' "$port/sce_sys/param.json" | head -1)
VERSION=$(tr -d '[:space:]' < "$port/version.txt")
out="$workspace/build-wide"
obj="$out/obj"
mkdir -p "$obj" "$workspace/dist-wide/$TITLE_ID"
CC="$sdk/bin/prospero-clang"
CFLAGS=(-O2 -fno-strict-aliasing -fwrapv -fno-omit-frame-pointer -Wno-error
        -DSYSTEM_VOLUME_MIXER_AVAILABLE=0
        -DSMW_VERSION="\"$VERSION\"" -DCURL_STATICLIB
        -Dpthread_create=ps5_pthread_create -Dfflush=ps5_fflush
        -I"$root" -I"$root/src" -I"$root/../ps5" -I"$PACBREW/include" -I"$PACBREW/include/SDL2"
        -I"$RADV_ROOT/.deps/native/radv-release/include")
stamp="$out/cflags.txt"
current_flags="$(printf '%s\n' "${CFLAGS[@]}")"
if [ ! -f "$stamp" ] || [ "$(cat "$stamp")" != "$current_flags" ]; then
  rm -f "$obj"/*.o
  printf '%s\n' "${CFLAGS[@]}" > "$stamp"
fi
echo "== compiling"
srcs=$(ls "$root"/src/*.c "$root"/src/snes/*.c "$root"/smb1/*.c "$root"/smbll/*.c | grep -v -e '/src/opengl.c$' -e '/src/glsl_shader.c$')
srcs="$srcs $port/ps5-posix.c $port/ps5-libc.c $port/ps5_support.c $port/vk_present.c $port/ps5-vk.c"
srcs="$srcs $port/rom_extract.c $port/rom_asset_recipe.c"
srcs="$srcs $port/ps5_update.c $port/ps5_update_sig.c"
objs=()
for src in $srcs; do
  rel=${src#"$root"/}
  o="$obj/$(echo "$rel" | tr / _).o"
  objs+=("$o")
  if [ ! -f "$o" ] || [ "$src" -nt "$o" ]; then
    extra=()
    case "$(basename "$src")" in
      ps5-vk.c|vk_present.c) extra=(-include "$port/ps5-vk.h") ;;
    esac
    "$CC" -c "${CFLAGS[@]}" "${extra[@]}" "$src" -o "$o" || { echo "compile failed: $rel"; exit 1; }
  fi
done
echo "== linking ($((${#objs[@]})) objects)"
export PS5_LINK_WORK="$out/ps5-link"
if ! bash "$port/link-smw.sh" "$out/smw" "${objs[@]}" \
      "$PACBREW/lib/libSDL2.a" "$PACBREW/lib/libiconv.a" \
      "$PACBREW/lib/libcurl.a" "$PACBREW/lib/libminizip.a" "$PACBREW/lib/libpsl.a" \
      "$PACBREW/lib/libssl.a" "$PACBREW/lib/libcrypto.a" "$PACBREW/lib/libzstd.a" \
      > "$out/link.log" 2>&1; then
  tail -40 "$out/link.log"; exit 1
fi
cat "$out/link.log"

echo "== signing"
tool="$RADV_ROOT/build/host/ps5-native-tool"
stubs="$out/ps5-link/stubs"
"$tool" link --in "$out/smw" --out "$out/eboot.elf" --stub-dir "$sdk/target/lib" \
    --stub "$stubs/libSceAgc.so" --stub "$stubs/libSceAgcDriver.so" \
    --module-sdk 0x02000009 --companion-sdk 0x08050001 --file-name eboot.elf
"$tool" self --sign --in "$out/eboot.elf" --out "$out/eboot.bin" --magic 0x1D3D154F

echo "== packaging $TITLE_ID"
d="$workspace/dist-wide/$TITLE_ID"
mkdir -p "$d/sce_sys" "$d/sce_module"
cp -f "$out/eboot.bin" "$d/eboot.bin"
cp -f "$port/sce_sys/param.json" "$d/sce_sys/param.json"
cp -f "$RADV_ROOT/runtime/libc.prx" "$d/sce_module/libc.prx"
cp -f "$port/smw-wide.ini" "$d/smw.ini"
[ -f "$port/sce_sys/icon0.png" ] && cp -f "$port/sce_sys/icon0.png" "$d/sce_sys/icon0.png"
[ -f "$root/smw_assets.dat" ] && cp -f "$root/smw_assets.dat" "$d/smw_assets.dat"
[ -f "$port/README-PS5-wide.txt" ] && cp -f "$port/README-PS5-wide.txt" "$d/README.txt"
mkdir -p "$d/rom"
[ -f "$port/rom/README.txt" ] && cp -f "$port/rom/README.txt" "$d/rom/README.txt"
mkdir -p "$d/licenses"
cp -f "$workspace/LICENSE" "$d/licenses/LICENSE-project-MIT.txt"
cp -f "$workspace/THIRD_PARTY_NOTICES.md" "$d/licenses/THIRD_PARTY_NOTICES.md"
cp -f "$port"/LICENSES/* "$d/licenses/" 2>/dev/null || true
[ -f "$root/LICENSE.txt" ] && cp -f "$root/LICENSE.txt" "$d/licenses/GAME-LICENSE.txt"
[ -f "$root/THIRD_PARTY_NOTICES.md" ] && cp -f "$root/THIRD_PARTY_NOTICES.md" "$d/licenses/GAME-THIRD-PARTY_NOTICES.md"
[ -f "$PACBREW/etc/ca-bundle.crt" ] || { echo "missing CA bundle in PacBrew" >&2; exit 1; }
cp -f "$PACBREW/etc/ca-bundle.crt" "$d/cacert.pem"

echo "dist: $d"
ls -la "$d"
