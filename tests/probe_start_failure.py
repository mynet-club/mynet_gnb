"""Linux only. Run in a disposable network namespace with lo up."""
import signal
import subprocess
import tempfile
import time
from pathlib import Path

from probe_linux import setup


def check(restart):
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        setup(root, 35000, False, 1)
        node = root / '2'
        conf = node / 'node.conf'
        pid = node / 'gnb.pid'
        enabled = conf.read_text().replace('set-tun off', 'set-tun on')
        if not restart:
            conf.write_text(enabled)
        with (root / 'log').open('w+') as log:
            proc = subprocess.Popen(['setpriv', '--bounding-set=-net_admin', './gnb', '-c', node],
                                    stdout=log, stderr=subprocess.STDOUT)
            try:
                if restart:
                    time.sleep(3)
                    assert proc.poll() is None and pid.exists()
                    conf.write_text(enabled)
                    proc.send_signal(signal.SIGHUP)
                status = proc.wait(timeout=15)
                log.seek(0)
                output = log.read()
                assert status == 1 and not pid.exists(), (status, output[-500:])
                assert ('hot restart gnb_core_start failed' if restart else 'CORE Start') in output, output[-500:]
                print('PASS TUN failure cleanup, restart', restart)
            finally:
                proc.kill()
                proc.wait()


if __name__ == '__main__':
    check(False)
    check(True)
