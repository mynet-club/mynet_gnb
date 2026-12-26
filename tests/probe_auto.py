"""TestProbeAutoDelivery invokes this fixture with Go-produced leases."""
import sys
import time
from pathlib import Path
from probe_linux import setup, start, capture, frames

def run(root):
    group = root/'auto'
    setup(group, 31000, True, 2)
    for n in ('2','3'):
        for name in ('probe.enabled', 'probe.policy'):
            (group/n/name).symlink_to(root/n/name)
    children = [start(group, 1, root/'index.policy')]
    try:
        time.sleep(1)
        with capture() as sock:
            children.append(start(group, 2, None))
            time.sleep(.7)
            children.append(start(group, 3, None))
            # Drain the queued POST before timing the first PUSH.
            pushes, detects, pongs = [], [], []
            for src,dst,kind,sub in frames(sock,time.monotonic()+9):
                if src==31001 and (kind,sub)==(8,4):
                    pushes.append(time.monotonic())
                if src in (31002,31003) and (kind,sub)==(8,5):
                    assert dst in (31002,31003) and src!=dst
                    detects.append((src,time.monotonic()))
                if {src,dst}=={31002,31003} and (kind,sub)==(9,2):
                    pongs.append(src)
            print('push',len(pushes),'detect',len(detects),'pong',len(pongs),
                  'delay_ms', [int((t-pushes[0])*1000) for _,t in detects] if pushes else [], flush=True)
            assert all(p.poll() is None for p in children)
            assert len(pushes)>=2 and 0<len(detects)<=12
            assert detects[0][1]-pushes[0]>=.3 and detects[-1][1]-pushes[0]<3.3
            assert len({s for s,_ in detects})==2 and len(set(pongs))==2
    finally:
        for p in children:
            p.kill()
            p.wait()

if __name__=='__main__':
    run(Path(sys.argv[1]))
