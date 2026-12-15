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


def probe(fixture, binary, root, stack, a, port_a, b, port_b, relay):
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

    start = frames("data1")
    for i in range(2):
        result = run(*ns[i], "ping", "-c", "3", "-w", "6", "-W", "1", f"10.42.0.{2-i}", check=False)
        print(result.stdout.strip(), flush=True)
        assert result.returncode == 0, result.stderr
    fixture.wait_for(lambda: frames("data1") > start and all(min(usage(d)) > 0 for d in nodes),
                     processes, label="Relay forwarding and both GNB tx/rx")
    assert frames("ctrl1") == frames("ctrl2") == 0
    print(f"PASS TUN over UTC v3, GNB tx/rx={[usage(d) for d in nodes]}, "
          f"Relay frames {start}->{frames('data1')}, Ctrl frames 0")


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
    fields[4] = "3"
    peer = row.split()
    peer[3] = str(fixture.GEN_INIT + 1)
    publish(nodes[0], " ".join(fields) + "\n" + " ".join(peer) + "\n")
    fixture.wait_for(lambda: " APPLIED POLICY_LOADED " in state.read_text(),
                     processes, label="GNB projection restored")
    run(*ns[0], "ping", "-c", "2", "-w", "4", "-W", "1", "10.42.0.2")
    assert all(p.poll() is None for p in processes)
    print("PASS GNB withdrawal blocks TUN traffic, newer projection restores it")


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

    def gnb_probe(*params):
        nonlocal completed
        probe(fixture, args.binary_dir.resolve(), *params)
        completed = True

    runners = argparse.Namespace(
        core_runner=binary / "utc-core", edge_runner=binary / "utc-edge",
        utcd=binary / "utcd", utc=binary / "utc", grant_runner=binary / "utc",
        roles=False, ctrl_outage=False, managed_rates=False, laravel_rates=None,
        direct_renew=False, budget=False, instance_lock=False, p6_seconds=0,
        auto_renew=False, renew_unavailable=False, lifecycle=False,
        gnb_probe=gnb_probe)
    with tempfile.TemporaryDirectory(prefix="gnb-v3-") as root, ExitStack() as stack:
        fixture.run(Path(root), runners, stack)
        assert completed, "UTC fixture must invoke the gnb_probe callback"


if __name__ == "__main__":
    main()
