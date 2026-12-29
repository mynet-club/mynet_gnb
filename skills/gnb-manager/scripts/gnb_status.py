#!/usr/bin/env python3
"""MyNet GNB 本地与跨仓状态只读检查工具（M1）。"""
from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
from pathlib import Path
from typing import Any

SCHEMA_VERSION = 1
SHA40_RE = re.compile(r"^[0-9a-fA-F]{40}$")
SHORT_SHA_RE = re.compile(r"^[0-9a-fA-F]{7,40}$")
VER_RE = re.compile(r"^\d+(?:\.\d+){2,3}(?:[-+][0-9A-Za-z.-]+)?$")
CHANNELS = {
    "dev": ["dev", "beta", "stable"],
    "beta": ["beta", "stable"],
    "stable": ["stable"],
}
MISSING_EVIDENCE = ["混合组网证据（未采集）", "升级回滚证据（未采集）"]
SUGGESTED_COMMANDS = [
    "make -C tests check-forwarding",
    "make -C tests check-proxy",
    "make -C tests check-extension-matrix",
    "make -C tests check-ios-host",
    "make upstream-verify",
]


def _read_text(path: Path) -> tuple[str, str | None]:
    if not path.exists():
        return "missing", None
    if not path.is_file():
        return "invalid", None
    try:
        return "ok", path.read_text(encoding="utf-8")
    except (OSError, UnicodeDecodeError):
        return "invalid", None


def _git(repo: Path, *args: str) -> tuple[int, str]:
    if not (repo / ".git").exists():
        return 1, ""
    env = {**os.environ, "GIT_OPTIONAL_LOCKS": "0"}
    try:
        proc = subprocess.run(
            ["git", "--no-optional-locks", "-C", str(repo), *args],
            capture_output=True,
            text=True, errors="replace",
            env=env,
            check=False,
        )
    except OSError:
        return 1, ""
    return proc.returncode, proc.stdout


def _git_sha(repo: Path, ref: str) -> str | None:
    rc, out = _git(repo, "rev-parse", "--verify", ref)
    val = out.strip()
    return val if rc == 0 and SHA40_RE.fullmatch(val) else None


def _collect_git(repo: Path) -> dict[str, Any]:
    head = _git_sha(repo, "HEAD")
    rc_br, out_br = _git(repo, "symbolic-ref", "--quiet", "--short", "HEAD")
    branch = out_br.strip() if rc_br == 0 and out_br.strip() else ("HEAD (detached)" if head else None)
    rc_st, out_st = _git(repo, "status", "--porcelain", "--untracked-files=normal")
    return {
        "branch": branch,
        "head": head,
        "clean": (out_st.strip() == "") if rc_st == 0 else None,
        "refs": {
            "main": _git_sha(repo, "refs/heads/main"),
            "vendor/dev": _git_sha(repo, "refs/heads/vendor/dev"),
            "upstream/master": _git_sha(repo, "refs/remotes/upstream/master"),
        },
    }


def _read_version(repo: Path) -> dict[str, Any]:
    st, text = _read_text(repo / "version")
    if st != "ok" or text is None:
        return {"status": st, "value": None}
    lines = [ln.strip() for ln in text.splitlines() if ln.strip()]
    if len(lines) != 1 or not VER_RE.fullmatch(lines[0]):
        return {"status": "invalid", "value": None}
    return {"status": "ok", "value": lines[0]}


