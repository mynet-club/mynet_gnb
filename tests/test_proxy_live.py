"""Real TUN regression for the proxy packet filter, run in a private Linux netns.

sudo unshare -n python3 tests/test_proxy_live.py /path/to/gnb-bin [--cycle]
sudo unshare -n python3 tests/test_proxy_live.py CLIENT --peer-bins EXITS [--fixed-exit 2]
Peer mode changes exits live unless a fixed node is selected before startup.
Only loopback and four ephemeral TUNs are needed. No production configuration.
"""
import argparse
import collections
import json
import os
from pathlib import Path
import socket
import subprocess
import tempfile
import threading
import time

DEST = '198.18.156.55'
EXITS = (2, 3, 4)


def ip(*args):
    subprocess.run(['ip', *args], check=True)


def wait(test, seconds=115):
    deadline = time.monotonic() + seconds
    while not test():
        if time.monotonic() > deadline:
            raise TimeoutError('peer state did not converge')
        time.sleep(.5)


def policy(root, node, text):
    tmp = root / str(node) / 'next'
    tmp.write_text(text)
    tmp.replace(tmp.with_name('proxy.conf'))


def traffic(first, count, expected):
    """One source socket, one destination address. Only the UDP ports differ."""
    ports = collections.defaultdict(list)
    stop = threading.Event()
    with socket.socket(socket.AF_PACKET, socket.SOCK_DGRAM, socket.htons(0x800)) as cap:
        cap.settimeout(.15)

        def capture():
            while not stop.is_set():
                try:
                    pkt, addr = cap.recvfrom(256)
                except socket.timeout:
                    continue
                if addr[0] not in ('p1562', 'p1563', 'p1564') or pkt[16:20] != socket.inet_aton(DEST):
                    continue
                port = int.from_bytes(pkt[22:24], 'big')
                if first <= port < first + count and pkt[28:] == f'mnp1-{port}'.encode():
                    ports[port].append(addr[0])

        reader = threading.Thread(target=capture)
        reader.start()
        try:
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sender:
                for port in range(first, first + count):
                    sender.sendto(f'mnp1-{port}'.encode(), (DEST, port))
                    time.sleep(.0025)
            time.sleep(1)
        finally:
            stop.set()
            reader.join()
    counts = collections.Counter(dev for values in ports.values() for dev in values)
    got = [counts[f'p156{i}'] for i in EXITS]
    print(json.dumps(dict(first=first, sent=count, unique=len(ports), received=got)), flush=True)
    assert len(ports) == sum(got) == (count if any(expected) else 0)
    assert all(abs(actual - weight * count) <= (.04 * count if 0 < weight < 1 else 0)
               for actual, weight in zip(got, expected)), (got, expected)


