"""Isolated mixed enrollment: 2 uses secure 1 for 3, ordinary 5 for 4, or both on 1 with --auto."""
import sys,tempfile,time
from pathlib import Path
from probe_linux import setup,start,capture,frames
auto = "--auto" in sys.argv
base=33000
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    setup(root,base,True,4)
    if auto:
        f = root/'1/node.conf'
        f.write_text(f.read_text().replace('index-service-worker on', 'index-service-worker auto'))
    public = 1 if auto else 5
    for n in (4,5):
        d=root/str(n)
        f=d/'node.conf'
        f.write_text(f.read_text().replace('safe-index on','safe-index off')+('index-service-worker on\nnode-worker off\nindex-worker off\nnode-detect-worker off\n' if n==5 else ''))
        (d/'address.conf').write_text(f'i|0|127.0.0.1|{base+public}\n')
    (root/'2/ordinary.conf').write_text(f'index 127.0.0.1 {base+public}\npeer 4\n')
    (root/'2/probe.enabled').write_text('probe-v1+native\n')
    children=[]
    try:
        with capture() as s:
            for n in ((1,2,3,4) if auto else (1,5,2,3,4)):
                children.append(start(root,n,None))
                time.sleep(.4)
            pong=set()
            posts=set()
            for a,b,k,sub in frames(s,time.monotonic()+48):
                a-=base;b-=base
                if k==8 and sub==1 and a==2:posts.add(b)
                if k==9 and sub==2 and 2 in (a,b):pong.add((a,b))
                if posts=={1,public} and {(2,3),(2,4),(3,2),(4,2)}<=pong:break
            print('posts',posts,'pong',pong,flush=True)
            assert posts=={1,public} and {(2,3),(2,4),(3,2),(4,2)}<=pong
    finally:
        for p in children:p.terminate()
        for p in children:p.wait(timeout=6)
