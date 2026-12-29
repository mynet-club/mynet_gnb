"""Two Linux hosts, private lab transport. Run each end from the controller.
Keep GNB and routing changes in a fresh netns. Only a connected UDP socket
crosses the boundary. Exchange ephemeral public configurations on stdio.
"""

import base64
import json
import os
import select
import socket
import subprocess as sp
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

LONG = os.environ.get("FIELD_LONG") == "1"
DURATION = 1800 if LONG else 95
CUTS = range(40, DURATION - 10, 300) if LONG else (12, 52, 84)
ROLE = "i" if LONG else "a"


def emit(*args):
    print(json.dumps(args), flush=True)


def read():
    return json.loads(input())


def endpoint(folder, role, address, port):
    i = int(role)
    binary = Path(folder).resolve()
    with tempfile.TemporaryDirectory() as td:
        d = Path(td)
        (d / "security").mkdir()
        (d / "ed25519").mkdir()
        sp.run(
            [
                binary / "gnb_crypto",
                "-c",
                "-p",
                d / f"security/{i}.private",
                "-k",
                d / f"security/{i}.public",
            ],
            stdout=sp.DEVNULL,
            check=True,
        )
        wire = port == "stdio"
        if wire:
            outer = sys.stdin.buffer.raw
            emit((d / f"security/{i}.public").read_bytes().hex(), 0)
            (d / f"ed25519/{3 - i}.public").write_bytes(bytes.fromhex(read()[0]))
        else:
            outer = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            if i == 2:
                peer, _, local, _ = os.environ["SSH_CONNECTION"].split()
                outer.bind((local, 0))
            else:
                outer.connect((address, int(port)))
            emit(
                (d / f"security/{i}.public").read_bytes().hex(), outer.getsockname()[1]
            )
            (d / f"ed25519/{3 - i}.public").write_bytes(bytes.fromhex(read()[0]))
            if i == 1:
                outer.send(b"field-init")
            else:
                outer.settimeout(8)
                data, src = outer.recvfrom(100)
                assert data == b"field-init" and src[0] == peer, "unexpected underlay"
                outer.connect(src)
            outer.setblocking(False)
        # Only this temporary child changes namespaces. It cannot affect host routes.
        import ctypes

        if ctypes.CDLL(None).unshare(0x40000000) != 0:
            raise RuntimeError("unshare failed")
        assert {name for _, name in socket.if_nameindex()} <= {"lo", "ip6tnl0"}
        sp.run(["ip", "link", "set", "lo", "up"], check=True)
        inner = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        inner.bind(("127.0.0.1", 37602))
        target = ("127.0.0.1", 37601)
        (d / "node.conf").write_text(
            f"nodeid {i}\nlisten 37601\nipv4-only on\nifname ftun\n"
            f"ctl-block {d}/gnb.map\npid-file {d}/gnb.pid\nmtu 1180\nset-tun on\n"
            "multi-socket off\nindex-worker off\nnode-detect-worker off\nunified-forwarding off\n"
        )
        (d / "route.conf").write_text(
            "1|10.42.0.1|255.255.255.0\n2|10.42.0.2|255.255.255.0\n"
        )
        (d / "address.conf").write_text(f"{ROLE}|{3 - i}|127.0.0.1|37602\n")
        g = sp.Popen([binary / "gnb", "-c", d], stdout=sp.DEVNULL, stderr=sp.DEVNULL)
        ping = None
        try:
            time.sleep(1)
            assert g.poll() is None
            emit("ready")
            read()
            ping = sp.Popen(
                [
                    "ping",
                    "-n",
                    "-I",
                    "ftun",
                    "-s",
                    "512",
                    "-i",
                    "0.25",
                    "-w",
                    str(DURATION),
                    f"10.42.0.{3 - i}",
                ],
                stdout=sp.PIPE,
                bufsize=0,
            )
            start = time.monotonic()
            counts = [0, 0]
            lost = 0
            while time.monotonic() - start < DURATION + 2:
                for s in select.select([outer, inner, ping.stdout], [], [], 0.1)[0]:
                    elapsed = time.monotonic() - start
                    if s == ping.stdout:
                        line = s.readline()
                        if not line:
                            assert ping.wait() == 0 and g.poll() is None
                            emit("done", counts, lost)
                            return
                        if b"bytes from" in line:
                            emit(
                                "rx",
                                round(elapsed, 4),
                                int(line.split(b"icmp_seq=")[1].split()[0]),
                            )
                        continue
                    cut = i == 1 and any(t <= elapsed < t + 8 for t in CUTS)
                    try:
                        if s == inner:
                            data, source = inner.recvfrom(65535)
                            if source != target:
                                continue
                            if cut:
                                lost += 1
                                continue
                            if wire:
                                print("@" + base64.b64encode(data).decode(), flush=True)
                            else:
                                outer.send(data)
                            counts[0] += 1
                        else:
                            data = (
                                base64.b64decode(outer.readline())
                                if wire
                                else outer.recv(65535)
                            )
                            if not data:
                                raise EOFError()
                            if cut:
                                lost += 1
                                continue
                            inner.sendto(data, target)
                            counts[1] += 1
                    except ConnectionRefusedError:
                        pass
            raise TimeoutError("ping did not finish")
        finally:
            for p in (ping, g):
                if p:
                    p.terminate()
                    try:
                        p.wait(3)
                    except sp.TimeoutExpired:
                        p.kill()
                        p.wait()


def controller(local, remote, host, work):
    children = []
    try:

        def launch(command):
            proc = sp.Popen(command, stdin=sp.PIPE, stdout=sp.PIPE, text=True)
            children.append(proc)
            pub, port = json.loads(proc.stdout.readline())
            return proc, pub, port

        def send(proc, value):
            proc.stdin.write(json.dumps([value]) + "\n")
            proc.stdin.flush()

        import shlex

        a, k1, port = launch(
            [
                "ssh",
                "-o",
                "ConnectTimeout=12",
                "-o",
                "BatchMode=yes",
                host,
                shlex.join(
                    [
                        "timeout",
                        str(DURATION + 40),
                        "env",
                        f"FIELD_LONG={int(LONG)}",
                        "python3",
                        work + "/field_pair.py",
                        "node",
                        work + "/" + remote,
                        "2",
                        "-",
                        "0",
                    ]
                ),
            ]
        )
        b, k2, _ = launch(
            [
                "orb",
                "-m",
                "ubuntu",
                "-u",
                "root",
                "timeout",
                str(DURATION + 35),
                "env",
                f"FIELD_LONG={int(LONG)}",
                "python3",
                __file__,
                "node",
                local,
                "1",
                host.split("@")[-1],
                str(port),
            ]
        )
        send(a, k2)
        send(b, k1)
        for p in children:
            assert json.loads(p.stdout.readline()) == ["ready"]
        for p in children:
            send(p, "start")

        def drain(p):
            records = [json.loads(line) for line in p.stdout]
            assert records and records[-1][0] == "done" and p.wait() == 0
            rx = [r[1] for r in records if r[0] == "rx"]
            return records[-1], rx

        with ThreadPoolExecutor(2) as pool:
            for n, result in enumerate(pool.map(drain, children)):
                emit("result", 2 - n, *result)
    finally:
        for p in children:
            if p.poll() is None:
                p.terminate()
                p.wait()


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("checks require Python without -O")
    if sys.argv[1] == "node":
        endpoint(*sys.argv[2:])
    else:
        controller(*sys.argv[1:])
