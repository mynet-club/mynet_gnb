"""Linux only. Run in a disposable network namespace with lo up."""
import signal
import socket
import subprocess
import tempfile
import time
from pathlib import Path

from probe_linux import setup, start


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


def check_socket_transfer():
    """Change the index port so a pre-restart packet cannot satisfy the test."""
    with tempfile.TemporaryDirectory() as tmp, socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as index:
        root = Path(tmp)
        setup(root, 35000, False, 1)
        index.settimeout(15)
        index.bind(('127.0.0.1', 35001))
        proc = start(root, 2, None)
        try:
            assert index.recvfrom(4096)[1][1] == 35002
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as replacement:
                replacement.bind(('127.0.0.1', 35003))
                replacement.settimeout(15)
                (root / '2/address.conf').write_text('i|1|127.0.0.1|35003\n')
                proc.send_signal(signal.SIGHUP)
                assert replacement.recvfrom(4096)[1][1] == 35002
                assert proc.poll() is None
            print('PASS hot restart keeps the bound UDP socket for the new core')
        finally:
            proc.kill()
            proc.wait()


if __name__ == '__main__':
    check(False)
    check(True)
    check_socket_transfer()