def run(bins, root, children, cycle, peer_bins=None, fixed_exit=None):
    assert os.geteuid() == 0 and not os.path.samefile('/proc/self/ns/net', '/proc/1/ns/net')
    assert [name for _, name in socket.if_nameindex()] == ['lo'], 'use unshare -n'
    ip('link', 'set', 'lo', 'up')
    for i in range(1, 5):
        d = root / str(i)
        (d / 'security').mkdir(parents=True)
        (d / 'ed25519').mkdir()
        subprocess.run([bins / 'gnb_crypto', '-c', '-p', d / f'security/{i}.private',
                        '-k', d / f'security/{i}.public'], check=True, stdout=subprocess.DEVNULL)
        (d / 'node.conf').write_text(
            f'nodeid {i}\nsafe-index off\nlisten 3910{i}\nifname p156{i}\n'
            f'ctl-block {d}/gnb.map\npid-file {d}/gnb.pid\nipv4-only on\n'
            'unified-forwarding off\nfile-log-level 0\nmtu 1280\n')
        (d / 'route.conf').write_text(''.join(f'{j}|10.156.56.{j}|255.255.255.0\n' for j in range(1, 5)))
        (d / 'address.conf').write_text(''.join(f'n|{j}|127.0.0.1|3910{j}\n' for j in range(1, 5) if j != i))
        policy(root, i, 'role server\nproxy on\ningress_open on\n')
    policy(root, 1, 'role client\nproxy on\n[default]\nexit 4 w=10 order=0\nexit 2 w=70 order=0\nexit 3 w=20 order=0\n')
    if fixed_exit:
        policy(root, 1, f'role client\nproxy on\n[default]\nexit {fixed_exit} w=10 order=0\n')
    for i in range(1, 5):
        d = root / str(i)
        for j in range(1, 5):
            if j != i:
                os.link(root / str(j) / f'security/{j}.public', d / f'ed25519/{j}.public')
        host = peer_bins if peer_bins and i != 1 else bins
        with (d / 'log').open('w') as log:
            children.append(subprocess.Popen([host / 'gnb', '-c', d], stdout=log, stderr=log))

    if peer_bins:
        # Old peers do not advertise ingress. Test data delivery separately
        # from the new heartbeat contract, one selected exit at a time.
        def direct():
            assert all(p.poll() is None for p in children)
            out = subprocess.check_output([bins / 'gnb_ctl', '-b', root / '1/gnb.map', '-c', '-s'], text=True)
            return out.count("ipv4 Direct Point to Point") == len(EXITS)

    def states():
        assert all(p.poll() is None for p in children)
        result = {}
        out = subprocess.check_output([bins / 'gnb_ctl', '-b', root / '1/gnb.map', '-c', '-s'], text=True)
        for line in out.splitlines():
            if line.startswith('node '):
                n = int(line.split()[1])
            if line.startswith('proxy_stale:'):
                result[n] = 'stale'
            if line.startswith('proxy_recovering:') and n not in result:
                result[n] = 'recovering'
            if line.startswith('proxy_ingress:'):
                result.setdefault(n, line.split(':')[1])
        return result

    wait(lambda: (root / '1/gnb.map').exists() and 'p1561' in dict(socket.if_nameindex()).values())
    ip('route', 'add', DEST + '/32', 'dev', 'p1561', 'src', '10.156.56.1')
    if peer_bins:
        wait(direct)
        if fixed_exit:
            traffic(23000 + fixed_exit * 100, 100, [int(i == fixed_exit) for i in EXITS])
            return
        for node in EXITS:
            policy(root, 1, f'role client\nproxy on\n[default]\nexit {node} w=10 order=0\n')
            time.sleep(3)
            traffic(23000 + node * 100, 100, [int(i == node) for i in EXITS])
        return
    wait(lambda: states() == {n: 'open' for n in EXITS})
    traffic(23000, 3000, [.7, .2, .1])
    if cycle:
        policy(root, 1, 'role client\nproxy on\n[default]\nexit 4 w=10 order=2\nexit 2 w=70 order=0\nexit 3 w=20 order=1\n')
        time.sleep(3)
        traffic(27000, 100, [1, 0, 0])
        for index, (node, state, choice) in enumerate([(2,'off',3),(3,'off',4),(4,'off',0),(3,'on',3),(2,'on',2)]):
            policy(root, node, f'role server\nproxy on\ningress_open {state}\n')
            wait(lambda: states().get(node) == ('open' if state == 'on' else 'closed'), seconds=9)
            traffic(28000 + 1000 * index, 100, [int(i == choice) for i in EXITS])

        # Kill only the first exit. Its old PONG bits and open ingress remain
        # set for much longer than the proxy heartbeat deadline.
        primary = children.pop(1)
        primary.kill()
        primary.wait()
        wait(lambda: states().get(2) == 'stale', seconds=11)
        traffic(33000, 100, [0, 1, 0])
        d = root / '2'
        with (d / 'log').open('a') as log:
            children.append(subprocess.Popen([bins / 'gnb', '-c', d], stdout=log, stderr=log))
        wait(lambda: states().get(2) == 'open', seconds=10)
        traffic(34000, 100, [1, 0, 0])


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('bins', type=Path)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--cycle', action='store_true')
    mode.add_argument('--peer-bins', type=Path, help='other version for exits; bins supplies client and ctl')
    parser.add_argument('--fixed-exit', choices=EXITS, type=int)
    args = parser.parse_args()
    if args.fixed_exit and not args.peer_bins:
        parser.error('--fixed-exit requires --peer-bins')
    if not __debug__:
        raise SystemExit('Python assertions must be enabled')
    with tempfile.TemporaryDirectory(prefix='gnb-p1-') as directory:
        children = []
        try:
            run(args.bins.resolve(), Path(directory), children, args.cycle, args.peer_bins.resolve() if args.peer_bins else None, args.fixed_exit)
        finally:
            for child in children:
                child.terminate()
            for child in children:
                try:
                    child.wait(4)
                except subprocess.TimeoutExpired:
                    child.kill()
                    child.wait()
