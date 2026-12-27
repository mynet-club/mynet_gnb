"""Exercise the read-only CLI against local fixtures, never the real product locks."""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "scripts/gnb_status.py"
SHA = "a" * 40


class StatusTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.repo = self.root / "gnb"
        self.repo.mkdir()

    def write(self, path, content):
        path = self.root / path
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(content, encoding="utf-8")

    def run_cli(self, *args):
        return subprocess.check_output(
            [sys.executable, str(SCRIPT), "--repo", str(self.repo), *args], text=True)

    def status(self, *args):
        return json.loads(self.run_cli("--json", *args))

    def git(self, *args):
        subprocess.run(["git", "-C", str(self.repo), "-c", "user.name=Test",
                        "-c", "user.email=test@example.com", "-c", "commit.gpgsign=false",
                        "-c", "core.hooksPath=/dev/null", *args], check=True, capture_output=True)

    def test_readonly(self):
        self.git("init")
        self.git("symbolic-ref", "HEAD", "refs/heads/main")
        self.write("gnb/version", "1.7.0")
        self.git("add", "version")
        self.git("commit", "-m", "fixture")
        self.git("branch", "vendor/dev")
        self.git("update-ref", "refs/remotes/upstream/master", "HEAD")

        def snapshot():
            return {p: p.stat().st_mtime_ns for p in self.root.rglob("*") if p.is_file()}

        before = snapshot()
        g = self.status()["git"]
        self.assertEqual(before, snapshot())
        self.assertTrue(g["clean"])
        self.assertEqual(g["branch"], "main")
        self.assertEqual(set(g["refs"].values()), {g["head"]})
        self.write("gnb/new", "change")
        self.assertFalse(self.status()["git"]["clean"])
        self.git("checkout", "--detach")
        self.assertIn("detached", self.status()["git"]["branch"])

    def test_sources(self):
        self.write("gnb/version", "1.7.0.1-dev.1")
        self.write("gnb/packages/RELEASE-SOURCES",
                   f"# locks\nchannel|src_version|release_source_commit\nmain|1.6.9.2|{SHA}\n")
        self.write("mynet_desktop/release-lock.json",
                   json.dumps({"gnb": {"version": "1.6.9", "ref": SHA, "commit": SHA[:7]}}))
        self.write("mynet_android/gnb.revision", SHA)
        self.write("mynet_ios/scripts/build_gnb_ios.sh", 'GNB_DIR="$MYNET_GNB_ROOT"')
        data = self.status()
        self.assertEqual(data["schema_version"], 1)
        self.assertEqual(data["version"]["value"], "1.7.0.1-dev.1")
        self.assertEqual(data["release_source"]["src_version"], "1.6.9.2")
        self.assertTrue(all(c["status"] == "ok" for c in data["consumers"].values()))
        self.assertTrue(data["consumers"]["ios"]["supports_mynet_gnb_root"])
        self.assertFalse(data["evidence"]["collected"])
        self.assertIn("1.6.9.2", self.run_cli())

    def test_unknown(self):
        data = self.status()
        self.assertIsNone(data["git"]["clean"])
        self.assertEqual(data["release_source"]["status"], "missing")
        self.assertIn("未知", self.run_cli())

    def test_invalid(self):
        self.write("gnb/version", "invalid")
        self.write("gnb/packages/RELEASE-SOURCES", "broken")
        self.write("mynet_android/gnb.revision", "abc")
        self.write("mynet_ios/scripts/build_gnb_ios.sh", "# MYNET_GNB_ROOT")
        for value in ("{", json.dumps({"gnb": {"version": "1.6.9", "ref": SHA, "commit": "bbbbbbb"}})):
            self.write("mynet_desktop/release-lock.json", value)
            data = self.status()
            c = data["consumers"]
            for entry in (data["version"], data["release_source"], c["desktop"], c["android"]):
                self.assertEqual(entry["status"], "invalid")
            self.assertFalse(c["ios"]["supports_mynet_gnb_root"])

    def test_portable_beta(self):
        skill = SCRIPT.parents[1] / "skills/gnb-manager/scripts/gnb_status.py"
        out = subprocess.check_output([sys.executable, str(skill), "--channel", "beta", "--json"],
                                      cwd=self.repo, text=True)
        data = json.loads(out)
        self.assertEqual(data, self.status("--channel", "beta"))
        self.assertFalse(data["evidence"]["collected"])
        self.assertIn("make -C tests check-forwarding", data["suggested_commands"])
        self.assertEqual(len(data["evidence"]["missing"]), 4)

    def test_channels(self):
        for i, channel in enumerate(("dev", "beta", "stable")):
            data = self.status("--channel", channel)
            self.assertEqual(data["channel"]["acceptable_channels"], ["dev", "beta", "stable"][i:])
            self.assertEqual(data["release_source"]["source_channel"],
                             "main" if channel == "dev" else channel)

    def test_managed_source_is_not_the_device_fallback(self):
        path = "gnb/packages/RELEASE-SOURCES"
        legacy = f"channel|src_version|release_source_commit|baseline_exception\nmain|1.6.9.2|{SHA}|\n"
        self.write(path, legacy)
        self.assertEqual(self.status("--channel", "stable")["release_source"]["source_channel"], "main")
        beta = self.status("--channel", "beta")
        self.assertEqual(beta["release_source"]["status"], "missing")
        self.assertIsNone(beta["release_source"]["release_source_commit"])
        self.assertEqual(beta["channel"]["acceptable_channels"], ["beta", "stable"])
        both = legacy + f"beta|1.7.0|{'b'*40}|\nstable|1.7.0.1|{'c'*40}|initial-1.7.0\n"
        self.write(path, both)
        self.write("mynet_ios/gnb.revision", "b"*40)
        for channel, sha in (("stable", "c"*40), ("beta", "b"*40)):
            data = self.status("--channel", channel)
            self.assertEqual(data["channel"]["source_channel"], channel)
            self.assertEqual(data["release_source"]["release_source_commit"], sha)
            self.assertEqual(data["consumers"]["ios"]["revision"]["commit"], "b"*40)
        self.assertIn("initial-1.7.0", self.run_cli("--channel", "stable"))
        for bad in (both + f"stable|1.7.0.1|{SHA}|\n", both.replace("c"*40, "UNSET")):
            self.write(path, bad)
            self.assertEqual(self.status("--channel", "stable")["release_source"]["status"], "invalid")


if __name__ == "__main__":
    unittest.main()
