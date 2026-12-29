"""Run inside an isolated Linux container, from a directory with gnb and gnb_crypto."""
import collections, os, shutil, socket, struct, subprocess, sys, tempfile, time
from pathlib import Path

def setup(root, base, safe, count):
    for n in range(1, count + 2):
        d = root / str(n)
        (d / 'security').mkdir(parents=True)
        (d / 'ed25519').mkdir()
        subprocess.run(['./gnb_crypto','-c','-p',d/'security'/f'{n}.private','-k',d/'security'/f'{n}.public'],check=True,stdout=subprocess.DEVNULL)
        (d/'node.conf').write_text(f"""nodeid {n}
safe-index {'on' if safe else 'off'}
listen {base+n}
multi-socket off
ctl-block {d}/gnb.map
pid-file {d}/gnb.pid
ipv4-only on
set-tun off
console-log-level 3
file-log-level 0
""" + ('index-service-worker on\nnode-worker off\nindex-worker off\nnode-detect-worker off\n' if n==1 else ''))
        (d/'route.conf').write_text(''.join(f'{i}|10.42.0.{i}|255.255.255.0\n' for i in range(1,count+2)))
        (d/'address.conf').write_text(f'i|1|127.0.0.1|{base+1}\n')
    for d in root.iterdir():
        for other in root.iterdir():
            if d != other:
                shutil.copy(other/'security'/f'{other.name}.public',d/'ed25519')

def start(root,n,policy,binary="./gnb"):
    d=root/str(n)
    env=os.environ.copy()
    env.pop('MYNET_PROBE_POLICY', None)
    if policy: env['MYNET_PROBE_POLICY']=str(policy)
    with (d/'log').open('w') as log:
        return subprocess.Popen([binary,'-c',d],stdout=log,stderr=log,env=env)

def capture():
    s=socket.socket(socket.AF_PACKET,socket.SOCK_RAW,socket.htons(3))
    s.bind(('lo',0))
    s.settimeout(.25)
    return s

def frames(s,end,byte_counts=None):
    while time.monotonic()<end:
        try: data,info=s.recvfrom(4096)
        except socket.timeout: continue
        if info[2]!=socket.PACKET_OUTGOING or data[12:14]!=b'\x08\x00' or data[23]!=17: continue
        offset=14+4*(data[14]&15)
        if len(data)>=offset+12:
            frame = struct.unpack_from('!HH6xBB',data,offset)
            if byte_counts is not None and frame[2] in (8, 9):
                byte_counts[frame[0]] += struct.unpack_from('!H',data,offset+4)[0] - 8
            yield frame

def compare(root,seconds):
    children=[]
    counters={}
    try:
        for safe in (False,True):
            for offline in (1,10):
                base=20000+safe*1000+offline*20
                group=root/str(base)
                setup(group,base,safe,offline+1)
                policy=group/'policy'
                policy.write_text('probe-v1 0 0\n')
                for n in (1,2): children.append(start(group,n,policy))
                counters[base+2]=collections.Counter()
        time.sleep(3)
        sizes = collections.Counter()
        with capture() as s:
            for src,dst,kind,sub in frames(s,time.monotonic()+seconds,sizes):
                if src in counters: counters[src][kind,sub]+=1
        assert all(p.poll() is None for p in children)
        print(counters,flush=True)
        print("Index/Node UDP payload bytes", {p:sizes[p] for p in counters}, flush=True)
        for counts in counters.values():
            assert counts[8,1] and not counts[8,5] and not counts[8,3]
        for base in (20000,21000):
            assert abs(sum(counters[base+22].values())-sum(counters[base+202].values()))<=2
    finally:
        for p in children: p.kill();p.wait()

if __name__=='__main__':
    with tempfile.TemporaryDirectory() as d:
        compare(Path(d),int(sys.argv[1]))
