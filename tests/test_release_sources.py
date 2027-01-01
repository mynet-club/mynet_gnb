"""Read-only checks for the public beta 1.7.0-beta-rc.5 candidate. Negative cases use private copies."""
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

    def test_only_beta_active(self):
        self.verify("beta", "v1.7.0-beta-rc.5", True)
        self.verify("main", "v1.6.9.2", True)
        for channel in ("stable", "beta", "main", "dev"):
            for tag in ("v1.7.0-beta-rc.3", "v1.7.0-beta-rc.4", "v1.7.0.1", "v1.7.0", "v1.7.0.1-beta", "v1.7.0-beta", "v1.7.0.2-beta",
                        "v1.7.1-beta", "v1.7.1", "v1.7.0-beta-rc.5-beta"):
                self.verify(channel, tag, False)
        self.verify("stable", "v1.7.0-beta-rc.5", False)

    def test_reject_changed_beta_contract(self):
        text = self.lock.read_text()
        row = next(line for line in text.splitlines() if line.startswith("beta|"))
        for column, invalid in ((1, "zip-sha256:" + "0"*64), (3, "a2a4abd06ffd749605dadf396312fc35970de7ce"),
                                (5, "1.7.0.1"), (6, "absent"), (7, "production"), (7, "internal"), (7, "stable"), (8, "initial-1.7.0")):
            with self.subTest(column=column):
                fields = row.split("|")
                fields[column] = invalid
                self.lock.write_text(text.replace(row, "|".join(fields)))
                self.verify("beta", "v1.7.0-beta-rc.5", False)
        for replacement in ("", row + "\n" + row):
            self.lock.write_text(text.replace(row, replacement))
            self.verify("beta", "v1.7.0-beta-rc.5", False)


if __name__ == "__main__":
    unittest.main()
