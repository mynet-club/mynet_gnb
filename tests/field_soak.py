"""Run under unshare -n. Use the sibling agent's isolated two-TUN SNAT fixture."""

import importlib.util
import json
import os
import re
import subprocess as sp
import sys
import tempfile
import time
from pathlib import Path


def record(**values):
    print(json.dumps(dict(at=time.time(), **values)), flush=True)


def snapshot(proc):
    status = Path("/proc", str(proc.pid), "status").read_text()
    return [
        proc.pid,
        int(re.search(r"VmRSS:\s+(\d+)", status)[1]),
        len(os.listdir(f"/proc/{proc.pid}/fd")),
        int(re.search(r"Threads:\s+(\d+)", status)[1]),
    ]


def monitor(ns, processes):
    original(ns, processes)
    # Keep both network namespaces alive past the smoke test's 240-second keepers.
    for pid, endpoint in enumerate(ns):
        hold = sp.Popen([*endpoint, "sleep", str(duration + 180)])
        processes.append(hold)
        time.sleep(0.1)
        assert os.path.samefile(
            f"/proc/{hold.pid}/ns/net", f"/proc/{endpoint[2]}/ns/net"
        )
        endpoint[2] = str(hold.pid)
    workers = processes[2:4]
    start = time.monotonic()
    streams = []
    for i, endpoint in enumerate(ns):
        cmd = [
            *endpoint,
            "ping",
            "-D",
            "-n",
            "-I",
            f"natgnb{i + 1}",
            "-i",
            "0.25",
            "-w",
            str(duration),
            "-W",
            "1",
            f"10.156.56.{2 - i}",
        ]
        with open(f"{prefix}.{i}.ping", "w") as stream:
            proc = sp.Popen(cmd, stdout=stream)
        streams.append(proc)
        processes.append(proc)
    changes = (
        []
        if os.getenv("NO_CUT")
        else [
            (base, down)
            for base in range(int(os.getenv("FIRST_CUT", "40")), duration - 35, 300)
            for down in (True, False)
        ]
    )
    next_sample = 0
    while True:
        elapsed = time.monotonic() - start
        if elapsed >= duration:
            break
        if any(p.poll() is not None for p in workers):
            raise RuntimeError("driver stopped")
        if changes and elapsed >= changes[0][0] + (
            0 if changes[0][1] else int(os.getenv("CUT_SECONDS", "12"))
        ):
            _, down = changes.pop(0)
            sp.run(
                ["ip", "link", "set", "router1", "down" if down else "up"], check=True
            )
            record(event="down" if down else "up", elapsed=elapsed)
        if elapsed >= next_sample:
            record(
                event="sample", elapsed=elapsed, workers=[snapshot(p) for p in workers]
            )
            next_sample += 30
        time.sleep(0.1)
    for proc in streams:
        if proc.wait(timeout=5) != 0:
            raise RuntimeError("ping exited unsuccessfully")
    record(
        event="complete",
        elapsed=time.monotonic() - start,
        workers=[snapshot(p) for p in workers],
    )


if __name__ == "__main__":
    fixture, left, right, prefix, seconds = sys.argv[1:]
    duration = int(seconds)
    spec = importlib.util.spec_from_file_location("nat", fixture)
    nat = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(nat)
    original = nat.check_path
    nat.check_path = monitor
    processes = []
    exit_code = 0
    run_started = time.monotonic()
    with tempfile.TemporaryDirectory() as root:
        try:
            nat.run(Path(left).resolve(), Path(right).resolve(), Path(root), processes)
        except BaseException:
            exit_code = 1
            raise
        finally:
            for p in reversed(processes):
                p.terminate()
                try:
                    p.wait(timeout=3)
                except sp.TimeoutExpired:
                    p.kill()
                    p.wait()
            record(event="exit", rc=exit_code, elapsed=time.monotonic() - run_started)
