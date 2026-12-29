#!/bin/bash
set -u
BUILD_ROOT=${FIELD_ROUNDS_BUILD:-build/p1}
OUT_ROOT=${FIELD_ROUNDS_OUT:-build/field/rounds}
FIRST=${FIELD_ROUNDS_FIRST:-1}
ROUNDS=${FIELD_ROUNDS_COUNT:-100}
IMAGE=${FIELD_ROUNDS_IMAGE:-p1-1701:local}
if [[ ! "$FIRST" =~ ^[1-9][0-9]*$ || ! "$ROUNDS" =~ ^[1-9][0-9]*$ ]] || (( FIRST > ROUNDS )); then
  echo "FIELD_ROUNDS_FIRST and FIELD_ROUNDS_COUNT must be positive integers with FIRST <= COUNT" >&2
  exit 2
fi
[[ "$BUILD_ROOT" = /* ]] || BUILD_ROOT="$PWD/$BUILD_ROOT"
[[ "$OUT_ROOT" = /* ]] || OUT_ROOT="$PWD/$OUT_ROOT"
for file in "$BUILD_ROOT/gateway.test" "$BUILD_ROOT/probe_path.py" "$BUILD_ROOT/probe_linux.py" \
            "$BUILD_ROOT/6e119c2/gnb" "$BUILD_ROOT/6e119c2/gnb_crypto" \
            "$BUILD_ROOT/new/gnb" "$BUILD_ROOT/new/gnb_crypto"; do
  if [[ ! -f "$file" ]]; then echo "Missing four-node fixture input: $file" >&2; exit 2; fi
done
docker image inspect "$IMAGE" >/dev/null 2>&1 || { echo "Missing test image: $IMAGE" >&2; exit 2; }
mkdir -p "$OUT_ROOT"
if compgen -G "$OUT_ROOT/*.rc" >/dev/null || compgen -G "$OUT_ROOT/*.log" >/dev/null; then
  echo "Use a fresh four-node output directory" >&2
  exit 1
fi
for lane in 0 1; do
(
sleep $((lane*5))
for ((i=FIRST+lane; i<=ROUNDS; i+=2)); do
  for ver in 6e119c2 new; do
    (
    out="$OUT_ROOT/$ver.$i"
    docker run --rm --network none --cap-add NET_ADMIN --device /dev/net/tun -v "$BUILD_ROOT:/p:ro" -w /tmp "$IMAGE" sh -c "mkdir run && cd run && ln -s /p/$ver/gnb . && ln -s /p/$ver/gnb_crypto . && cp /p/probe_path.py /p/probe_linux.py . && MYNET_TEST_PATH=mixed /p/gateway.test -test.v -test.run '^TestProbePath$' -test.timeout 115s" >"$out.log" 2>&1
    echo $? >"$out.rc"
    ) &
  done
  wait
  if [ "$i" -le 2 ] && ! grep -q '^mixed first' "$OUT_ROOT/6e119c2.$i.log"; then exit 1; fi
done
) &
done
wait
# A completed collection is not a passing regression run.
for ver in 6e119c2 new; do
  for ((i=FIRST; i<=ROUNDS; i++));do
    out="$OUT_ROOT/$ver.$i"
    grep -qx 0 "$out.rc" && grep -Eq '^=== RUN[[:space:]]+TestProbePath$' "$out.log" && \
      grep -Eq '^--- PASS:[[:space:]]+TestProbePath([[:space:]]+\([0-9.]+s\))?$' "$out.log" && \
      grep -qx PASS "$out.log" || exit 1
  done
done
