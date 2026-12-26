#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
case $(uname -s) in
    Darwin) platform=Darwin ;;
    Linux) platform=linux ;;
    *) echo "Requires Darwin or Linux" >&2; exit 1 ;;
esac
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir "$work/tests"
cp -R src libs mynet Makefile.inc "Makefile.$platform" "$work/"
cp tests/extension_matrix.mk tests/test_extension_matrix.c "$work/tests/"
cd "$work"
find src libs mynet -name '*.o' -delete

# Toggle both ways without cleaning. Last build checks product defaults.
for probe in 0 1; do
for pair in 00 10 01 11; do
    set -- "WITH_PROBE=$probe" "WITH_PROXY=${pair%?}" "WITH_UTC=${pair#?}"
    if [ "$pair$probe" = 111 ]; then set --; fi
    # A disabled extension must not pull any implementation into the link.
    make -j4 -f "Makefile.$platform" -f tests/extension_matrix.mk "$@" gnb matrix_probe >build.log 2>&1 ||
        { tail -30 build.log >&2; exit 1; }
    link=$(grep ' -o gnb ' build.log)
    case "$pair:$link" in
        0?:*mynet/proxy/*|?0:*mynet/utc/*) echo "Unexpected extension in link" >&2; exit 1 ;;
    esac
    if [ "$probe" = 0 ]; then
        case "$link" in *mynet/probe/*) echo "Unexpected Probe in link" >&2; exit 1 ;; esac
    fi
    expected='Features:'
    if [ "$probe" = 1 ]; then expected="$expected probe-v1 probe-v2"; fi
    if [ "${pair%?}" = 1 ]; then expected="$expected proxy"; fi
    if [ "${pair#?}" = 1 ]; then expected="$expected utc-conf utc-conf-v1 utc-state-dir-v1"; fi
    ./gnb --version | grep -Fx "$expected"
    mkdir "$pair$probe"
    printf 'role client\nproxy on\n[default]\nexit 1001 w=10\n' >"$pair$probe/proxy.conf"
    (cd "$pair$probe" && ../matrix_probe) 2>probe.log || { cat probe.log >&2; exit 1; }
    echo "PASS Probe=$probe Proxy=${pair%?} UTC=${pair#?}"
done
done
