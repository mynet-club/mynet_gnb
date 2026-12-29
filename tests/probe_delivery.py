"""Called only by TestProbeHeartbeatDelivery in a disposable Linux network."""
import collections
import sys
import time
from pathlib import Path
from probe_linux import setup, start, capture, frames

def run(root):
    procs = []
    stats = {}
    try:
        for base in (26000, 27000):
            group = root / str(base)
            setup(group, base, base == 27000, 3)
            for node in ('2', '3'):
                for name in ('probe.enabled', 'probe.policy'):
                    (group/node/name).symlink_to(root/node/name)
            # A third, online peer with no direct grant and a stale static address.
            (group/'4'/'probe.enabled').touch()
            with (group/'2'/'address.conf').open('a') as f:
                f.write(f'n|4|127.0.0.1|{base+100}\n')
            procs.append(start(group, 1, root/'index.policy'))
            stats[base] = collections.Counter()
        time.sleep(1)
        with capture() as s:
            for n in (4, 2, 3):
                for base in stats:
                    procs.append(start(root/str(base), n, None))
                time.sleep(.6)
            for src, dst, kind, sub in frames(s, time.monotonic()+46):
                for base, counts in stats.items():
                    if src not in range(base+1, base+5):
                        continue
                    if src==base+4 and (kind,sub)==(8,1):
                        counts['isolated_post']+=1
                    if dst in (base+100,base+4) and src!=base+1:
                        counts['stale']+=1
                        print('stale frame', src,dst,kind,sub,flush=True)
                    if src==base+4 and (kind,sub) in ((8,3),(8,5)):
                        counts['leak']+=1
                    if src==base+1 and (kind,sub)==(8,4):
                        counts['push']+=1
                        assert dst in (base+2,base+3)
                    if {src,dst}=={base+2,base+3} and (kind,sub)==(9,2):
                        counts['pong']+=1
            print(stats,flush=True)
            assert all(p.poll() is None for p in procs)
            for c in stats.values():
                assert c['isolated_post'] and c['push']>=2 and c['pong'] and not c['leak'] and not c['stale']
    finally:
        for proc in procs:
            proc.kill()
            proc.wait()

if __name__=='__main__':
    run(Path(sys.argv[1]))
