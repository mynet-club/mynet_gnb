#!/bin/sh
# Run on the NDK build host against a local copy of the JNI project.
set -eu
cd "$(dirname "$0")/.."
cpp=${ANDROID_CPP:-../mynet_android/gnb_android/app/src/main/cpp}
ndk=${NDK_HOME:?set NDK_HOME to the Android NDK directory}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
for probe in 0 1; do
for pair in 00 10 01 11; do
    cmake -S "$cpp" -B "$work" -G Ninja -DMYNET_GNB_ROOT="$PWD" \
        -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
        -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 \
        -DWITH_PROBE="$probe" -DWITH_PROXY="${pair%?}" -DWITH_UTC="${pair#?}"
    for module in proxy utc probe; do
        case "$module" in probe) expected=$probe ;; proxy) expected=${pair%?} ;; utc) expected=${pair#?} ;; esac
        found=0
        if grep -q "mynet/$module/.*[.]c" "$work/compile_commands.json"; then found=1; fi
        [ "$found" = "$expected" ] || { echo "Unexpected $module source selection" >&2; exit 1; }
    done
    cmake --build "$work" --target gnb -j6
    so="$work/libgnb.so"
    readelf -h "$so" | grep -q AArch64
    readelf -lW "$so" >"$work/segments"
    awk '$1=="LOAD" { n++; if ($NF!="0x4000") exit 1 } END { if (!n) exit 1 }' "$work/segments"
    readelf --dyn-syms -W "$so" >"$work/symbols"
    for entry in nativeStart nativeStop nativeIsRunning; do
        grep -q " Java_club_mynet_gnb_GnbNative_${entry}$" "$work/symbols"
    done
    if grep -E ' UND +gnb_' "$work/symbols"; then exit 1; fi
    echo "PASS Android JNI arm64-v8a 16KB Probe=$probe Proxy=${pair%?} UTC=${pair#?}"
done
done
