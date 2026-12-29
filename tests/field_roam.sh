#!/bin/bash
set -euo pipefail
root=$(cd "$1" && pwd)
test_method=${3:-testSwitch}
case "$test_method" in testSwitch|testPathState|testHostSwitch) ;; *) echo "unsupported test method" >&2; exit 2 ;; esac
ios="$root/mynet_ios"
g="$root/mynet_gnb_integration"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/Tests"
cp tests/field_ios_rebind.c tests/field_roam.swift "$tmp/Tests/"
cp "$ios/dist/ios-arm64/libgnb_ios.a" "$tmp/"
cd "$tmp"
echo 'int runRebind(const char *dir, int (*change)(int));' >Tests/Bridge.h
sed -e 's/club.mynet.roamdebug/club.mynet.fieldtest1701/' -e '/^schemes:/,$d' "$ios/tests/roam-ui/project.yml" >project.yml
grep -q 'PRODUCT_BUNDLE_IDENTIFIER: club.mynet.fieldtest1701$' project.yml
cat >>project.yml <<EOF2
        SWIFT_OBJC_BRIDGING_HEADER: Tests/Bridge.h
        HEADER_SEARCH_PATHS: "$g/src $g/libs $g/mynet/integration $g/mynet/proxy $g/mynet/utc $g/mynet/probe $ios/native $root/mynet_utc/include"
        OTHER_CFLAGS: "-DGNB_IOS_BUILD=1 -UNDEBUG"
        OTHER_LDFLAGS: "-Wl,-dead_strip $tmp/libgnb_ios.a"
EOF2
sed -n '/^schemes:/,$p' "$ios/tests/roam-ui/project.yml" >>project.yml
xcodegen generate
xcodebuild -scheme Roam -derivedDataPath ./build -destination "platform=iOS,id=${2:?}" -destination-timeout 20 -collect-test-diagnostics never -parallel-testing-enabled NO -only-testing:"RoamUITests/FieldRoam/$test_method" test
