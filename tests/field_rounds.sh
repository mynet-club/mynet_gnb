#!/bin/bash
set -u
mkdir -p build/field/rounds
if compgen -G "build/field/rounds/*.rc" >/dev/null; then echo "Archive previous rounds first" >&2; exit 1; fi
for lane in 0 1; do
(
sleep $((lane*5))
for ((i=lane+1; i<=100; i+=2)); do
  for ver in 6e119c2 new; do
    (
    out="build/field/rounds/$ver.$i"
    docker run --rm --network none --cap-add NET_ADMIN --device /dev/net/tun -v "$PWD/build/p1:/p:ro" -w /tmp p1-1701:local sh -c "mkdir run && cd run && ln -s /p/$ver/gnb . && ln -s /p/$ver/gnb_crypto . && cp /p/probe_path.py /p/probe_linux.py . && MYNET_TEST_PATH=mixed /p/gateway.test -test.v -test.run '^TestProbePath$' -test.timeout 115s" >"$out.log" 2>&1
    echo $? >"$out.rc"
    ) &
  done
  wait
  if [ "$i" -le 2 ] && ! grep -q '^mixed first' "build/field/rounds/6e119c2.$i.log"; then exit 1; fi
done
) &
done
wait
# A completed collection is not a passing regression run.
for ver in 6e119c2 new; do
  for i in {1..100};do
    out="build/field/rounds/$ver.$i"
    grep -qx 0 "$out.rc" && grep -qx PASS "$out.log" || exit 1
  done
done
