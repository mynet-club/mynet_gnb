"""Exercise both real index workers and both endpoint workers on Linux loopback."""
import collections, time, tempfile
from probe_linux import Path, setup, start, capture, frames

def lease(path,allow):
    tmp=path.with_suffix('.new')
    tmp.write_text(f'probe-v1 {int(time.time())+5} {int(allow)}\n'+('2 3\n' if allow else ''))
    tmp.replace(path)

def run(root):
    procs=[]
    bases=(24000,25000)
    try:
        for base in bases:
            group=root/str(base)
            setup(group,base,base==25000,2)
            lease(group/'index',False)
            lease(group/'client',True)
            procs.append(start(group,1,group/'index'))
        time.sleep(2)
        with capture() as s:
            for base in bases:
                group=root/str(base)
                for n in (2,3): procs.append(start(group,n,group/'client'))
            for phase,seconds in [('deny',8),('allow',46),('revoke',150)]:
                stats={b:collections.Counter() for b in bases}
                for tick in range(seconds):
                    for base in bases:
                        group=root/str(base)
                        lease(group/'index',phase=='allow')
                        lease(group/'client',phase!='revoke')
                    for src,dst,kind,sub in frames(s,time.monotonic()+.95):
                        for base in bases:
                            if src not in range(base+1,base+4): continue
                            stats[base][kind,sub]+=1
                            if kind==9 and {src,dst}=={base+2,base+3}: stats[base]['direct',sub]+=1
                    assert all(p.poll() is None for p in procs)
                print(phase,stats,flush=True)
                for counts in stats.values():
                    if phase=='deny': assert counts[8,3] and not counts[8,4] and not counts[8,5]
                    if phase=='allow': assert counts[8,4]>=2 and counts[8,5] and counts['direct',2]
                    if phase=='revoke': assert not counts[8,4] and not counts[8,5]
    finally:
        for p in procs: p.kill();p.wait()

if __name__=='__main__':
    with tempfile.TemporaryDirectory() as d: run(Path(d))
