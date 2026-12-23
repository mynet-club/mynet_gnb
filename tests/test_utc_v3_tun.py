"""Run real GNB TUN traffic through the sibling UTC v3 multi-Ctrl fixture.

Linux only. Build GNB with make -f Makefile.linux and UTC with
make PLATFORM=linux all. Run as root in a fresh network
namespace with no host routes: unshare -n python3 tests/test_utc_v3_tun.py
"""
import argparse
from contextlib import ExitStack
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
from unittest.mock import patch


def run(*argv, check=True):
    return subprocess.run(argv, capture_output=True, text=True, timeout=10, check=check)


def spawn(stack, path, *argv):
    log = stack.enter_context(path.open("wb"))
    proc = subprocess.Popen(argv, stdout=log, stderr=log)

    def stop():
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=4)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
    stack.callback(stop)
    return proc


def publish(directory, projection):
    staged = directory / "utc.conf.new"
    staged.write_text(projection)
    staged.chmod(0o600)
    staged.replace(directory / "utc.conf")


def probe(fixture, binary, close_peer, root, stack, a, port_a, b, port_b, relay):
    ids = (fixture.T_N178, fixture.T_N182)
    nodes = [root / f"gnb-{node}" for node in ids]
    # Hand over the two fixture UDP sockets to GNB. utcd's bind/target ports
    # and all established UTC connections stay unchanged.
    targets = [s.getsockname()[1] for s in (a, b)]
    a.close()
    b.close()
    for i, directory in enumerate(nodes):
        security = directory / "security"
        security.mkdir(parents=True)
        (directory / "ed25519").mkdir()
        run(binary / "gnb_crypto", "-c", "-p", security / f"{ids[i]}.private",
            "-k", security / f"{ids[i]}.public")
        (directory / "node.conf").write_text(
            f"nodeid {ids[i]}\nlisten {targets[i]}\nifname gnb{i}\n"
            f"ctl-block {directory}/gnb.map\npid-file {directory}/gnb.pid\n"
            "ipv4-only on\nindex-worker off\nnode-detect-worker off\n"
            "console-log-level 3\nfile-log-level 0\nmtu 1280\n")
        (directory / "route.conf").write_text(
            "".join(f"{node}|10.42.0.{idx+1}|255.255.255.0\n" for idx, node in enumerate(ids)))
        # No native peer address or index can carry the packets.
        (directory / "address.conf").write_text("")

    # No route.conf entry for the test server. New TCP flows must pass the
    # normal proxy PONG gate, including after withdrawal and reactivation.
    (nodes[0] / "proxy.conf").write_text(
        f"proxy on\nrole client\n[default]\nexit {ids[1]}\n")
    (nodes[1] / "proxy.conf").write_text("proxy on\nrole server\ningress_open on\n")
    processes = [relay]
    ns = []
    for i, directory in enumerate(nodes):
        peer = ids[1-i]
        shutil.copy(nodes[1-i] / "security" / f"{peer}.public", directory / "ed25519")
        p = spawn(stack, directory / "gnb.log", binary / "gnb", "-c", directory)
        processes.append(p)
        status = directory / "utc.status"
        fixture.wait_for(status.exists, processes, label=f"gnb{i} cold status")
        header = status.read_text().splitlines()[0].split()
        assert header[0] == "status-v1" and int(header[3]) == ids[i]
        assert header[7] == "NEVER_ENABLED" and int(header[8]) == p.pid
        endpoint = (port_a, port_b)[i]
        projection = (
            f"utc-v2 utc node-{ids[i]} {ids[i]} 1 {header[4]} {p.pid} 3\n"
            f"peer {peer} {fixture.PAIR_1} {fixture.GEN_INIT} 2 1 1 {int(time.time()) + 180} "
            f"4 00000000000000000000ffff7f000001 {endpoint} 0 {fixture.DIGEST_HEX}\n")
        publish(directory, projection)
        fixture.wait_for(lambda: " APPLIED POLICY_LOADED " in status.read_text(),
                         processes, label=f"gnb{i} A-D projection")
        # Move only the TUN interface. The open device and UDP sockets stay
        # with GNB in the isolated UTC namespace; host routes never change.
        holder = spawn(stack, directory / "netns.log", "unshare", "-n", "sleep", "180")
        processes.append(holder)
        fixture.wait_for(lambda: not os.path.samefile(f"/proc/{holder.pid}/ns/net",
                                                    "/proc/self/ns/net"), processes)
        prefix = ["nsenter", "-t", str(holder.pid), "-n"]
        ns.append(prefix)
        iface = f"gnb{i}"
        run("ip", "link", "set", iface, "netns", str(holder.pid))
        run(*prefix, "ip", "addr", "replace", f"10.42.0.{i+1}/24", "dev", iface)
        run(*prefix, "ip", "link", "set", iface, "up")

    def frames(name):
        return json.loads((root / f"{name}-state" / "status").read_text())["data"]["frames"]

    def usage(d):
        row = next(line for line in (d / "utc.status").read_text().splitlines()
                   if line.startswith("usage "))
        return tuple(map(int, row.split()[2:]))

    def heartbeat(online):
        dump = run(binary / "gnb_ctl", "-b", nodes[0] / "gnb.map", "-s").stdout
        peer = dump.split(f"node {ids[1]}\n", 1)[1].split("\nnode ", 1)[0]
        latency = int(peer.split("addr4_ping_latency_usec:", 1)[1].split()[0])
        stamp = int(peer.split("addr4_update_ts_sec:", 1)[1].split()[0])
        assert "wan_ipv4 0.0.0.0:0" in peer
        return (("ipv4 Direct Point to Point" in peer) == online and
                (latency > 0) == online and (stamp > 0) == online)

    def proxy_tcp(online):
        result = run(*ns[0], sys.executable, "-c",
                     "import socket; s=socket.create_connection(('192.0.2.80', 8443), 2); "
                     "assert s.recv(16) == b'proxy-ok'", check=False)
        if online:
            assert result.returncode == 0, result.stderr
        else:
            assert result.returncode != 0 and "timed out" in result.stderr, result.stderr

    run(*ns[1], "ip", "addr", "add", "192.0.2.80/32", "dev", "gnb1")
    run(*ns[0], "ip", "route", "add", "192.0.2.80/32", "dev", "gnb0")
    server = spawn(stack, root / "proxy.log", *ns[1], sys.executable, "-c",
                   "import socket\ns=socket.socket()\ns.bind(('192.0.2.80',8443))\ns.listen()\n"
                   "while True:\n c,_=s.accept(); c.sendall(b'proxy-ok'); c.close()")
    processes.append(server)
    start = frames("data1")
    for i in range(2):
        result = run(*ns[i], "ping", "-c", "3", "-w", "6", "-W", "1", f"10.42.0.{2-i}", check=False)
        print(result.stdout.strip(), flush=True)
        assert result.returncode == 0, result.stderr
    fixture.wait_for(lambda: all(min(usage(d)) > 0 for d in nodes),
                     processes, label="GNB tx/rx")
    print(f"PASS TUN over UTC v3, GNB tx/rx={[usage(d) for d in nodes]}")
    fixture.wait_for(lambda: heartbeat(True), processes, timeout=55, label="UTC shared PONG")
    proxy_tcp(True)
    print("PASS shared PONG, RTT and new proxy TCP flow without native addresses")

    # Omit one peer. TUN and UTC stay up but the GNB export must be blocked.
    # Restore the same listener under a newer generation and prove recovery.
    header, row = (nodes[0] / "utc.conf").read_text().splitlines()
    fields = header.split()
    fields[4] = "2"
    publish(nodes[0], " ".join(fields) + "\n")
    state = nodes[0] / "utc.status"
    fixture.wait_for(lambda: " BLOCKED REQUIRES_NEW_GENERATION " in state.read_text(),
                     processes, label="GNB projection withdrawn")
    result = run(*ns[0], "ping", "-c", "1", "-W", "1", "10.42.0.2", check=False)
    assert result.returncode == 1, result.stdout
    assert heartbeat(False)
    proxy_tcp(False)
    fields[4] = "3"
    peer = row.split()
    peer[3] = str(fixture.GEN_INIT + 1)
    publish(nodes[0], " ".join(fields) + "\n" + " ".join(peer) + "\n")
    fixture.wait_for(lambda: " APPLIED POLICY_LOADED " in state.read_text(),
                     processes, label="GNB projection restored")
    run(*ns[0], "ping", "-c", "2", "-w", "4", "-W", "1", "10.42.0.2")
    fixture.wait_for(lambda: heartbeat(True), processes, timeout=10, label="fresh PONG")
    proxy_tcp(True)
    assert all(p.poll() is None for p in processes)
    print("PASS GNB withdrawal blocks TUN and proxy TCP, fresh projection restores both")

    # utc-edge folds a lane's frame count into the public total in data_close.
    close_peer()
    fixture.wait_for(lambda: frames("data1") > start, [relay], label="closed lane frames")
    assert frames("ctrl1") == frames("ctrl2") == 0
    print(f"PASS Relay frames {start}->{frames('data1')}, Ctrl frames 0")


