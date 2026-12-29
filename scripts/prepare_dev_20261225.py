"""Reproduce the first author source archive. Only accepts the reviewed ZIP."""
import hashlib
from pathlib import Path
import subprocess
import sys
import zipfile

SOURCE = "baee83cfa56f2fc00c21d2d766541755f09592d2d9562b6e26dae5f7e125e4f0"
BASE = "4948ca6060e078df31c3a5316e453072d0514196"
REMOVED = {"libs/tap-windows/tap-windows.h", "src/mingw/gnb_drv_win32.c"}


def git(*args):
    return subprocess.check_output(["git", *args], cwd=Path(__file__).resolve().parents[1])


def prepare(source, output):
    with source.open("rb") as stream:
        digest = hashlib.sha256()
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
        if digest.hexdigest() != SOURCE:
            raise ValueError("expected the reviewed 2026-12-25 archive")
        with zipfile.ZipFile(stream) as z:
            items = {}
            for entry in z.infolist():
                name = entry.filename
                if entry.is_dir() or not name.startswith("gnb/"):
                    continue
                p = name[4:]
                if p.endswith(".DS_Store") or "/xcuserdata/" in p:
                    continue
                if p == "version" or p.startswith(("src/", "libs/", "Makefile", "gnb_config/", "gnb.xcodeproj/")):
                    items[p] = (entry.external_attr >> 16, z.read(entry))
    inherited = []
    for line in git("ls-tree", "-r", BASE).decode().splitlines():
        meta, p = line.split("\t")
        if p in items or p in REMOVED:
            continue
        if p.startswith(("src/", "libs/", "Makefile")) or p == "version":
            raise ValueError("missing source " + p)
        mode, _, oid = meta.split()
        items[p] = (int(mode, 8), git("cat-file", "blob", oid))
        inherited.append(p)
    with zipfile.ZipFile(output, "x") as out:
        for p, (mode, data) in sorted(items.items()):
            info = zipfile.ZipInfo("gnb/" + p, (2026, 12, 25, 0, 0, 0))
            info.create_system = 3
            info.external_attr = (0o100755 if mode & 0o111 else 0o100644) << 16
            out.writestr(info, data)
    print(len(items), "files including", len(inherited), "from", BASE)


if __name__ == "__main__":
    prepare(Path(sys.argv[1]), Path(sys.argv[2]))
