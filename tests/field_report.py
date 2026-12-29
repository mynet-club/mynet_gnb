"""Summarize the local log directory from the paired tests. Keep failures in denominators."""

import itertools
import json
import math
import re
import sys
from pathlib import Path


def dist(values):
    if not values:
        return None
    values = sorted(values)
    return [
        len(values),
        *[round(values[math.ceil(len(values) * q) - 1], 3) for q in (0.5, 0.95, 1)],
    ]


def summarize(d, version):
    events = [
        json.loads(row)
        for row in (d / f"{version}.log").read_text().splitlines()
        if row.startswith("{")
    ]
    ups = [e["at"] for e in events if e["event"] == "up"]
    downs = [e["at"] for e in events if e["event"] == "down"]
    samples = [e for e in events if e.get("workers")]
    end_event = next((e for e in reversed(events) if e.get("event") == "complete"), events[-1])
    print(
        version, end_event["event"], round(end_event["elapsed"]), len(ups), "cycles"
    )
    for side in range(2):
        stats = [e["workers"][side] for e in samples]
        print(
            "pid count, RSS/FD/thread ranges",
            len({x[0] for x in stats}),
            [(min(c), max(c)) for c in list(zip(*stats))[1:]],
        )
        data = (d / f"{version}.{side}.ping").read_text()
        responses = [
            (float(t), int(seq), float(rtt) / 1000)
            for t, seq, rtt in re.findall(
                r"^\[([\d.]+)\] .*icmp_seq=(\d+).*time[=<]([\d.]+) ms",
                data,
                re.MULTILINE,
            )
        ]
        totals = re.search(r"(\d+) packets transmitted, (\d+) received", data)
        # Only count probes actually sent after restoration, not a queue draining.
        resumed = []
        for down, up in zip(downs, ups):
            end = next((x for x in downs if x > up), math.inf)
            resumed.append(
                next((t - up for t, _, r in responses if t - r >= up and t < end), None)
            )
        print(
            "received",
            len(responses),
            "totals",
            totals.groups() if totals else None,
            "fresh seconds",
            dist([x for x in resumed if x is not None]),
            "unrecovered",
            resumed.count(None),
        )
        if end_event["event"] == "complete" and (
            not responses or end_event["at"] - responses[-1][0] > 1
        ):
            print("FAIL: no replies in final second")
        if totals:
            gaps = []
            for a, b in itertools.pairwise(responses):
                if b[1] > a[1] + 1 and not any(
                    a[0] <= up + 1 and b[0] >= down - 0.5
                    for down, up in zip(downs, ups)
                ):
                    gaps.append((a[1], b[1]))
            print("unexplained interior gaps", gaps[:8])
        if responses:
            print(
                "last reply before observation end (s)",
                round(end_event["at"] - responses[-1][0], 2),
            )
    if version not in ("new", "6e119c2"):
        return
    metrics = {k: [] for k in ["elapsed", "fallback", "restored"]}
    records = list((d / "rounds").glob(f"{version}.*.rc"))
    failed = []
    for rc in records:
        log = rc.with_suffix(".log").read_text()
        if rc.read_text().strip() != "0" or not log.rstrip().endswith("PASS"):
            failed.append(rc.stem)
            continue
        for key, series in metrics.items():
            series.append(
                float(re.search("^" + key + r" ([\d.]+)", log, re.MULTILINE)[1])
            )
    print(
        "rounds",
        len(records),
        "failures",
        sorted(failed),
        {k: dist(v) for k, v in metrics.items()},
    )


if __name__ == "__main__":
    directory = Path(sys.argv[1])
    for ref in ("19201a4", "584f147"):
        if (directory / f"{ref}.log").exists():
            summarize(directory, ref)
    for name in ("6e119c2", "new"):
        for prefix in ("", "control", "stable", "delayed"):
            if (directory / f"{prefix}{name}.log").exists():
                summarize(directory, prefix + name)
        for mode, cuts in [("off", (12, 52, 84)), ("long", range(40, 1790, 300))]:
            version = "beta" if name == "6e119c2" else name
            path = directory / f"{version}.{mode}.pair"
            if not path.exists():
                continue
            for line in path.read_text().splitlines():
                _, side, counts, rx = json.loads(line)
                delays = []
                for t in cuts:
                    stop = next((v for v in cuts if v > t), math.inf)
                    delays.append(
                        next((r - t - 8 for r in rx if t + 8 <= r < stop), None)
                    )
                gaps = [
                    (a, b)
                    for a, b in itertools.pairwise(rx)
                    if b - a > 1 and not any(a < t + 8 and b > t for t in cuts)
                ]
                print(
                    version,
                    mode,
                    side,
                    len(rx),
                    "last",
                    rx[-1] if rx else None,
                    "first observed after cut",
                    dist([x for x in delays if x is not None]),
                    "missing",
                    delays.count(None),
                    "other gaps >1s",
                    len(gaps),
                )
        for suffix in ("durable", "native"):
            native = directory / f"{version}.{suffix}"
            if not native.exists():
                continue
            for line in native.read_text().splitlines():
                side, events, sent, counts, rx = json.loads(line)
                recoveries = []
                for cut in range(40, int(sent / 4), 120):
                    up = cut + 12
                    # Match by sequence and receive time to exclude old frames.
                    recoveries.append(
                        next(
                            (
                                t - up
                                for t, n in rx
                                if up <= t < cut + 120 and n * 0.25 >= up
                            ),
                            None,
                        )
                    )
                gaps = [
                    (a, b)
                    for (a, _), (b, _) in itertools.pairwise(rx)
                    if b - a > 1
                    and not any(
                        a < t + 12 and b > t for t in range(40, int(sent / 4), 120)
                    )
                ]
                print(
                    version,
                    suffix,
                    side,
                    "sent",
                    sent,
                    "rx",
                    len(rx),
                    "last",
                    rx[-1] if rx else None,
                    "changes",
                    len(events),
                    "seconds",
                    dist([x for x in recoveries if x is not None]),
                    "missing",
                    recoveries.count(None),
                    "other gaps >1s",
                    len(gaps),
                )
    for ref in ("19201a4", "584f147", "6e119c2", "new"):
        trials = []
        for log in sorted((directory / "repeat").glob(ref + ".*.log")):
            entries = [
                json.loads(x) for x in log.read_text().splitlines() if x.startswith("{")
            ]
            if not entries or entries[-1]["event"] != "complete":
                trials.append("incomplete")
                continue
            last = []
            for side in (0, 1):
                ping = log.with_suffix(f".{side}.ping").read_text()
                times = re.findall(
                    r"^\[([\d.]+)\] .*bytes from .*icmp_seq=", ping, re.MULTILINE
                )
                last.append(
                    round(float(times[-1]) - entries[0]["at"], 2) if times else None
                )
            trials.append(last)
        print(ref, "last reply per repeat", trials)
