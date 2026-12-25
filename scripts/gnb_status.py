#!/usr/bin/env python3
"""Repository entry point for the portable gnb-manager skill."""
from pathlib import Path
from runpy import run_path

if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    tool = run_path(str(root / "skills/gnb-manager/scripts/gnb_status.py"))
    raise SystemExit(tool["main"](repo_root=root))
