"""Run in an isolated Linux network namespace with lo up. Pass the older gnb."""
import sys
import tempfile
import time
from pathlib import Path

from probe_linux import capture, frames, setup, start


def check(old, secure, old_index):
    base = 34000 + 100 * secure + 10 * old_index
    with tempfile.TemporaryDirectory() as tmp, capture() as sock:
        root = Path(tmp)
        setup(root, base, secure, 2)
        children = []
        try:
            for n, binary in enumerate((old if old_index else './gnb', old, './gnb'), 1):
                children.append(start(root, n, None, binary))
            replies = set()
            for src, dst, kind, sub in frames(sock, time.monotonic() + 60):
                pair = (src - base, dst - base)
                if (kind, sub) == (9, 2) and pair in ((2, 3), (3, 2)):
                    replies.add(pair)
                if len(replies) == 2:
                    break
            assert all(p.poll() is None for p in children)
            assert len(replies) == 2, replies
            print('PASS bidirectional PONG', 'secure', secure, 'old_index', old_index, flush=True)
        finally:
            for p in children:
                p.kill()
                p.wait()


if __name__ == '__main__':
    for secure in (False, True):
        for old_index in (False, True):
            check(sys.argv[1], secure, old_index)
