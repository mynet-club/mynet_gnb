"""Carry test frames across two lab IPv6 networks. No change to host routing."""

import base64
import ipaddress
import json
import select
import shlex
import socket
import subprocess as sp
import sys
import time


def wire():
    # Use only a global unicast address owned by the lab interface.
    ips = json.loads(sp.check_output(["ip", "-j", "-6", "addr", "show", "dev", "eth0"]))
    addr = next(
        a["local"]
        for a in ips[0]["addr_info"]
        if ipaddress.ip_address(a["local"]).is_global and a["preferred_life_time"]
    )
    udp = socket.socket(socket.AF_INET6, socket.SOCK_DGRAM)
    udp.bind((addr, 0))
    print(json.dumps(udp.getsockname()[:2]), flush=True)
    peer, port = json.loads(sys.stdin.buffer.raw.readline())
    if not ipaddress.ip_address(peer).is_global:
        raise ValueError("expected a global peer")
    udp.connect((peer, port))
    udp.setblocking(False)
    start = time.monotonic()
    seen = False
    while time.monotonic() - start < 15:
        udp.send(b"gnb-field")
        if select.select([udp], [], [], 0.25)[0]:
            try:
                if udp.recv(100) == b"gnb-field":
                    seen = True
                    for _ in range(4):
                        udp.send(b"gnb-field")
                    break
            except ConnectionRefusedError:
                continue
    if not seen:
        raise TimeoutError("no IPv6 return")
    print("ready", flush=True)
    while True:
        for s in select.select([udp, 0], [], [], 5)[0]:
            if s == 0:
                line = sys.stdin.buffer.raw.readline()
                if not line:
                    return
                udp.send(base64.b64decode(line, validate=False))
            else:
                data = udp.recv(4096)
                if data != b"gnb-field":
                    print(base64.b64encode(data).decode(), flush=True)


def lab(folder):
    import field_pair

    field_pair.DURATION = 240
    field_pair.CUTS = (18, 82, 143, 203)
    field_pair.ROLE = "i"
    field_pair.endpoint(folder, sys.argv[3], "-", "stdio")


def run(folder):
    import inspect

    code = (
        "import base64,ipaddress,json,select,socket,subprocess as sp,sys,time\n"
        + inspect.getsource(wire)
        + "\nwire()"
    )
    tasks = []

    def launch(cmd):
        p = sp.Popen(cmd, stdin=sp.PIPE, stdout=sp.PIPE, bufsize=0)
        tasks.append(p)
        return p

    def recv(p):
        data = p.stdout.readline()
        if not data:
            raise RuntimeError("lab worker exited")
        return data

    def swap(pair):
        data = [recv(p) for p in pair]
        for i, p in enumerate(pair):
            p.stdin.write(data[1 - i])

    try:
        wan = [
            launch(
                [
                    "ssh",
                    "-T",
                    "-o",
                    "BatchMode=yes",
                    "-o",
                    "StrictHostKeyChecking=yes",
                    "-o",
                    "ConnectTimeout=10",
                    "root@" + host,
                    shlex.join(
                        [
                            "pct",
                            "exec",
                            ct,
                            "--",
                            "env",
                            "LC_ALL=C",
                            "timeout",
                            "335",
                            "python3",
                            "-u",
                            "-c",
                            code,
                        ]
                    ),
                ]
            )
            for host, ct in [("192.168.0.8", "112"), ("192.168.100.254", "107")]
        ]
        swap(wan)
        for p in wan:
            if recv(p).strip() != b"ready":
                raise RuntimeError("no UDP")
        print("bidirectional IPv6 ready", flush=True)
        if folder == "check":
            return
        nodes = [
            launch(
                [
                    "orb",
                    "-m",
                    "ubuntu",
                    "-u",
                    "root",
                    "timeout",
                    "270",
                    "python3",
                    "-Bu",
                    __file__,
                    "lab",
                    folder,
                    str(i),
                ]
            )
            for i in (1, 2)
        ]
        swap(nodes)
        for p in nodes:
            if json.loads(recv(p)) != ["ready"]:
                raise RuntimeError("not ready")
        for p in nodes:
            p.stdin.write(b"[]\n")
        pending = set(nodes)
        while pending:
            active = select.select([p.stdout for p in pending | set(wan)], [], [], 15)[
                0
            ]
            if not active:
                raise TimeoutError("bridge idle")
            for stream in active:
                p = next(q for q in tasks if q.stdout == stream)
                line = recv(p)
                if p in wan:
                    dst = nodes[wan.index(p)]
                    if dst in pending:
                        dst.stdin.write(line)
                elif line.startswith(b"@"):
                    wan[nodes.index(p)].stdin.write(line[1:])
                else:
                    row = json.loads(line)
                    print(json.dumps([nodes.index(p) + 1, *row]), flush=True)
                    if row[0] == "done":
                        pending.remove(p)
    finally:
        for p in tasks:
            p.stdin.close()
            try:
                p.wait(timeout=3)
            except sp.TimeoutExpired:
                p.terminate()
                p.wait()


if __name__ == "__main__":
    if sys.argv[1] == "lab":
        lab(sys.argv[2])
    else:
        run(sys.argv[1])
