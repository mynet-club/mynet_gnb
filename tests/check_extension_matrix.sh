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
for pair in 00 10 01 11; do
    set -- "WITH_PROXY=${pair%?}" "WITH_UTC=${pair#?}"
    if [ "$pair" = 11 ]; then set --; fi
    # A disabled extension must not pull any implementation into the link.
    make -j4 -f "Makefile.$platform" -f tests/extension_matrix.mk "$@" gnb matrix_probe >build.log 2>&1 ||
        { tail -30 build.log >&2; exit 1; }
    link=$(grep ' -o gnb ' build.log)
    case "$pair:$link" in
        0?:*mynet/proxy/*|?0:*mynet/utc/*) echo "Unexpected extension in link" >&2; exit 1 ;;
    esac
    expected='Features:'
    if [ "${pair%?}" = 1 ]; then expected="$expected proxy"; fi
    if [ "${pair#?}" = 1 ]; then expected="$expected utc-conf utc-conf-v1 utc-state-dir-v1"; fi
    ./gnb --version | grep -Fx "$expected"
    mkdir "$pair"
    printf 'role client\nproxy on\n[default]\nexit 1001 w=10\n' >"$pair/proxy.conf"
    (cd "$pair" && ../matrix_probe) 2>probe.log || { cat probe.log >&2; exit 1; }
    echo "PASS Proxy=${pair%?} UTC=${pair#?}"
done
