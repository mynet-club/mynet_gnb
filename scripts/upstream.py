"""Keep author snapshots separate from the MyNet working tree."""
import hashlib
import os
from pathlib import Path
import stat
import subprocess
import sys
import tempfile
import unicodedata
import zipfile

VENDOR = "refs/heads/vendor/dev"
MAIN = "refs/heads/main"
RELEASE = "refs/remotes/upstream/master"
ROOT = Path(__file__).resolve().parents[1]


def git(*args, cwd=ROOT, data=None):
    return subprocess.check_output(["git", *args], input=data, cwd=cwd).decode().strip()


def require(condition, message):
    if not condition:
        raise ValueError(message)


def resolve(ref):
    return git("rev-parse", "--verify", ref + "^{commit}")


def files(archive):
    entries = {}
    seen = set()
    require(len(archive.infolist()) <= 20000 and
            sum(z.file_size for z in archive.infolist()) <= 256 * 1024**2,
            "ZIP 超过文件数量或解压大小限制")
    for z in archive.infolist():
        path = z.filename.rstrip("/")
        parts = path.split("/")
        require(z.orig_filename == z.filename and "\\" not in path and ":" not in path
                and path.isprintable() and all(p not in ("", ".", "..") and
                p.casefold().rstrip(" .") not in (".git", ".githooks", ".gitmodules")
                for p in parts), f"拒绝路径 {path!r}")
        mode = z.external_attr >> 16
        require(stat.S_IFMT(mode) in (0, stat.S_IFREG, stat.S_IFDIR), "拒绝链接或特殊文件")
        if z.is_dir() or parts[0] == "__MACOSX" or parts[-1] == ".DS_Store":
            continue
        key = unicodedata.normalize("NFC", path).casefold()
        require(key not in seen, f"重复路径 {path}")
        seen.add(key)
        entries[path] = z
    if "src/gnb_core.c" not in entries:
        roots = {p.split("/")[0] for p in entries}
        require(len(roots) == 1 and all("/" in p for p in entries), "ZIP 根目录不唯一")
        entries = {p.split("/", 1)[1]: z for p, z in entries.items()}
    required = {"src/gnb_core.c", "src/gnb.h", "Makefile.inc", "version", "LICENSE"}
    require(required <= entries.keys() and any(p.startswith("libs/") for p in entries),
            "需要完整 OpenGNB 源码快照")
    require(not any(p.startswith(("src/gnb_utc", "src/gnb_proxy", "mynet/", ".github/"))
                    for p in entries), "发现 MyNet 扩展或工作流，请核对作者快照")
    return entries


def import_zip():
    path = Path(os.environ.get("FILE", ""))
    require(path.is_file(), "请指定 FILE=/path/to/opengnb.zip")
    old = resolve(VENDOR)
    require("branch " + VENDOR not in git("worktree", "list", "--porcelain").splitlines(),
            "vendor/dev 已检出，请先切换分支")
    with path.open("rb") as stream:
        digest = hashlib.sha256()
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
        with zipfile.ZipFile(stream) as archive:
            entries = files(archive)
            previous = set(git("ls-tree", "-rz", "--name-only", old).rstrip("\0").split("\0"))
            removed = previous - entries.keys()
            if removed:
                print("将删除", len(removed), "个文件", sorted(removed)[:12])
                require(os.getenv("ALLOW_DELETE") == "1", "确认是完整快照后加 ALLOW_DELETE=1")
            index = bytearray()
            for name, z in entries.items():
                oid = git("hash-object", "-w", "--stdin", data=archive.read(z))
                mode = "100755" if (z.external_attr >> 16) & 0o111 else "100644"
                index.extend(f"{mode} {oid}\t{name}\0".encode())
    # Use a detached index so the existing guard sees the actual vendor delta.
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp) / "snapshot"
        git("worktree", "add", "--quiet", "--detach", "--no-checkout", str(work), old)
        try:
            git("read-tree", "--empty", cwd=work)
            git("update-index", "-z", "--index-info", cwd=work, data=index)
            tree = git("write-tree", cwd=work)
            if tree == git("rev-parse", old + "^{tree}"):
                print("快照内容未变化", old)
                return
            require(tree not in git("log", "--format=%T", old).splitlines(), "拒绝回退到历史快照")
            subprocess.run(["sh", str(ROOT / ".githooks/guard.sh")], cwd=work, check=True)
        finally:
            git("worktree", "remove", "--force", str(work))
    msg = f"import: OpenGNB dev {path.name!r}\n\nZIP-SHA256: {digest.hexdigest()}"
    if digest.hexdigest() == "55985be7c4a3a075ba85310ae5c45e4abc25937e897d52d4f554f23d942af808":
        msg += ("\nOriginal-ZIP: gnb.2026.12.25(1).zip"
                "\nOriginal-SHA256: baee83cfa56f2fc00c21d2d766541755f09592d2d9562b6e26dae5f7e125e4f0"
                "\nInherited: 21 non-core files including LICENSE from 4948ca6060e078df31c3a5316e453072d0514196"
                "\nExcluded: conf/, xcuserdata/, macOS metadata")
    new = git("commit-tree", tree, "-p", old, "-m", msg)
    git("update-ref", "-m", "import OpenGNB ZIP", VENDOR, new, old)
    print("vendor/dev", new, git("diff", "--shortstat", old, new))


