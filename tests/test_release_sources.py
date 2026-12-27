"""Read-only checks for the 1.7.0 transition. Negative cases use private copies."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class SourceContract(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name)
        for name in ("scripts/release-sources.sh", "packages/RELEASE-SOURCES"):
            target = self.path / name
            target.parent.mkdir()
            shutil.copyfile(ROOT / name, target)
        self.lock = self.path / "packages/RELEASE-SOURCES"
        self.git_dir = subprocess.check_output(
            ["git", "-C", str(ROOT), "rev-parse", "--absolute-git-dir"], text=True).strip()

    def verify(self, channel, version, ok):
        result = subprocess.run(
            ["sh", "scripts/release-sources.sh", "verify", channel, version],
            cwd=self.path, env={**os.environ, "GIT_DIR": self.git_dir,
                                "GIT_OPTIONAL_LOCKS": "0"},
            text=True, capture_output=True)
        self.assertEqual(result.returncode == 0, ok, result.stderr)

    def test_managed_and_historical_pins(self):
        self.verify("stable", "v1.7.0.1", True)
        self.verify("beta", "v1.7.0-beta", True)
        self.verify("main", "v1.6.9.2", True)

    def test_wrong_route(self):
        for channel, tag in (("beta", "v1.7.0.1"), ("main", "v1.7.0.1"),
                             ("stable", "v1.7.0-beta"), ("stable", "v1.7.0.2"),
                             ("dev", "v1.7.0.1")):
            with self.subTest(channel=channel, tag=tag):
                self.verify(channel, tag, False)

    def test_exception_is_bound_to_one_snapshot_and_revision(self):
        source = self.lock.read_text()
        row = next(line for line in source.splitlines() if line.startswith("stable|"))
        beta = next(line.split("|") for line in source.splitlines() if line.startswith("beta|"))
        for column, invalid in ((1, "zip-sha256:" + "0"*64), (2, beta[3]), (3, beta[3]),
                                (3, "90ae65c3c9fca5707b03a56aa9117c464d073ee9"),
                                (5, "1.7.0.2"), (6, "absent"), (7, "production"), (8, "none")):
            with self.subTest(column=column):
                fields = row.split("|")
                fields[column] = invalid
                self.lock.write_text(source.replace(row, "|".join(fields)))
                self.verify("stable", "v1.7.0.1", False)

    def test_missing_and_duplicate_rows(self):
        source = self.lock.read_text()
        row = next(line for line in source.splitlines() if line.startswith("stable|"))
        for replacement in ("", row + "\n" + row):
            self.lock.write_text(source.replace(row, replacement))
            self.verify("stable", "v1.7.0.1", False)


if __name__ == "__main__":
    unittest.main()
