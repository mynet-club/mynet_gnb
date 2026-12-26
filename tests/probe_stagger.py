"""Run in a disposable Linux netns with lo up. CWD contains gnb and gnb_crypto.
The first endpoint stays ready across lease refreshes without new active bursts.
"""
import os
import tempfile
import time
from pathlib import Path

from probe_linux import setup, start, capture, frames


def run(delay, expired, ticket):
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        setup(root, 31000, True, 2)
        children = []

        def publish(n, allow):
            f = root / str(n) / 'new'
            expires = int(time.time()) + 12
            f.write_text(f'probe-v2 {expires} {int(allow)}\n' +
                         (f'2 3 {ticket}\n' if allow else ''))
            os.replace(f, f.with_name('policy'))

        try:
            for n in (1, 2, 3):
                publish(n, False)
                children.append(start(root, n, root / str(n) / 'policy'))
                time.sleep(.6)
            time.sleep(2)
            with capture() as sock:
                zero = time.monotonic()
                refresh = 0
                late = False
                pong, attempts = set(), []
                while time.monotonic() - zero < delay + 8:
                    dt = time.monotonic() - zero
                    if dt >= refresh:
                        publish(1, True)
                        if not expired or refresh == 0:
                            publish(2, True)
                        refresh = dt + 4
                    if not late and dt >= delay:
                        publish(3, True)
                        late = True
                    for src, dst, kind, sub in frames(sock, time.monotonic() + .2):
                        if {src, dst} != {31002, 31003}:
                            continue
                        if (kind, sub) == (8, 5):
                            attempts.append((src, time.monotonic()-zero))
                        if (kind, sub) == (9, 2) and late:
                            pong.add(src)
                print('skew', delay, 'expired', expired, 'pong', len(pong), 'detect', attempts)
                assert all(c.poll() is None for c in children)
                assert any(s == 31003 and t >= delay for s, t in attempts)
                replies = [t for s, t in attempts if s == 31002 and t >= delay]
                if expired:
                    assert not replies and not pong
                else:
                    assert 0 < len(replies) <= 2 and len(pong) == 2
        finally:
            for c in children:
                c.kill()
                c.wait()


if __name__ == '__main__':
    import sys
    run(*{'stagger': (5, False, 12345), 'single': (45, False, 12346),
          'expired': (15, True, 12346)}[sys.argv[1]])
