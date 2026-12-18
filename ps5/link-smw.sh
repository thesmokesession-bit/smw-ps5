#!/usr/bin/env bash
# Link the PS5 Super Mario World title (C objects + static SDL2) with the
# PS5_Vulkan/RADV title link recipe.  Adapted from the Crimson Skies PS5 link
# script (link-vk.sh), which was itself adapted from jsrf-ps5/PS5_Burnout3.
set -euo pipefail
: "${RADV_ROOT:?set RADV_ROOT to the PS5_Vulkan checkout}"
: "${PACBREW:?set PACBREW to the PacBrew sysroot (user/homebrew)}"
out=$1; shift
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
root=$RADV_ROOT
sdk_root="$root/.deps/native/ps5-payload-sdk"
archive="$root/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a"
native="$root/tooling/native"
work="${PS5_LINK_WORK:-$(dirname "$out")/ps5-link}"
mkdir -p "$work/obj" "$work/stubs"
cc() { PS5_PAYLOAD_SDK="$sdk_root" sh "$root/tooling/prospero-clang18" "$@"; }

cc -std=c++20 -O2 -fno-exceptions -fno-rtti -c "$native/app_crt.cpp" -o "$work/obj/app_crt.o"
cc -std=c++20 -O2 -fno-exceptions -fno-rtti -c "$native/app_cpp_runtime.cpp" -o "$work/obj/app_cpp_runtime.o"

stub() {
    cc -std=c11 -O2 -fPIC -c "$root/$2" -o "$work/obj/$1_stub.o"
    "$sdk_root/bin/prospero-lld" --shared -soname "$1.prx" -o "$work/stubs/$1.so" "$work/obj/$1_stub.o"
}
stub libSceAgc vendor/ps5/sdk/stubs/agc_canary_link_stub.c
stub libSceAgcDriver vendor/ps5/sdk/stubs/agc_driver_canary_link_stub.c

# shellcheck source=/dev/null
source "$root/tools/radv-link.sh"
radv_link_recipe "$root" "$sdk_root" "$archive" || exit 2

# The updater resolves names through the console's resolver and works around its
# refusal of close-on-exec on a socket (as Frequency's PS5 updater does).
for i in "${!radv_link_flags[@]}"; do
    case ${radv_link_flags[$i]} in
    --defsym=getaddrinfo=*) radv_link_flags[$i]=--defsym=getaddrinfo=smw_ps5_getaddrinfo ;;
    --defsym=freeaddrinfo=*) radv_link_flags[$i]=--defsym=freeaddrinfo=smw_ps5_freeaddrinfo ;;
    esac
done

wraps=(--wrap=getenv --wrap=setenv --wrap=putenv --wrap=unsetenv
       --wrap=getcwd --wrap=chdir --wrap=access --wrap=realpath --wrap=readlink
       --wrap=pathconf --wrap=system --wrap=opendir --wrap=readdir --wrap=closedir
       --wrap=sceKernelDebugOutText --wrap=_Exit --wrap=abort --wrap=__assert
       --wrap=open --wrap=_open --wrap=ioctl --wrap=lstat --wrap=memfd_create
       --wrap=clock_gettime --wrap=fcntl)

"$sdk_root/bin/prospero-lld" "${radv_linker_script[@]}" --eh-frame-hdr \
    "${radv_link_flags[@]}" "${wraps[@]}" \
    --version-script "$here/ps5-symbols.map" --exclude-libs=ALL -e _start -o "$out" \
    "$work/obj/app_crt.o" "$work/obj/app_cpp_runtime.o" \
    "$here/ps5-vk-extra.ld" --start-group "$@" --end-group \
    "$work/stubs/libSceAgc.so" "$work/stubs/libSceAgcDriver.so" \
    "${radv_link_inputs[@]}" \
    --as-needed "$sdk_root"/target/lib/*.so

# Null-import check (same as the Crimson Skies script): refuse to sign an ELF
# that imports a symbol no module a title loads defines.
if [[ -x $sdk_root/bin/llvm-nm ]]; then
    null_imports=$(comm -23 \
        <("$sdk_root/bin/llvm-nm" -D --undefined-only "$out" |
            awk '$1 == "U" { sub(/@.*/, "", $2); print $2 }' | sort -u) \
        <(for library in "$sdk_root"/target/lib/*.so "$work/stubs/libSceAgc.so" "$work/stubs/libSceAgcDriver.so"; do
            name=${library##*/}
            [ "$name" = libkernel_sys.so ] && continue
            [ "$name" = libScePosixForWebKit.so ] && continue
            "$sdk_root/bin/llvm-nm" -D --defined-only "$library" 2>/dev/null | awk '{ print $NF }'
        done | sort -u) || true)
    if [[ -n ${null_imports:-} ]]; then
        echo "link-smw.sh: imports no module a title loads exports (null at run time): ${null_imports//$'\n'/ }" >&2
        exit 3
    fi
else
    echo "link-smw.sh: no llvm-nm; null-import check skipped"
fi

echo "link-smw.sh: $out ($(wc -c < "$out" | tr -d ' ') bytes)"
