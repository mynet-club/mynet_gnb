#!/bin/sh
# Run from a Linux directory containing gnb and gnb_crypto. Always isolate tc.
set -eu
exec unshare -n python3 - "$(
    cd "$(dirname "$0")" && pwd
)" <<'PY'
import sys, tempfile, time
from pathlib import Path
from subprocess import run
sys.path.insert(0, sys.argv[1])
import probe_auto

def command(line):
    run(line.split(), check=True)

command('ip link set lo up')
command('tc qdisc add dev lo root handle 1: prio')
command('tc qdisc add dev lo parent 1:3 handle 30: netem delay 350ms')
# IPv4 UDP, GNB index POST only. The REQUEST overtakes its own POST.
command('tc filter add dev lo protocol ip parent 1: prio 1 u32 match ip protocol 17 0xff '
        'match ip dport 31001 0xffff match u16 0x0801 0xffff at 30 flowid 1:3')
for marker in ('probe-v1+native', 'probe-v1'):
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        policy = f'probe-v2 {int(time.time())+25} 1\n2 3 101\n'
        (root/'index.policy').write_text(policy)
        for n in ('2','3'):
            d = root/n
            d.mkdir()
            (d/'probe.enabled').write_text(marker+'\n')
            (d/'probe.policy').write_text(policy)
        print(marker, flush=True)
        probe_auto.run(root)
PY
