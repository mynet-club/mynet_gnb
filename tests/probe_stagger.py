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


def run_delayed_sender(delay, ticket, sender):
    """A single initiator, with the other grant arriving eight seconds later.

    DETECT frames also carry authenticated replies. Only the first sender
    before the listener's first DETECT identifies the active initiator.
    """
    from collections import Counter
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
                zero, refresh, late = time.monotonic(), 0, False
                detect, pong, total = [], [], Counter()
                while time.monotonic() - zero < delay + 8:
                    dt = time.monotonic() - zero
                    if dt >= refresh:
                        publish(1, True)
                        publish(2, True)
                        if late:
                            publish(3, True)
                        refresh = dt + 4
                    if not late and dt >= delay:
                        publish(3, True)
                        late = True
                    for src, dst, kind, sub in frames(sock, time.monotonic() + .2):
                        if {src, dst} != {31002, 31003}:
                            continue
                        t = round(time.monotonic() - zero, 3)
                        total[src] += 1
                        if (kind, sub) == (8, 5):
                            detect.append((src, t))
                        if (kind, sub) == (9, 2):
                            pong.append((src, t))
                print('delayed', sender, 'detect', detect, 'pong', pong,
                      'total', dict(total), flush=True)
                assert all(c.poll() is None for c in children)
                initiator = 31000 + sender
                listener = 62005 - initiator
                assert detect and detect[0][0] == initiator, 'wrong initiator'
                # Opposite-direction DETECT after the listener receives a
                # request is an authenticated echo, not an active burst.
                first_listener = next((t for s, t in detect if s == listener), None)
                assert first_listener is not None and first_listener >= delay, 'missing listener echo'
                assert any(s == initiator and t >= delay for s, t in detect), 'missing post-grant request'
                assert {s for s, t in pong if t >= delay} == {31002, 31003}, 'missing bidirectional PONG'
                assert max(total.values(), default=0) <= 30, 'ticket budget exceeded'
        finally:
            for c in children:
                c.kill()
                c.wait()


if __name__ == '__main__':
    import sys
    if sys.argv[1] in ('early', 'late'):
        run_delayed_sender(8, 12344 if sys.argv[1] == 'early' else 12346,
                           2 if sys.argv[1] == 'early' else 3)
        sys.exit(0)
    run(*{'stagger': (5, False, 12345), 'single': (45, False, 12346),
          'expired': (15, True, 12346)}[sys.argv[1]])
