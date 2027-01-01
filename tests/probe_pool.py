"""Disposable Linux netns. Three clients sharing one index, no TUN traffic."""
import sys, tempfile, time
from pathlib import Path
from probe_linux import setup, start, capture, frames

mode = sys.argv[1]
assert mode in ('baseline','plain','secure','pool','revoked')
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    base = 32000
    setup(root, base, mode != 'plain', 3)
    if '--auto' in sys.argv:
        assert mode != 'plain'
        conf = root/'1/node.conf'
        conf.write_text(conf.read_text().replace('index-service-worker on', 'index-service-worker auto'))
    policy = root/'index.policy'
    policy.write_text('probe-v1 0 0\n')
    children = []
    try:
        managed = mode in ('pool', 'revoked')
        children.append(start(root, 1, policy if managed else None))
        time.sleep(1)
        with capture() as s:
            for n in (2,3,4):
                d = root/str(n)
                if managed or (n != 4 and mode != 'baseline'):
                    (d/'probe.enabled').write_text('probe-v1+native\n')
                children.append(start(root,n,None))
                time.sleep(.7)
            if mode == 'pool':
                expiry = int(time.time())+25
                rows = [(2,3,101),(2,4,103),(3,4,105)]
                for n in (1,2,3,4):
                    pairs = [r for r in rows if n == 1 or n in r[:2]]
                    dest = policy if n == 1 else root/str(n)/'probe.policy'
                    dest.write_text(f'probe-v2 {expiry} {len(pairs)}\n'+''.join(f'{a} {b} {t}\n' for a,b,t in pairs))
                    time.sleep(.65)
            pongs = set()
            push = detect = 0
            for a,b,k,sub in frames(s,time.monotonic()+(20 if managed else 55)):
                if mode == 'pool' and (k==9 or (k==8 and sub in (3,4,5))):
                    print(a-base,b-base,k,sub,flush=True)
                if a==base+1 and (k,sub)==(8,4): push+=1
                if (k,sub)==(8,5): detect+=1
                if (k,sub)==(9,2) and a>base+1 and b>base+1:
                    pongs.add((a,b))
            print(mode,'push',push,'detect',detect,'pong directions',len(pongs),flush=True)
            assert all(p.poll() is None for p in children)
            if mode=='revoked':
                assert not (push or detect or pongs)
            else:
                assert push and len(pongs)==6
    finally:
        for p in children:
            p.kill()
            p.wait()
