#!/bin/bash
# Compile the real iOS bridge in a disposable workspace. No product checkout changes.
set -euo pipefail
cd "$(dirname "$0")/.."
ios=${IOS_ROOT:-../mynet_ios}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work"/{scripts,third_party}
ln -s "$PWD" "$work/third_party/opengnb"
cp -R "$ios/native" "$work/"
# The current host uses the legacy single-file proxy and Apple driver selection.
# Keep these build-only substitutions visible until the host migrates.
sed -e '/^CFLAGS_COMMON=(/a\
  -I"${GNB_DIR}/mynet/integration" -I"${GNB_DIR}/mynet/proxy" -I"${GNB_DIR}/mynet/utc"\
  -Dgnb_tun_drv_darwin=gnb_tun_drv_ios
' -e '/src\/gnb_proxy.c/d' -e '/^OBJS=()/i\
while read -r file; do SOURCES+=("${GNB_DIR}/$file"); done < "${GNB_DIR}/mynet/extensions.list"
' "$ios/scripts/build_gnb_ios.sh" > "$work/scripts/build_gnb_ios.sh"
flags=(-DGNB_IOS_BUILD=1 -DNO_GZIP=1 -Isrc -Ilibs -Ilibs/zlib -Imynet/integration -Imynet/proxy -Imynet/utc -I"$ios/native")
for mode in host iphoneos iphonesimulator; do
    bash "$work/scripts/build_gnb_ios.sh" "$mode"
    case "$mode" in
        host) dir=host-check; target=(-arch "$(uname -m)") ;;
        iphoneos) dir=ios-arm64; target=(-target arm64-apple-ios15.0 -isysroot "$(xcrun --sdk iphoneos --show-sdk-path)") ;;
        iphonesimulator) dir=ios-sim-${SIM_ARCH:-$(uname -m)}
            target=(-target "${SIM_ARCH:-$(uname -m)}-apple-ios15.0-simulator" -isysroot "$(xcrun --sdk iphonesimulator --show-sdk-path)") ;;
    esac
    lib="$work/dist/$dir/libgnb_ios.a"
    clang "${target[@]}" -I"$ios/native" tests/test_ios_host.c -Wl,-force_load,"$lib" -o "$work/$mode"
    if [ "$mode" = host ]; then "$work/host"; fi
    echo "PASS iOS bridge link $mode"
done
clang "${flags[@]}" "$ios/tests/tun_dns.c" -o "$work/dns"
"$work/dns"
clang "${flags[@]}" "$ios/tests/index_stop.c" "$ios/native/gnb_ios_bridge.c" -Wl,-dead_strip -o "$work/index"
"$work/index"
bash "$ios/tests/packet_flow.sh"
