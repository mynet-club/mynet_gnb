import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]


class Workflow(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.repo = Path(tmp.name) / "repo"
        self.repo.mkdir()
        self.archive = self.repo.parent / "author build.zip"
        self.cmd("git", "init", "-q", "-b", "main")
        self.cmd("git", "config", "user.email", "test@example.invalid")
        self.cmd("git", "config", "user.name", "Test")
        self.files = {p: "original\n" for p in (
            "src/gnb_core.c", "src/gnb.h", "Makefile.inc", "version", "LICENSE", "libs/a", "old")}
        for p, text in self.files.items():
            file = self.repo / p
            file.parent.mkdir(exist_ok=True)
            file.write_text(text)
        self.commit()
        self.cmd("git", "branch", "vendor/dev")
        for p in ("Makefile", "scripts/upstream.py", ".githooks/guard.sh"):
            (self.repo / p).parent.mkdir(exist_ok=True)
            shutil.copy(ROOT / p, self.repo / p)
        (self.repo / "src/gnb.h").write_text("product\n")
        self.commit()
        self.main = self.rev("main")
        self.old = self.rev("vendor/dev")

    def cmd(self, *args, fail=False, **kwargs):
        env = {k: v for k, v in os.environ.items() if not k.startswith(("GIT_", "MAKE"))
               and k not in ("FILE", "SOURCE", "ALLOW_DELETE", "FROM_INTEGRATION")}
        result = subprocess.run(args, cwd=self.repo, text=True, env=dict(env, **kwargs),
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        self.assertEqual(result.returncode != 0, fail, result.stdout)
        return result.stdout.strip()

    def commit(self):
        self.cmd("git", "add", ".")
        self.cmd("git", "commit", "-qm", "fixture")

    def rev(self, name):
        return self.cmd("git", "rev-parse", name)

    def snapshot(self, **kwargs):
        with zipfile.ZipFile(self.archive, "w") as z:
            for p, text in self.files.items():
                z.writestr("opengnb/" + p, text)
        return self.cmd("make", "upstream-import", FILE=str(self.archive), **kwargs)

    def test_modified_translation_still_checked(self):
        self.files["gnb_config/i18n/en.sh"] = 'T3_LBL_PA' + 'SSCODE="' + 'x'*16 + '"\n'
        self.assertIn("A1", self.snapshot(fail=True))
        self.assertEqual(self.rev("vendor/dev"), self.old)

    def test_merge(self):
        self.files["version"] = "next\n"
        self.snapshot()
        new = self.rev("vendor/dev")
        self.assertEqual(self.rev("vendor/dev^"), self.old)
        self.assertIn("ZIP-SHA256", self.cmd("git", "log", "-1", "--format=%B", new))
        self.snapshot()
        self.assertEqual(new, self.rev("vendor/dev"))
        self.cmd("make", "upstream-diff")
        self.assertEqual(self.rev("HEAD"), self.main)
        self.cmd("make", "upstream-merge")
        self.assertEqual(self.rev("MERGE_HEAD"), new)
        self.assertEqual(self.rev("main"), self.main)
        self.cmd("git", "commit", "-qm", "integrate")
        self.cmd("git", "switch", "main")
        self.cmd("git", "merge", "--ff-only", "integration/opengnb-" + new[:12])
        self.assertIn("已合入", self.cmd("make", "upstream-diff"))
        self.assertEqual((self.repo / "src/gnb.h").read_text(), "product\n")

    def test_next_snapshot_before_main_merge(self):
        self.files["version"] = "dev1\n"
        self.snapshot()
        first = self.rev("vendor/dev")
        self.cmd("make", "upstream-merge", FROM_INTEGRATION="1", fail=True)
        self.cmd("make", "upstream-merge")
        self.cmd("git", "commit", "-qm", "first dev")
        previous = self.rev("HEAD")
        self.files["version"] = "dev2\n"
        self.snapshot()
        second = self.rev("vendor/dev")
        preview = self.cmd("make", "upstream-diff", FROM_INTEGRATION="1")
        self.assertIn("base " + first[:12], preview)
        self.cmd("make", "upstream-merge", FROM_INTEGRATION="1")
        self.assertEqual(self.rev("MERGE_HEAD"), second)
        self.assertEqual(self.rev("HEAD"), previous)
        self.assertEqual(self.rev("main"), self.main)
        self.cmd("git", "merge", "--abort")
        self.assertEqual(self.rev("HEAD"), previous)

    def test_conflict(self):
        self.files["src/gnb.h"] = "author\n"
        self.snapshot()
        self.assertIn("CONFLICT", self.cmd("make", "upstream-diff", fail=True))
        self.assertEqual("", self.cmd("git", "status", "--porcelain"))
        self.cmd("make", "upstream-merge", fail=True)
        self.assertIn("UU src/gnb.h", self.cmd("git", "status", "--porcelain"))
        self.cmd("git", "merge", "--abort")
        self.assertEqual(self.rev("HEAD"), self.main)

    def test_checks(self):
        self.files["../escape"] = "bad"
        self.snapshot(fail=True)
        del self.files["../escape"]
        del self.files["old"]
        self.snapshot(fail=True)
        self.assertEqual(self.rev("vendor/dev"), self.old)
        self.snapshot(ALLOW_DELETE="1")
        self.assertNotIn("old", self.cmd("git", "ls-tree", "--name-only", "vendor/dev").splitlines())
        self.files["old"] = "original\n"
        self.snapshot(fail=True)
        (self.repo / "untracked").touch()
        self.cmd("make", "upstream-merge", fail=True)
        self.assertEqual(self.rev("HEAD"), self.main)


if __name__ == "__main__":
    unittest.main()
