"""Isolated mixed enrollment: 2 uses secure 1 for 3, ordinary 5 for 4."""
import tempfile,time
from pathlib import Path
from probe_linux import setup,start,capture,frames
base=33000
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    setup(root,base,True,4)
    for n in (4,5):
        d=root/str(n)
        f=d/'node.conf'
        f.write_text(f.read_text().replace('safe-index on','safe-index off')+('index-service-worker on\nnode-worker off\nindex-worker off\nnode-detect-worker off\n' if n==5 else ''))
        (d/'address.conf').write_text(f'i|0|127.0.0.1|{base+5}\n')
    (root/'2/ordinary.conf').write_text(f'index 127.0.0.1 {base+5}\npeer 4\n')
    (root/'2/probe.enabled').write_text('probe-v1+native\n')
    children=[]
    try:
        with capture() as s:
            for n in (1,5,2,3,4):
                children.append(start(root,n,None))
                time.sleep(.4)
            pong=set()
            posts=set()
            for a,b,k,sub in frames(s,time.monotonic()+48):
                a-=base;b-=base
                if k==8 and sub==1 and a==2:posts.add(b)
                if k==9 and sub==2 and 2 in (a,b):pong.add((a,b))
                if posts=={1,5} and {(2,3),(2,4),(3,2),(4,2)}<=pong:break
            print('posts',posts,'pong',pong,flush=True)
            assert posts=={1,5} and {(2,3),(2,4),(3,2),(4,2)}<=pong
    finally:
        for p in children:p.terminate()
        for p in children:p.wait(timeout=6)
