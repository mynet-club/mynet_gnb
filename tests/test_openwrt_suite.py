"""Run in a fresh Linux network namespace with the OpenWrt bin directory."""
from pathlib import Path
import shutil
import subprocess as sp
import sys
import tempfile
import time

bins = Path(sys.argv[1]).resolve()
if Path('/proc/self/ns/net').samefile('/proc/1/ns/net') or [line.split(':')[0].strip() for line in Path('/proc/net/dev').read_text().splitlines()[2:]] != ['lo']:
    sys.exit('requires unshare -n')
sp.run(['ip', 'link', 'set', 'lo', 'up'], check=True)
with tempfile.TemporaryDirectory() as tmp:
    d = Path(tmp)
    block = d / 'gnb.map'
    (d / 'security').mkdir()
    (d / 'ed25519').mkdir()
    sp.run([bins / 'gnb_crypto', '-c', '-p', d / 'security/1.private',
            '-k', d / 'security/1.public'], check=True, stdout=sp.DEVNULL)
    (d / 'node.conf').write_text(
        'daemon off\nnodeid 1\nsafe-index off\nlisten 39101\nifname p1561\n'
        f'ctl-block {block}\npid-file {d}/gnb.pid\nipv4-only on\n'
        'unified-forwarding off\nfile-log-level 0\nmtu 1280\n')
    (d / 'route.conf').write_text('1|10.156.56.1|255.255.255.0\n2|10.156.56.2|255.255.255.0\n')
    (d / 'address.conf').write_text('n|2|127.0.0.1|39102\n')
    block.write_bytes(b'untouched')
    (d / 'alias').symlink_to(block)
    for name, args, conflict in [
        ('gnb_es', ['-s', '-L', '-b', block], True),
        ('gnb_ctl', ['--ctl-block=alias'], True),
        ('gnb_es', ['-b', d / 'other.map'], False),
    ]:
        # Stand-in holds the CLI arguments without actually accessing the map.
        helper = shutil.copy('/bin/sh', d / name)
        with sp.Popen([helper, '-c', 'read wait', name, *args], cwd=d, stdin=sp.PIPE) as holder:
            try:
                with sp.Popen([bins / 'gnb', '-c', d, '--pid-file', d / 'gnb.pid'], cwd=d,
                              stdout=sp.DEVNULL, stderr=sp.PIPE) as node:
                    try:
                        if conflict:
                            assert node.wait(timeout=4) == 1
                            assert b'GNB suite conflict' in node.stderr.read()
                            assert block.read_bytes() == b'untouched'
                        else:
                            time.sleep(1)
                            assert node.poll() is None and block.stat().st_size > 9
                        assert holder.poll() is None
                    finally:
                        if node.poll() is None:
                            node.kill()
            finally:
                holder.stdin.close()
        print(name, args, 'passed')