def _read_release_sources(repo: Path, channel: str) -> dict[str, Any]:
    # Source keys and the device's allowed download channels are independent.
    # Keep the old dev overview of main, never fall back for a missing Beta.
    source_key = "main" if channel == "dev" else channel
    base: dict[str, Any] = {
        "status": "missing",
        "source_channel": source_key,
        "author_identity": None,
        "local_source_commit": None,
        "publish": None,
        "baseline_exception": None,
        "src_version": None,
        "release_source_commit": None,
    }
    st, text = _read_text(repo / "packages" / "RELEASE-SOURCES")
    if st != "ok" or text is None:
        return {**base, "status": st}
    lines = [ln.strip() for ln in text.splitlines() if ln.strip() and not ln.lstrip().startswith("#")]
    if len(lines) < 2:
        return {**base, "status": "invalid"}
    header = [c.strip() for c in lines[0].split("|")]
    req = {"channel", "src_version", "release_source_commit"}
    if any(not c for c in header) or not req.issubset(header) or len(set(header)) != len(header):
        return {**base, "status": "invalid"}
    rows = {}
    for raw in lines[1:]:
        parts = [c.strip() for c in raw.split("|")]
        if len(parts) != len(header):
            return {**base, "status": "invalid"}
        row = dict(zip(header, parts))
        key = row["channel"]
        if not key or key in rows:
            return {**base, "status": "invalid"}
        rows[key] = row
    if channel == "stable" and "stable" not in rows and "main" in rows:
        source_key = "main"
        base["source_channel"] = source_key
    if source_key not in rows:
        return base
    selected = rows[source_key]
    src_ver, commit = selected["src_version"], selected["release_source_commit"]
    if not VER_RE.fullmatch(src_ver) or not SHA40_RE.fullmatch(commit):
        return {**base, "status": "invalid"}
    if "local_source_commit" in selected and not SHA40_RE.fullmatch(selected["local_source_commit"]):
        return {**base, "status": "invalid"}
    return {**base, "status": "ok", "src_version": src_ver, "release_source_commit": commit,
            "author_identity": selected.get("author_identity"),
            "local_source_commit": selected.get("local_source_commit"),
            "publish": selected.get("publish"),
            "baseline_exception": selected.get("baseline_exception") or None}


def _read_desktop(parent: Path) -> dict[str, Any]:
    base: dict[str, Any] = {"status": "missing", "version": None, "ref": None, "commit": None}
    st, text = _read_text(parent / "mynet_desktop" / "release-lock.json")
    if st != "ok" or text is None:
        return {**base, "status": st}
    try:
        obj = json.loads(text)
    except json.JSONDecodeError:
        return {**base, "status": "invalid"}
    gnb = obj.get("gnb") if isinstance(obj, dict) else None
    if not isinstance(gnb, dict):
        return {**base, "status": "invalid"}
    ver, ref, commit = gnb.get("version"), gnb.get("ref"), gnb.get("commit")
    if (
        not isinstance(ver, str) or not VER_RE.fullmatch(ver.strip())
        or not isinstance(ref, str) or not SHA40_RE.fullmatch(ref)
        or not isinstance(commit, str) or not SHORT_SHA_RE.fullmatch(commit) or not ref.lower().startswith(commit.lower())
    ):
        return {**base, "status": "invalid"}
    return {"status": "ok", "version": ver.strip(), "ref": ref, "commit": commit}


def _read_revision(parent: Path, product: str) -> dict[str, Any]:
    st, text = _read_text(parent / product / "gnb.revision")
    if st != "ok" or text is None:
        return {"status": st, "commit": None}
    lines = [ln.strip() for ln in text.splitlines() if ln.strip()]
    if len(lines) != 1 or not SHA40_RE.fullmatch(lines[0]):
        return {"status": "invalid", "commit": None}
    return {"status": "ok", "commit": lines[0]}


def _read_ios(parent: Path) -> dict[str, Any]:
    st, text = _read_text(parent / "mynet_ios" / "scripts" / "build_gnb_ios.sh")
    if st != "ok" or text is None:
        return {"status": st, "supports_mynet_gnb_root": None}
    supported = any(
        re.search(r"\bMYNET_GNB_ROOT\b", ln)
        for ln in text.splitlines()
        if not ln.lstrip().startswith("#")
    )
    return {"status": "ok", "supports_mynet_gnb_root": supported}


