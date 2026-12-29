"""Run with an iOS-feature Linux test binary in a fresh unshare -n namespace."""
from pathlib import Path
import socket
import subprocess
import tempfile
import time
from probe_linux import capture, frames, setup, start

def command(line):
    subprocess.run(line.split(), check=True)

def check(root):
    setup(root, 31000, True, 2)
    policy = f'probe-v2 {int(time.time())+35} 1\n2 3 100\n'
    for n in ('1', '2', '3'):
        (root/n/'probe.enabled').write_text('probe-v1\n')
        (root/n/'probe.policy').write_text(policy)
    # Blackhole only direct packets. Both peers still receive signed PUSH.
    command('tc qdisc add dev lo root handle 1: prio')
    command('tc qdisc add dev lo parent 1:3 handle 30: netem loss 100%')
    for src, dst in ((31002,31003),(31003,31002)):
        command('tc filter add dev lo protocol ip parent 1: prio 1 u32 '
                f'match ip protocol 17 0xff match ip sport {src} 0xffff '
                f'match ip dport {dst} 0xffff flowid 1:3')
    children = [start(root,1,root/'1/probe.policy')]
    try:
        time.sleep(1)
        # Explicit leases omit NAT sampling. Loopback otherwise looks like hairpin NAT.
        children.append(start(root,2,root/'2/probe.policy'))
        time.sleep(.7)
        children.append(start(root,3,root/'3/probe.policy'))
        time.sleep(4.5)
        with capture() as sock:
            command('tc qdisc del dev lo root')
            seen = []
            for a,b,k,sub in frames(sock,time.monotonic()+9):
                if {a,b} == {31002,31003} and k==9:
                    seen.append((a,sub))
            print('post-loss node frames',seen,flush=True)
            assert (31002,1) in seen and (31003,2) in seen
    finally:
        for p in children:
            p.terminate()
            p.wait(timeout=6)

if __name__=='__main__':
    assert {name for _, name in socket.if_nameindex()} == {'lo'}
    command('ip link set lo up')
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(tmp))
