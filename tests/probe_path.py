"""Linux isolated TUN integration, invoked by TestProbePath. No host routes."""
import os, heapq, select, socket, struct, sys, time
from pathlib import Path
from probe_linux import setup, start

root, mode = Path(sys.argv[1]), sys.argv[2]
clock = time.monotonic
setup(root,32000,True,3)
peers=(2,3)
for n in peers:
    d=root/str(n)
    conf=d/'node.conf'
    conf.write_text(conf.read_text().replace('set-tun off',f'set-tun on\nifname w4tun{n}'))
    (d/'address.conf').write_text(f'i|1|127.0.0.1|{33000+n}\nf|4|127.0.0.1|{35000+n}\n')
    (d/'probe.enabled').touch()
d=root/'4'
conf=d/'node.conf'
conf.write_text(conf.read_text().replace('set-tun off','set-tun on\nifname w4tun4\nstandard-forwarding on'))
(d/'address.conf').write_text(''.join(f'a|{n}|127.0.0.1|{35000+n}\n' for n in peers))
(d/'node.conf').open('a').write('index-worker off\nnode-detect-worker off\n')
(d/'probe.enabled').touch()

# UDP mapping for the index is stable. A symmetric side gets a new
# external port towards its peer, and filters packets to the index mapping.
outside={2:34002,3:34003}
direct={2:34004,3:34003 if mode=='mixed' else 34005}
if mode=='random':
    direct={2:43037,3:51231}
ports={}
for p in {33002,33003,35002,35003,*outside.values(),*direct.values()}:
    s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
    s.bind(('127.0.0.1',p))
    ports[p]=s
pending=[]
events=[]
cut=False
phase = 'cold'
stats = {}
phase_start = clock()
def measure(next_phase):
    global phase, phase_start
    print('control', phase, round(clock()-phase_start,3), stats, flush=True)
    stats.clear()
    phase = next_phase
    phase_start = clock()
tun={}
def pump(duration):
    end=clock()+duration
    while clock()<end:
        while pending and pending[0][0]<=clock():
            _,p,dst,data=heapq.heappop(pending)
            ports[p].sendto(data,('127.0.0.1',dst))
        wait=min(end,pending[0][0] if pending else end)-clock()
        for sock in select.select(list(ports.values())+list(tun.values()),[],[],max(0,wait))[0]:
            data,addr=sock.recvfrom(65535)
            if sock in tun.values():
                if addr[2]!=socket.PACKET_OUTGOING and data[28:31]==b'W4:':
                    events.append(('rx',addr[0],data[28:],clock()))
                continue
            src,p=addr[1],sock.getsockname()[1]
            kind,sub=data[2:4]
            if src in (32002,32003) and kind in (8,9):
                key=(src,kind,sub)
                count,size=stats.get(key,(0,0))
                stats[key]=(count+1,size+len(data))
            delay=0
            if p in (35002,35003):
                dst=32004 if src!=32004 else p-3000
                if kind==4: events.append(('fwd',src,dst,clock()))
                delay=.010
            elif p in (33002,33003):
                dst,p=32001,p+1000
            elif src==32001:
                dst,p=p-2000,p-1000
            else:
                n=src-32000
                assert n in peers,src
                other=5-n
                if (kind,sub)==(8,5): events.append(('detect',src,p,clock()))
                if kind==4: events.append(('direct',src,p,clock()))
                if cut or p!=direct[other]: continue
                dst,p=32000+other,direct[n]
            heapq.heappush(pending,(clock()+delay,p,dst,data))

def packet(n,tag):
    data=b'W4:'+tag.encode()
    ip=struct.pack('!BBHHHBBH4s4s',69,0,28+len(data),1,0,64,17,0,
                   socket.inet_aton(f'10.42.0.{n}'),socket.inet_aton(f'10.42.0.{5-n}'))
    total=sum(struct.unpack('!10H',ip))
    while total>>16: total=(total&65535)+(total>>16)
    ip=ip[:10]+struct.pack('!H',65535-total)+ip[12:]
    start_at=clock()
    offset=len(events)
    tun[n].send(ip+struct.pack('!4H',17001,17002,8+len(data),0)+data)
    while clock()-start_at<.15:
        pump(.002)
        for e in events[offset:]:
            if e[:3]==('rx',f'w4tun{5-n}',data):
                paths=[a[0] for a in events[offset:] if a[0] in ('direct','fwd')]
                assert paths in (['direct'],['fwd','fwd']),paths
                return paths[0],round((e[-1]-start_at)*1000,2)
    return 'lost',None

children=[]
try:
    for n in (1,4,2,3):
        children.append(start(root,n,root/'index' if n==1 else None, os.getenv(f'P1_PEER_{n}') or './gnb'))
        pump(.35)
    pump(2)
    for n in peers:
        t=socket.socket(socket.AF_PACKET,socket.SOCK_DGRAM,socket.htons(0x0800))
        t.bind((f'w4tun{n}',0x0800))
        tun[n]=t
    begin=clock()
    first=packet(2,'first')
    print(mode,'first',first)
    assert first[0]=='fwd' and first[1]<100
    paths=[]
    while clock()-begin<6:
        pump(.08)
        paths=[packet(n,str(len(events))) for n in peers]
        assert all(a!='lost' for a,_ in paths), paths
        if all(a=='direct' for a,_ in paths): break
    detects=[e for e in events if e[0]=='detect']
    print('elapsed',round(clock()-begin,3),'paths',paths,'DETECT',len(detects))
    if mode=='mixed':
        assert clock()-begin<3 and all(a=='direct' for a,_ in paths) and 0<len(detects)<64
        measure('active')
        healthy=clock()
        while clock()-healthy<6:
            pump(.25)
            for n in peers:
                assert packet(n,str(clock()))[0]=='direct','healthy path switched'
        measure('loss')
        cut=True
        assert packet(2,'cut')[0]=='lost'
        loss=clock()
        while clock()-loss<9:
            pump(.1)
            recovery=[packet(n,str(clock())) for n in peers]
            if all(a=='fwd' for a,_ in recovery): break
        else: raise AssertionError('no fallback')
        print('fallback',round(clock()-loss,2),packet(3,'reverse'))
        assert packet(3,'back')[0]=='fwd'
        hold = float(os.getenv('P1_HOLD_SECONDS', '0'))
        if hold:
            measure('hold')
            until = clock() + hold
            while clock() < until:
                pump(.35)
                for n in peers:
                    assert packet(n,str(clock()))[0] == 'fwd', 'switched before direct recovery'
            for n in peers:
                # At most three extra PINGs plus a possible native heartbeat.
                assert stats.get((32000+n,9,1),(0,0))[0] <= 4
        measure('recovery')
        cut=False
        restored=clock()
        # Legacy or mixed pairs can still wait for a native heartbeat.
        limit = float(os.getenv('P1_RECOVERY_LIMIT', '52'))
        while clock()-restored < limit:
            pump(.5)
            paths=[packet(n,str(clock())) for n in peers]
            assert all(a!='lost' for a,_ in paths)
            if all(a=='direct' for a,_ in paths): break
        else: raise AssertionError('failed to restore P2P')
        assert clock()-restored < limit, 'recovery exceeded configured limit'
        print('restored',round(clock()-restored,2),paths)
    else:
        assert all(a=='fwd' for a,_ in paths)
        assert (0<len(detects)<64 if mode=='strict' else not detects)
finally:
    measure('end')
    for proc in children:
        proc.kill()
        proc.wait()
