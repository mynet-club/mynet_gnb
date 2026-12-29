"""Linux process suspension, expired grants, 145-second window, and SLIENCE."""
import argparse
import collections
import signal
import tempfile
import time
from pathlib import Path
from probe_linux import capture, frames, setup, start
from probe_transition import lease


def run(root, resume_only=False):
    bases = (28000, 29000)
    children = []
    sleepers = []
    pushed = {}
    counts = {b: collections.Counter() for b in bases}
    try:
        for b in bases:
            group = root / str(b)
            setup(group, b, b == 29000, 3)
            # Node 4 has the restricted agent projection and no Probe marker.
            # Its static ordinary peer must be ignored, FWD must still be pinged.
            (group / '4' / 'address.conf').write_text(
                f'i|1|127.0.0.1|{b+1}\nn|2|127.0.0.1|{b+2}\n'
                f'f|3|127.0.0.1|{b+3}\ns|4|0.0.0.0|0\n')
            with (group / '4' / 'node.conf').open('a') as f:
                f.write(f'port-detect 0,{b+4},{b+4}\n')
            lease(group / 'policy', True)
            children.append(start(group, 1, group / 'policy'))
        time.sleep(1)
        with capture() as sock:
            for n in (2, 3, 4):
                for b in bases:
                    group = root / str(b)
                    lease(group / 'policy', True)
                    p = start(group, n, group / 'policy' if n != 4 else None)
                    children.append(p)
                    if n == 3:
                        sleepers.append(p)
                time.sleep(.5)
            for phase, duration in [('connect', 6), ('suspend', 12), ('expired', 1 if resume_only else 140), ('resume', 48)]:
                if phase == 'suspend':
                    for p in sleepers:
                        p.send_signal(signal.SIGSTOP)
                if phase == 'expired':
                    for p in sleepers:
                        p.send_signal(signal.SIGCONT)
                end = time.monotonic() + duration
                while time.monotonic() < end:
                    if phase in ('connect','resume'):
                        for b in bases:
                            lease(root / str(b) / 'policy', True)
                    for src,dst,kind,sub in frames(sock,min(end,time.monotonic()+1)):
                        for b in bases:
                            if src not in range(b+1,b+5):
                                continue
                            c = counts[b]
                            if src == b+4 and kind == 9 and sub == 1:
                                c['ordinary' if dst == b+2 else 'forward' if dst == b+3 else 'other'] += 1
                            if kind == 8 and sub == 4 and dst in (b+2,b+3):
                                assert phase in ('connect','resume'), (phase,src,dst)
                                if phase == 'connect':
                                    pushed[b] = time.monotonic()
                            if {src,dst} == {b+2,b+3}:
                                if kind == 9 and sub == 2:
                                    c[phase,'pong'] += 1
                                if kind == 8 and sub == 5:
                                    c[phase,'detect'] += 1
                                    assert phase in ('connect','resume'), (phase,src,dst)
                            if phase in ('suspend','expired') and b in pushed and src in (b+2,b+3):
                                c['first145' if time.monotonic()-pushed[b]<=145 else 'after145']+=1
                print(phase,counts,flush=True)
                assert all(p.poll() is None for p in children)
                if phase == 'connect':
                    assert len(pushed)==2
                    for c in counts.values():
                        assert c['connect','detect'] and c['forward'] and not c['ordinary']
            for c in counts.values():
                assert c['resume','pong'] and not c['ordinary']
                if not resume_only:
                    assert c['first145'] and c['after145']
    finally:
        for p in children:
            p.kill()
            p.wait()


if __name__=='__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--resume-only', action='store_true')
    with tempfile.TemporaryDirectory() as d:
        run(Path(d), parser.parse_args().resume_only)
