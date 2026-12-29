#!/bin/bash
# Compile the real iOS bridge in a disposable workspace. No product checkout changes.
set -euo pipefail
cd "$(dirname "$0")/.."
ios=${IOS_ROOT:-../mynet_ios}
sandbox=$(mktemp -d)
work="$sandbox/mynet_ios"
trap 'rm -rf "$sandbox"' EXIT
mkdir -p "$work/scripts" "$sandbox/mynet_agent/shared"
cp -R "$ios/../mynet_agent/shared/mobilegnb" "$sandbox/mynet_agent/shared/"
cp "$ios/scripts/build_gnb_ios.sh" "$work/scripts/"
cp -R "$ios/native" "$work/"
export MYNET_GNB_ROOT="$PWD"
# This standalone bridge test links without the app’s embedded UTC daemon.
export MYNET_EMBED_UTCD=${MYNET_EMBED_UTCD:-0}
flags=(-DGNB_IOS_BUILD=1 -DNO_GZIP=1 -Isrc -Ilibs -Ilibs/zlib -Imynet/integration -Imynet/proxy -Imynet/utc -Imynet/probe -I"$ios/native")
for mode in host iphoneos iphonesimulator; do
    bash "$work/scripts/build_gnb_ios.sh" "$mode"
    case "$mode" in
        host) dir=host-check; target=(-arch "$(uname -m)") ;;
        iphoneos) dir=ios-arm64; target=(-target arm64-apple-ios15.0 -isysroot "$(xcrun --sdk iphoneos --show-sdk-path)") ;;
        iphonesimulator) dir=ios-sim-${SIM_ARCH:-$(uname -m)}
            target=(-target "${SIM_ARCH:-$(uname -m)}-apple-ios15.0-simulator" -isysroot "$(xcrun --sdk iphonesimulator --show-sdk-path)") ;;
    esac
    lib="$work/dist/$dir/libgnb_ios.a"
    nm -g "$lib" > "$work/symbols"
    grep -q ' U _gnb_tun_drv_ios$' "$work/symbols"
    grep -q ' T _gnb_extensions_attach$' "$work/symbols"
    if grep -q '_gnb_tun_drv_darwin$' "$work/symbols"; then exit 1; fi
    clang "${target[@]}" -I"$ios/native" tests/test_ios_host.c -Wl,-force_load,"$lib" -o "$work/$mode"
    if [ "$mode" = host ]; then
        make -f Makefile.Darwin gnb_crypto
        PYTHONPATH=tests python3 -B - "$sandbox/nodes" <<'PYTEST'
from pathlib import Path
import socket, sys
from probe_linux import setup
root = Path(sys.argv[1])
with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
    sock.bind(("0.0.0.0", 0))
    port = sock.getsockname()[1]
setup(root, port - 2, False, 1)
(root / "port").write_text(str(port))
conf = root / "2" / "node.conf"
conf.write_text(conf.read_text().replace("set-tun off", "set-tun on"))
PYTEST
        "$work/host" "$sandbox/nodes/2" "$(cat "$sandbox/nodes/port")"
        echo "PASS iOS TUN failure before worker startup and repeated start"
    fi
    echo "PASS iOS bridge link $mode"
done
clang "${flags[@]}" "$ios/tests/tun_dns.c" -o "$work/dns"
"$work/dns"
clang "${flags[@]}" "$ios/tests/index_stop.c" "$ios/native/gnb_ios_bridge.c" -Wl,-dead_strip -o "$work/index"
"$work/index"
bash "$ios/tests/packet_flow.sh"
