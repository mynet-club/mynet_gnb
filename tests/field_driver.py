"""In an exported Linux build only, use an inherited datagram fd in place of /dev/net/tun."""

import sys
from pathlib import Path

root = Path(sys.argv[1]).resolve()
if not root.is_relative_to(Path("build/field").resolve()):
    raise ValueError("test export required")
path = root / "src/linux/gnb_drv_linux.c"
src = path.read_text()
start = src.index("static int open_tun_linux(")
end = src.index("static int read_tun_linux(", start)
path.write_text(
    src[:start]
    + """static int open_tun_linux(gnb_core_t *core) {
    const char *arg = getenv("FIELD_TEST_FD");
    if (!arg || atoi(arg)<3) return -1;
    core->tun_fd = atoi(arg);
    return 0;
}

"""
    + src[end:]
)