def main():
    parser = argparse.ArgumentParser()
    repo = Path(__file__).resolve().parents[1]
    parser.add_argument("--binary-dir", type=Path, default=repo)
    parser.add_argument("--utc-root", type=Path, default=repo.parent / "mynet_utc")
    args = parser.parse_args()
    if (not sys.platform.startswith("linux") or os.geteuid() or
            os.path.samefile("/proc/self/ns/net", "/proc/1/ns/net") or
            [dev["ifname"] for dev in json.loads(run("ip", "-j", "link").stdout)] != ["lo"]):
        raise SystemExit("Run as root in a fresh Linux network namespace using unshare -n")
    run("ip", "link", "set", "lo", "up")
    sys.path.insert(0, str(args.utc_root.resolve() / "tests"))
    import test_multi_control_edge_rendezvous as fixture
    binary = args.utc_root.resolve() / "bin/linux"
    completed = False

    class ProbeHarness(fixture.Harness):
        def start(self, name, *a, **kw):
            proc = super().start(name, *a, **kw)
            if name == "n182":
                nonlocal close_peer
                close_peer = lambda: self.stop(proc)
            return proc

    close_peer = None

    def gnb_probe(*params):
        nonlocal completed
        probe(fixture, args.binary_dir.resolve(), close_peer, *params)
        completed = True

    runners = argparse.Namespace(
        core_runner=binary / "utc-core", edge_runner=binary / "utc-edge",
        utcd=binary / "utcd", utc=binary / "utc", grant_runner=binary / "utc",
        roles=False, ctrl_outage=False, managed_rates=False, laravel_rates=None,
        direct_renew=False, budget=False, instance_lock=False, p6_seconds=0,
        auto_renew=False, renew_unavailable=False, lifecycle=False, stall=False,
        gnb_probe=gnb_probe)
    with tempfile.TemporaryDirectory(prefix="gnb-v3-") as root, ExitStack() as stack:
        stack.enter_context(patch.object(fixture, "Harness", ProbeHarness))
        fixture.run(Path(root), runners, stack)
        assert completed, "UTC fixture must invoke the gnb_probe callback"


if __name__ == "__main__":
    main()
