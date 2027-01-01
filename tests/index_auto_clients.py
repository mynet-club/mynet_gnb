"""Linux network namespace, lo only. Verify unmodified public clients with signed Probe enabled."""
import sys
import tempfile
import time
from contextlib import ExitStack
from pathlib import Path

from index_auto import running
from probe_linux import setup, capture, frames


def check(binary):
    base = 35000
    with tempfile.TemporaryDirectory() as tmp, ExitStack() as stack:
        root = Path(tmp)
        setup(root, base, True, 2)
        server = root / '1'
        conf = server/'node.conf'
        conf.write_text(conf.read_text().replace('index-service-worker on', 'index-service-worker auto'))
        # No ordinary client belongs to the secure roster. Its empty Probe policy
        # must never block public discovery or cause a signed address push.
        (server/'route.conf').write_text('1|10.42.0.1|255.255.255.0\n')
        (server/'address.conf').write_text('')
        (server/'probe.enabled').write_text('probe-v1\n')
        (server/'probe.policy').write_text(f'probe-v2 {int(time.time())+90} 0\n')
        for n in (2,3):
            d = root/str(n)
            conf = d/'node.conf'
            conf.write_text(conf.read_text().replace('safe-index on','safe-index off'))
            (d/'address.conf').write_text(f'i|0|127.0.0.1|{base+1}\n')
            (d/'route.conf').write_text('2|10.42.0.2|255.255.255.0\n3|10.42.0.3|255.255.255.0\n')
        sock = stack.enter_context(capture())
        stack.enter_context(running(root, 1))
        time.sleep(.5)
        stack.enter_context(running(root, 2, binary))
        time.sleep(.3)
        stack.enter_context(running(root, 3, binary))
        required = {(a,b,8,sub) for a,b in [(1,2),(1,3)] for sub in (2,4)}
        required.update({(2,3,9,2),(3,2,9,2)})
        for src,dst,kind,sub in frames(sock, time.monotonic()+50):
            required.discard((src-base,dst-base,kind,sub))
            if not required:
                break
        assert not required, ('missing ECHO/PUSH/PONG', required)
        print('PASS public clients with signed Probe policy', binary)


if __name__ == '__main__':
    check(sys.argv[1] if len(sys.argv)>1 else './gnb')
