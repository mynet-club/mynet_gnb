"""Isolated Linux fixture. Run from the directory containing gnb and gnb_crypto."""
import os, subprocess, sys, time
from pathlib import Path
from probe_linux import setup, start

root = Path(sys.argv[1])
setup(root, 32000, True, 1)
if os.getenv('MYNET_FIXTURE_IP'):
    for path in root.glob('*/address.conf'):
        path.write_text(path.read_text().replace('127.0.0.1',os.environ['MYNET_FIXTURE_IP']))
node = root/'2'
(node/'probe.enabled').touch()
children = [start(root, 1, None)]
try:
    time.sleep(.6)
    if len(sys.argv)>2:
        os.environ['LD_PRELOAD'] = sys.argv[2]
    children.append(start(root, 2, None))
    while all(p.poll() is None for p in children) and not (root/'stop').exists():
        time.sleep(.2)
finally:
    for p in children:
        p.kill()
        p.wait()
