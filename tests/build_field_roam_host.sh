#!/bin/bash
set -euo pipefail
if [[ $# -ne 2 ]]; then echo "usage: $0 IOS_SOURCE_EXPORT OUTPUT_DIR" >&2; exit 2; fi
source_export=$(cd "$1" && pwd)
output=$(mkdir -p "$2" && cd "$2" && pwd)
: "${FIELD_ROAM_TEAM:?set FIELD_ROAM_TEAM in the build environment}"
root=$(cd "$(dirname "$0")/.." && pwd)
project="$root/tests/field_roam_host"
cd "$project"
[[ ! -e "$project/FieldRoamHost.xcodeproj" ]] || { echo "remove prior generated FieldRoamHost.xcodeproj first" >&2; exit 1; }
trap 'rm -rf "$project/FieldRoamHost.xcodeproj"' EXIT
FIELD_ROAM_SOURCE="$source_export" xcodegen generate -s project.yml
xcodebuild -project "$project/FieldRoamHost.xcodeproj" -scheme FieldRoamHost -configuration Debug \
  -destination 'generic/platform=iOS' -derivedDataPath "$output/derived" \
  FIELD_ROAM_SOURCE="$source_export" FIELD_ROAM_LIBRARY="$source_export/mynet_ios/dist/ios-arm64/libgnb_ios.a" \
  DEVELOPMENT_TEAM="$FIELD_ROAM_TEAM" CODE_SIGN_STYLE=Automatic build
