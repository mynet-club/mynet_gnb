#!/bin/sh
# Inspect the final target binary, including stripped and cross-built drivers.
set -eu
export LC_ALL=C
[ "$#" -eq 1 ] && [ -f "$1" ] && [ ! -L "$1" ] || {
    echo "expected a regular GNB binary" >&2
    exit 1
}
for marker in '#fl1p:' '#fl1end:' 'friend-lan.ready' 'friend-lan.lease'; do
    grep -aFq "$marker" "$1" || {
        echo "GNB missing friend LAN capability: $marker" >&2
        exit 1
    }
done