def integrate(action):
    source = os.getenv("SOURCE") or "vendor/dev"
    require(source in ("vendor/dev", "upstream/master"), "SOURCE 必须是 vendor/dev 或 upstream/master")
    tip = resolve(VENDOR if source == "vendor/dev" else RELEASE)
    # Keep main as the default. Continuing a reviewed Dev line is explicit.
    start_ref = MAIN
    if os.getenv("FROM_INTEGRATION") == "1":
        start_ref = git("symbolic-ref", "HEAD")
        require(source == "vendor/dev" and start_ref.startswith("refs/heads/integration/opengnb-"),
                "增量同步只支持当前 integration/opengnb-* 分支与 vendor/dev")
    start = resolve(start_ref)
    label = start_ref[len("refs/heads/"):]
    base = git("merge-base", start, tip)
    print(f"{label} {start[:12]}  {source} {tip[:12]}  base {base[:12]}", flush=True)
    if start_ref != MAIN:
        previous = start_ref.split("integration/opengnb-", 1)[1]
        require(len(previous) == 12 and all(c in "0123456789abcdef" for c in previous)
                and base.startswith(previous), "上次集成的作者提交与分支名不匹配，请核对历史")
    if base == tip:
        print("已合入，无待合并提交")
        return
    if action == "diff":
        print(git("log", "--oneline", start + ".." + tip))
        print(git("diff", "--stat", base, tip))
        def changed(rev):
            return set(git("diff", "--name-only", "--no-renames", base, rev).splitlines())
        print("双方修改", sorted(changed(start) & changed(tip)), flush=True)
        preview = subprocess.run(["git", "merge-tree", "--write-tree", start, tip], cwd=ROOT)
        require(preview.returncode == 0, "试合并未通过，请检查上面的冲突或 Git 错误")
        print("试合并通过")
        return
    require(git("symbolic-ref", "HEAD") == start_ref and not git("status", "--porcelain"),
            f"请从干净的 {label} 启动")
    branch = "integration/opengnb-" + tip[:12]
    if git("branch", "--list", branch):
        require(resolve("refs/heads/" + branch) == start,
                f"{branch} 已含独立提交，请先检查该分支")
        git("switch", branch)
    else:
        git("switch", "-c", branch, start)
    print(branch, "合并后请审查并运行 make upstream-verify，取消用 git merge --abort", flush=True)
    subprocess.run(["git", "merge", "--no-ff", "--no-commit", tip], cwd=ROOT, check=True)


if __name__ == "__main__":
    try:
        action = sys.argv[1]
        if action == "import":
            import_zip()
        elif action in ("diff", "merge"):
            integrate(action)
        else:
            raise ValueError("unknown action")
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError, zipfile.BadZipFile) as err:
        sys.exit(str(err))
