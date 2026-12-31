#!/bin/sh
set -eu
dir=$(mktemp -d)
trap 'rm -f "$dir/gnb" "$dir/gnb.exe" "$dir/link"; rmdir "$dir"' EXIT
gate=$(dirname "$0")/../scripts/check-friend-lan.sh
markers='#fl1p: #fl1end: friend-lan.ready friend-lan.lease'
for name in gnb gnb.exe; do
    file="$dir/$name"
    for missing in $markers; do
        printf '\177ELF\000' > "$file"
        for marker in $markers; do
            [ "$marker" = "$missing" ] || printf '%s\000' "$marker" >> "$file"
        done
        if sh "$gate" "$file" 2>/dev/null; then exit 1; fi
    done
    for marker in $markers; do printf '%s\000' "$marker"; done > "$file"
    sh "$gate" "$file"
done
ln -s "$file" "$dir/link"
if sh "$gate" "$dir/link" 2>/dev/null; then exit 1; fi
echo "PASS friend LAN packaging gate"
