"""Assert bidirectional recovery and post-recovery continuity from field soak logs."""

import json
import re
import sys
from pathlib import Path

REPLY = re.compile(
    r"^\[([\d.]+)\].*icmp_seq=(\d+).*?time[=<]([\d.]+) ms", re.MULTILINE
)
CASES = {
    "new-short": "new-pass",
    "old-short": "old-short-control",
    "mix-new-old": "new-pass",
    "mix-old-new": "new-pass",
    "new-longcut": "new-pass",
    "old-longcut": "old-long-control",
}


def load_case(root, name):
    log = root / f"{name}.log"
    if not log.is_file():
        raise ValueError(f"{name}: missing {log.name}")
    events = []
    for row in log.read_text(errors="replace").splitlines():
        if row.startswith("{"):
            try:
                events.append(json.loads(row))
            except json.JSONDecodeError:
                pass
    exits = [e for e in events if e.get("event") == "exit"]
    if not exits or exits[-1].get("rc") != 0:
        raise ValueError(f"{name}: missing successful exit record")
    cuts = [e for e in events if e.get("event") in ("down", "up")]
    if len(cuts) != 2 or [e["event"] for e in cuts] != ["down", "up"]:
        raise ValueError(f"{name}: expected one down/up pair, found {len(cuts)}")
    down, up = cuts
    complete = next((e for e in reversed(events) if e.get("event") == "complete"), None)
    if not complete:
        raise ValueError(f"{name}: missing complete event")
    after_restore = complete["at"] - up["at"]
    directions = []
    for side in range(2):
        path = root / f"{name}.{side}.ping"
        if not path.is_file():
            raise ValueError(f"{name}.{side}: missing raw ping file")
        text = path.read_text(errors="replace")
        replies = [(float(t), int(seq), float(ms) / 1000) for t, seq, ms in REPLY.findall(text)]
        if not replies:
            raise ValueError(f"{name}.{side}: no parsed replies")
        # Subtract RTT so packets queued before route restoration do not count as fresh.
        fresh = [reply for reply in replies if reply[0] - reply[2] >= up["at"]]
        tail_gap = complete["at"] - replies[-1][0]
        span = fresh[-1][0] - fresh[0][0] if len(fresh) > 1 else 0.0
        max_gap = max((b[0] - a[0] for a, b in zip(fresh, fresh[1:])), default=None)
        directions.append(
            {
                "reply_count": len(replies),
                "fresh_after_up": len(fresh),
                "first_fresh_delay": round(fresh[0][0] - up["at"], 3) if fresh else None,
                "post_up_span": round(span, 3),
                "tail_gap": round(tail_gap, 3),
                "max_gap_after_up": round(max_gap, 3) if max_gap is not None else None,
                "last_seq": replies[-1][1],
            }
        )
    return {
        "outage": round(up["at"] - down["at"], 3),
        "duration_after_up": round(after_restore, 3),
        "directions": directions,
    }


def continuous(result):
    if result["duration_after_up"] < 45:
        return False
    return all(
        side["fresh_after_up"] > 0
        and side["post_up_span"] >= 45
        and side["tail_gap"] <= 1.0
        and side["max_gap_after_up"] is not None
        and side["max_gap_after_up"] <= 1.0
        for side in result["directions"]
    )


def main(root):
    failed = []
    for name, expectation in CASES.items():
        try:
            result = load_case(root, name)
            if name.endswith("longcut") and not 85 <= result["outage"] <= 100:
                raise ValueError(f"expected a 90 s cut, observed {result['outage']} s")
            if name.endswith("short") and not 10 <= result["outage"] <= 14:
                raise ValueError(f"expected a 12 s cut, observed {result['outage']} s")
            good = continuous(result)
            if expectation == "new-pass":
                if good:
                    status = "PASS"
                else:
                    status = "FAIL"
                    failed.append(f"{name}: did not recover and sustain two-way replies for 45 s")
            elif expectation == "old-short-control":
                both_resumed = all(s["fresh_after_up"] > 0 for s in result["directions"])
                both_stopped = all(s["tail_gap"] > 45 for s in result["directions"])
                if both_resumed and both_stopped:
                    status = "EXPECTED-FAILURE-OBSERVED"
                else:
                    status = "NOT-REPRODUCED"
            else:
                both_stopped = all(s["tail_gap"] > 45 for s in result["directions"])
                status = "EXPECTED-FAILURE-OBSERVED" if both_stopped else "NOT-REPRODUCED"
            print(
                f"{status} {name} outage={result['outage']}s "
                f"fresh={[s['fresh_after_up'] for s in result['directions']]} "
                f"span={[s['post_up_span'] for s in result['directions']]} "
                f"tail_gap={[s['tail_gap'] for s in result['directions']]} "
                f"max_gap={[s['max_gap_after_up'] for s in result['directions']]}"
            )
        except (OSError, ValueError, KeyError, TypeError) as exc:
            failed.append(f"{name}: {exc}")
            print(f"FAIL {name} {exc}")
    if failed:
        print("Acceptance failures")
        for item in failed:
            print(f"- {item}")
        return 1
    print("Logged recovery assertions passed; old-control non-reproduction is reported separately")
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit(f"usage: {sys.argv[0]} FIELD_LOG_DIRECTORY")
    raise SystemExit(main(Path(sys.argv[1])))
