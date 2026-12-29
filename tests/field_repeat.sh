#!/bin/bash
set -eu
mkdir -p build/field/repeat
for i in 1 2 3 4; do
  pids=()
  for v in 19201a4 584f147 6e119c2 new; do
    d=build/p1/$v
    case $v in 19201a4|584f147) d=build/field/$v;; esac
    out=build/field/repeat/$v.$i
    test ! -e "$out.log"
    orb -m ubuntu -u root unshare -n python3 -Bu tests/field_soak.py ../mynet_agent/scripts/test-gnb-nat.py "$d" "$d" "$out" 160 >"$out.log" 2>&1 &
    pids+=("$!")
  done
  for pid in "${pids[@]}";do wait "$pid";done
done