def collect_status(repo_root: Path, channel: str = "dev") -> dict[str, Any]:
    if channel not in CHANNELS:
        raise ValueError(f"unsupported channel: {channel}")
    repo = repo_root.resolve()
    parent = repo.parent
    missing = list(MISSING_EVIDENCE)
    if channel == "beta":
        missing = ["同条件探测流量对照（未采集）", "实际 CIDR 路由验证（未采集）"] + missing
    lock = _read_release_sources(repo, channel)
    return {
        "schema_version": SCHEMA_VERSION,
        "git": _collect_git(repo),
        "version": _read_version(repo),
        "release_source": lock,
        "channel": {
            "source_channel": lock["source_channel"],
            "target_channel": channel,
            "acceptable_channels": list(CHANNELS[channel]),
        },
        "consumers": {
            "desktop": _read_desktop(parent),
            "android": _read_revision(parent, "mynet_android"),
            "ios": {**_read_ios(parent), "revision": _read_revision(parent, "mynet_ios")},
        },
        "evidence": {"collected": False, "missing": missing},
        "suggested_commands": list(SUGGESTED_COMMANDS),
    }


def _unk(status: str) -> str:
    return {"missing": "未知（缺失）", "invalid": "未知（格式异常）"}.get(status, "未知")


def render_text(data: dict[str, Any]) -> str:
    g, ch, consumers = data["git"], data["channel"], data["consumers"]
    ver, rs = data["version"], data["release_source"]
    d, a, ios = consumers["desktop"], consumers["android"], consumers["ios"]
    clean = {True: "干净", False: "有未提交改动", None: "未知"}[g["clean"]]

    def short(sha):
        return sha[:12] if sha else "未知"

    def lock(item, key, sha):
        if item["status"] != "ok":
            return _unk(item["status"])
        return f"{item[key]}  {short(item[sha])}"

    ios_root = {True: "支持", False: "未检测到", None: "未知"}[ios["supports_mynet_gnb_root"]]
    return "\n".join([
        "MyNet GNB  ·  本地只读概览",
        f"工作树  {g['branch'] or '未知'}  {short(g['head'])}  {clean}",
        f"版本    {ver['value'] or _unk(ver['status'])}",
        *(f"  {name:<16} {short(sha)}" for name, sha in g["refs"].items()),
        "",
        "本地来源锁（各端可独立选版）",
        f"  GNB {rs['source_channel']:<7}{lock(rs, 'src_version', 'release_source_commit')}",
        f"  上游来源   {rs['author_identity'] or '未知'}  {short(rs['local_source_commit'])}",
        f"  分发范围   {rs['publish'] or '未知'}  基线例外 {rs['baseline_exception'] or '未标记'}",
        f"  Desktop    {lock(d, 'version', 'ref')}",
        f"  Android    {short(a['commit']) if a['commit'] else _unk(a['status'])}",
        f"  iOS        {short(ios['revision']['commit'])}  共享源码入口{ios_root}，实际版本待查构建记录",
        "",
        f"V2 {ch['target_channel']}  ·  候选渠道  {', '.join(ch['acceptable_channels'])}",
        "仅展示渠道范围，未查询线上或判断发布资格。",
        *data["evidence"]["missing"],
        "可在目标工作树执行的检查",
        *(f"  {cmd}" for cmd in data["suggested_commands"]),
    ])


def main(argv: list[str] | None = None, repo_root: Path | None = None) -> int:
    parser = argparse.ArgumentParser(description="MyNet GNB 只读状态检查")
    parser.add_argument("--channel", choices=("dev", "beta", "stable"), default="dev", help="V2 目标渠道（默认 dev）")
    parser.add_argument("--json", action="store_true", dest="as_json", help="输出 JSON（schema_version=1）")
    parser.add_argument("--repo", type=Path, default=repo_root or Path.cwd(),
                        help="指定要检查的本地 GNB 工作树")
    args = parser.parse_args(argv)
    if not args.repo.is_dir():
        parser.error("指定的工作树目录不存在")
    data = collect_status(args.repo, args.channel)
    print(json.dumps(data, ensure_ascii=False, indent=2) if args.as_json else render_text(data))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
