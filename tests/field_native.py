"""Dedicated two-site lab. SSH transports setup and aggregate results only."""

import base64
import ctypes
import ipaddress
import json
import os
import select
import shlex
import socket
import struct
import subprocess as sp
import sys
import tempfile
import time
import uuid
import zlib
from pathlib import Path


def message(*values):
    print(json.dumps(values), flush=True)


def endpoint(i, d, seconds):
    if socket.gethostname() != ("utc-v2-soak", "utc-v2-peer")[i - 1]:
        raise ValueError("wrong guest")
    for name in ("gnb", "gnb_crypto"):
        (d / name).write_bytes(
            zlib.decompress(base64.b64decode(input(), validate=True))
        )
        (d / name).chmod(0o700)
    os.chown(d, 65534, 65534)
    for f in d.iterdir():
        os.chown(f, 65534, 65534)
    unpriv = {
        "user": 65534,
        "group": 65534,
        "extra_groups": [],
        "cwd": d,
        "stdout": sp.DEVNULL,
    }
    (d / "security").mkdir()
    os.chown(d / "security", 65534, 65534)
    (d / "ed25519").mkdir()
    sp.run(
        [
            "./gnb_crypto",
            "-c",
            "-p",
            f"security/{i}.private",
            "-k",
            f"security/{i}.public",
        ],
        **unpriv,
        check=True,
    )
    ips = json.loads(sp.check_output(["ip", "-j", "-6", "addr", "show", "dev", "eth0"]))
    addr = next(
        a["local"]
        for a in ips[0]["addr_info"]
        if ipaddress.ip_address(a["local"]).is_global and a["preferred_life_time"]
    )
    sockets = [socket.socket(socket.AF_INET6, socket.SOCK_DGRAM) for _ in range(2)]
    for s in sockets:
        s.bind((addr, 0))
        s.setblocking(False)
    message(
        addr,
        [s.getsockname()[1] for s in sockets],
        (d / f"security/{i}.public").read_bytes().hex(),
    )
    peer, ports, key = json.loads(input())
    if not ipaddress.ip_address(peer).is_global:
        raise ValueError("invalid lab address")
    for s, port in zip(sockets, ports):
        s.connect((peer, port))
    (d / f"ed25519/{3 - i}.public").write_bytes(bytes.fromhex(key))
    if ctypes.CDLL(None).unshare(0x40000000) != 0:
        raise RuntimeError("netns")
    if not {n for _, n in socket.if_nameindex()} <= {"lo", "ip6tnl0"}:
        raise RuntimeError("unexpected interface")

    def link(state):
        sp.run(["ip", "link", "set", "lo", state], check=True)

    link("up")
    inner = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    inner.bind(("127.0.0.1", 37602))
    target = ("127.0.0.1", 37601)
    (d / "node.conf").write_text(
        f"nodeid {i}\nlisten 37601\nipv4-only on\nset-tun on\n"
        f"ctl-block {d}/gnb.map\npid-file {d}/gnb.pid\nmtu 1180\n"
        "multi-socket off\nindex-worker off\nnode-detect-worker off\nunified-forwarding off\n"
    )
    (d / "route.conf").write_text(
        "1|10.42.0.1|255.255.255.0\n2|10.42.0.2|255.255.255.0\n"
    )
    (d / "address.conf").write_text(f"i|{3 - i}|127.0.0.1|37602\n")
    tun, driver = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
    tun.setblocking(False)
    fd = driver.fileno()
    message("ready", time.time())
    start = float(input())
    time.sleep(max(0, start - time.time()))
    proc = sp.Popen(
        ["./gnb", "-c", d],
        pass_fds=(fd,),
        env=dict(os.environ, FIELD_TEST_FD=str(fd)),
        **unpriv,
    )
    driver.close()
    try:
        up = True
        events = []
        received = []
        sent = 0
        count = [0, 0]
        epoch = time.monotonic()
        while True:
            now = time.monotonic() - epoch
            if now >= seconds:
                break
            if proc.poll() != None:
                raise RuntimeError("GNB stopped")
            desired = not (i == 1 and 40 <= now % 120 < 52)
            if up != desired:
                link("up" if desired else "down")
                up = desired
                events.append([round(now, 3), up])
            s = sockets[int((now + 68) // 120) % 2]
            if now >= sent * 0.25:
                ip = struct.pack(
                    "!BBHHHBBH4s4s",
                    69,
                    0,
                    40,
                    1,
                    0,
                    64,
                    17,
                    0,
                    socket.inet_aton(f"10.42.0.{i}"),
                    socket.inet_aton(f"10.42.0.{3 - i}"),
                )
                total = sum(struct.unpack("!10H", ip))
                while total >> 16:
                    total = (total & 65535) + (total >> 16)
                ip = ip[:10] + struct.pack("!H", 65535 - total) + ip[12:]
                tun.send(
                    ip + struct.pack("!4H4sII", 17001, 17002, 20, 0, b"LAB1", i, sent)
                )
                sent += 1
            for sock in select.select([s, tun, inner], [], [], 0.02)[0]:
                try:
                    data = sock.recv(4096)
                    if sock == tun:
                        if (
                            len(data) == 40
                            and data[28:32] == b"LAB1"
                            and data[32:36] == struct.pack("!I", 3 - i)
                        ):
                            received.append(
                                [
                                    round(time.monotonic() - epoch, 4),
                                    int.from_bytes(data[36:], "big"),
                                ]
                            )
                    elif up and sock == inner:
                        s.send(data)
                        count[0] += 1
                    elif up:
                        inner.sendto(data, target)
                        count[1] += 1
                except ConnectionRefusedError:
                    pass
        # Recover just the measurements if the controller SSH session drops.
        path = Path("/tmp") / ("gnb-field-" + uuid.UUID(sys.argv[4]).hex + ".json")
        with path.open("x") as out:
            json.dump([i, events, sent, count, received], out)
        message(i, events, sent, count, received)
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=4)
        except sp.TimeoutExpired:
            proc.kill()
            proc.wait()


def main(folder, seconds):
    run = uuid.uuid4().hex
    print("run", run, file=sys.stderr, flush=True)
    procs = []
    try:
        for i, (host, ct) in enumerate(
            [("192.168.0.8", "112"), ("192.168.100.254", "107")], 1
        ):
            command = shlex.join(
                [
                    "pct",
                    "exec",
                    ct,
                    "--",
                    "env",
                    "LC_ALL=C",
                    "timeout",
                    str(seconds + 300),
                    "python3",
                    "-u",
                    "-c",
                    Path(__file__).read_text(),
                    "node",
                    str(i),
                    str(seconds),
                    run,
                ]
            )
            procs.append(
                sp.Popen(
                    [
                        "ssh",
                        "-T",
                        "-o",
                        "BatchMode=yes",
                        "-o",
                        "ServerAliveInterval=15",
                        "-o",
                        "ServerAliveCountMax=16",
                        "-o",
                        "StrictHostKeyChecking=yes",
                        "-o",
                        "ConnectTimeout=25",
                        "root@" + host,
                        command,
                    ],
                    stdin=sp.PIPE,
                    stdout=sp.PIPE,
                    text=True,
                )
            )
        for p in procs:
            for name in ("gnb", "gnb_crypto"):
                print(
                    base64.b64encode(
                        zlib.compress((Path(folder) / name).read_bytes())
                    ).decode(),
                    file=p.stdin,
                    flush=True,
                )
        print("sent", file=sys.stderr, flush=True)
        public = [p.stdout.readline() for p in procs]
        print("received", file=sys.stderr, flush=True)
        for i, p in enumerate(procs):
            print(public[1 - i].strip(), file=p.stdin, flush=True)
        for p in procs:
            ready, ts = json.loads(p.stdout.readline())
            if ready != "ready" or abs(ts - time.time()) > 25:
                raise RuntimeError("check lab clocks")
        start = time.time() + 10
        for p in procs:
            print(start, file=p.stdin, flush=True)
        print("started", start, file=sys.stderr, flush=True)
        for p in procs:
            row = json.loads(p.stdout.readline())
            if p.wait() != 0:
                raise RuntimeError("guest failed")
            message(*row)
    finally:
        for p in procs:
            p.stdin.close()
            if p.poll() is None:
                p.terminate()
            p.wait()


if __name__ == "__main__":
    if sys.argv[1] == "node":
        with tempfile.TemporaryDirectory() as td:
            endpoint(int(sys.argv[2]), Path(td), int(sys.argv[3]))
    else:
        main(sys.argv[1], int(sys.argv[2]))
