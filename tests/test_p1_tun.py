"""Run two GNB binaries on separate Linux stacks on a private Docker network.

Usage: python3 tests/test_p1_tun.py IMAGE DIR_A DIR_B [hyper|super|off]
Each directory supplies Linux gnb and gnb_crypto. The image needs Python 3,
iproute2 and ping. No host network or host TUN is used.
"""
import subprocess
import sys
import tempfile
import time
import uuid
from pathlib import Path


def docker(*args, check=True):
    return subprocess.run(['docker', *args], text=True, check=check,
                          stdout=subprocess.PIPE, timeout=40).stdout.strip()


def run(image, left, right, mode='hyper'):
    assert mode in ('off', 'hyper', 'super')
    net = 'gnb-p1-' + uuid.uuid4().hex[:10]
    nodes = []
    docker('network', 'create', '--internal', net)
    try:
        for directory in (left, right):
            nodes.append(docker('run', '-d', '--network', net, '--cap-add', 'NET_ADMIN',
                                '--device', '/dev/net/tun', '-v', f'{Path(directory).resolve()}:/bin-gnb:ro',
                                image, 'sleep', '180'))
        ips = [docker('inspect', '-f', '{{range .NetworkSettings.Networks}}{{.IPAddress}}{{end}}', n)
               for n in nodes]
        for i, n in enumerate(nodes):
            docker('exec', n, 'mkdir', '-p', '/tmp/conf/security', '/tmp/conf/ed25519')
            docker('exec', n, '/bin-gnb/gnb_crypto', '-c', '-p', f'/tmp/conf/security/{i+1}.private',
                   '-k', f'/tmp/conf/security/{i+1}.public')
        with tempfile.TemporaryDirectory() as tmp:
            for i, n in enumerate(nodes):
                peer = 2-i
                docker('cp', f'{nodes[1-i]}:/tmp/conf/security/{peer}.public', tmp)
                docker('cp', f'{tmp}/{peer}.public', n+':/tmp/conf/ed25519/')
                config = {'node.conf': f'nodeid {i+1}\nlisten 37501\nipv4-only on\nset-tun on\nifname p1tun\n'
                          f'unified-forwarding {mode}\nindex-worker off\nnode-detect-worker off\n'
                          'multi-socket off\nctl-block /tmp/g.map\npid-file /tmp/g.pid\n',
                          'route.conf': '1|10.42.0.1|255.255.255.0\n2|10.42.0.2|255.255.255.0\n',
                          'address.conf': f'a|{peer}|{ips[1-i]}|37501\n'}
                for name, body in config.items():
                    path = Path(tmp)/name
                    path.write_text(body)
                    docker('cp', str(path), n+':/tmp/conf/')
                docker('exec', '-d', n, 'sh', '-c', 'exec /bin-gnb/gnb -c /tmp/conf >/tmp/run.log 2>&1')
        time.sleep(3)
        for i, n in enumerate(nodes):
            dest = f'10.42.0.{2-i}'
            assert 'dev p1tun' in docker('exec', n, 'ip', 'route', 'get', dest)
            docker('exec', n, 'ping', '-c', '2', '-W', '2', dest)
            for proto in ('tcp', 'udp'):
                code = '''import socket,sys
server=sys.argv[1]=='server'
tcp=sys.argv[2]=='tcp'
addr=(sys.argv[3],39100+int(tcp))
s=socket.socket(type=socket.SOCK_STREAM if tcp else socket.SOCK_DGRAM)
s.settimeout(8)
data=bytes(range(256))*(1024 if tcp else 4)
if server:
    s.bind(addr)
    if tcp:
        s.listen()
        s,_=s.accept()
        s.settimeout(8)
    else:
        for _ in range(32):
            buf,peer=s.recvfrom(2048)
            s.sendto(buf,peer)
        sys.exit()
else:
    s.connect(addr)
if tcp:
    if not server: s.sendall(data)
    buf=b''
    while len(buf)<len(data):
        block=s.recv(65536)
        assert block
        buf+=block
    assert buf==data
    if server: s.sendall(buf)
else:
    for seq in range(32):
        msg=bytes([seq])+data
        s.send(msg)
        assert s.recv(2048)==msg
'''
                docker('exec', '-d', nodes[1-i], 'python3', '-c', code, 'server', proto, dest)
                time.sleep(.3)
                docker('exec', n, 'python3', '-c', code, 'client', proto, dest)
            print('PASS', mode, i+1, '->', 2-i, 'ICMP, TCP 256 KiB echo, UDP 32 echoes', flush=True)
    except Exception:
        for n in nodes:
            print(docker('exec', n, 'ip', '-br', 'addr', check=False))
        raise
    finally:
        for n in nodes:
            docker('rm', '-f', n, check=False)
        docker('network', 'rm', net, check=False)


if __name__ == '__main__':
    run(*sys.argv[1:])
