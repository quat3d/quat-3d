#!/usr/bin/env python3
"""apt in CI can't hang a job (#470).

`apt-get update` on the runner's Ubuntu mirror hung twice until a 75-min job
timeout, ejecting a PR from the merge queue: apt has no overall time limit,
and a mirror that keeps a connection open without progress never fails, so
setup-build's fallback to archive.ubuntu.com never ran. These checks:

- every apt-get invocation under .github/ runs under `timeout` with
  per-connection timeouts (Acquire::http(s)::Timeout) and retries;
- nothing calls the interactive `apt` front end;
- setup-build's install step, run for real against stub `sudo` / `apt-get` /
  `dpkg` in a scratch tree, turns a hanging mirror into the fallback within
  its time limit and installs from archive.ubuntu.com.

Needs PyYAML: without it, exits 77 (a ctest skip) locally and fails on CI.
"""

import os
import pathlib
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import unittest

try:
    import yaml
except ImportError:  # pragma: no cover - the CI images ship PyYAML
    if os.environ.get("CI"):
        sys.exit("ci_apt_timeouts: PyYAML is missing on CI")
    print("ci_apt_timeouts: skipped, PyYAML is not installed")
    sys.exit(77)

ROOT = pathlib.Path(__file__).resolve().parents[2]
GITHUB = ROOT / ".github"
SETUP = GITHUB / "actions" / "setup-build" / "action.yml"


def run_scripts():
    """(file, step name, script) for every `run:` under .github/."""
    for path in sorted(GITHUB.rglob("*.yml")):
        doc = yaml.safe_load(path.read_text(encoding="utf-8")) or {}
        steps = list(doc.get("runs", {}).get("steps", []) if isinstance(doc.get("runs"), dict) else [])
        for job in (doc.get("jobs") or {}).values():
            steps += job.get("steps", [])
        for step in steps:
            if "run" in step:
                yield path.relative_to(ROOT), step.get("name", "?"), step["run"]


def logical_lines(script):
    """Lines with backslash continuations joined and comments dropped."""
    joined = re.sub(r"\\\n\s*", " ", script)
    for line in joined.splitlines():
        line = line.split("#", 1)[0] if not line.lstrip().startswith("echo") else line
        if line.strip():
            yield line


class Static(unittest.TestCase):
    def test_every_apt_get_has_a_time_limit_and_retries(self):
        found = 0
        for path, step, script in run_scripts():
            for line in logical_lines(script):
                if not re.search(r"\bapt-get\b", line) or line.lstrip().startswith("echo"):
                    continue
                found += 1
                where = f"{path}: {step}: {line.strip()}"
                # --kill-after: apt blocks some signals while dpkg runs, so
                # SIGTERM alone may not end it (#473).
                self.assertRegex(line, r"\btimeout --kill-after=[1-9]\d* (\"\$limit\"|[1-9]\d*) [^|;&]*\bapt-get\b", where)
                # GNU timeout treats a duration of 0 as no limit.
                self.assertNotRegex(line, r"\btimeout\b[^|;&]*\s0[smhd]?\s", where)
                for option in ("Acquire::Retries=", "Acquire::http::Timeout=", "Acquire::https::Timeout="):
                    self.assertIn(option, line, where)
        self.assertGreater(found, 0, "no apt-get found: the check would pass vacuously")

    def test_every_apt_get_wrapper_call_has_a_nonzero_limit(self):
        # setup-build's apt_get <seconds> <args...> passes its first argument
        # to `timeout`: 0 there would mean no limit at all.
        found = 0
        for path, step, script in run_scripts():
            for line in logical_lines(script):
                for call in re.finditer(r"\bapt_get\s+(\S+)", line):
                    found += 1
                    self.assertRegex(call.group(1), r"^[1-9]\d*$", f"{path}: {step}: {line.strip()}")
        self.assertGreater(found, 0, "no apt_get call found: the check would pass vacuously")

    def test_every_dpkg_that_changes_packages_has_a_time_limit(self):
        # dpkg --configure / --install run maintainer scripts, which can
        # hang (the repair after a killed install, #473). Queries such as
        # --print-architecture return at once and are not limited.
        found = 0
        for path, step, script in run_scripts():
            for line in logical_lines(script):
                if not re.search(r"\bdpkg\s+(--configure|-i\b|--install|-r\b|--remove|--purge)", line):
                    continue
                found += 1
                self.assertRegex(line, r"\btimeout --kill-after=[1-9]\d* [1-9]\d* dpkg\b",
                                 f"{path}: {step}: {line.strip()}")
        self.assertGreater(found, 0, "no dpkg repair found: the check would pass vacuously")

    def test_no_apt_front_end(self):
        for path, step, script in run_scripts():
            for line in logical_lines(script):
                self.assertNotRegex(line, r"(^|[;&|]\s*|sudo\s+)apt\s+(update|install|upgrade)\b",
                                    f"{path}: {step}: use apt-get (scriptable, stable output)")


def install_step():
    steps = yaml.safe_load(SETUP.read_text(encoding="utf-8"))["runs"]["steps"]
    return next(s for s in steps if s.get("id") == "apt-install")["run"]


@unittest.skipUnless(shutil.which("timeout") and shutil.which("bash"), "needs coreutils timeout and bash")
class HangingMirror(unittest.TestCase):
    """The install step against a mirror that hangs: stubs on PATH, every
    absolute path the step touches moved under a scratch root, and the time
    limits shortened to seconds."""

    def setUp(self):
        self.root = pathlib.Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.root)
        bin_dir = self.root / "bin"
        bin_dir.mkdir()
        sources = self.root / "etc/apt/sources.list.d"
        sources.mkdir(parents=True)
        (sources / "ubuntu.sources").write_text(
            "Types: deb\nURIs: http://azure.archive.ubuntu.com/ubuntu/\nSuites: noble\n")
        (self.root / "log").touch()
        stubs = {
            # sudo: run the command as is (and let `chown _apt` pass).
            "sudo": 'if [ "$1" = chown ]; then exit 0; fi\nexec "$@"\n',
            # apt-get: hangs while the sources name the runner's mirror.
            "apt-get": f'echo "apt-get $*" >> "{self.root}/log"\n'
                       f'if grep -q azure "{sources}/ubuntu.sources"; then sleep 600; fi\n'
                       'exit 0\n',
            "dpkg": f'echo "dpkg $*" >> "{self.root}/log"\n',
        }
        for name, body in stubs.items():
            path = bin_dir / name
            path.write_text("#!/usr/bin/env bash\n" + body)
            path.chmod(0o755)
        script = install_step()
        script = script.replace("/etc/apt", str(self.root / "etc/apt"))
        script = script.replace("/var/cache/apt/quat-archives", str(self.root / "cache"))
        # Seconds instead of minutes; the structure under test is unchanged.
        script = re.sub(r"--kill-after=\d+", "--kill-after=1", script)
        script = re.sub(r"apt_get (\d+) ", lambda m: "apt_get 2 ", script)
        self.assertIn("apt_get 2 update", script)
        self.script = script
        summary = self.root / "summary"
        summary.touch()
        self.env = dict(os.environ, PATH=f"{bin_dir}:{os.environ['PATH']}", PACKAGES="clang ninja-build",
                        GITHUB_STEP_SUMMARY=str(summary), GITHUB_OUTPUT=str(self.root / "output"))

    def test_a_hanging_mirror_falls_back_instead_of_holding_the_job(self):
        start = time.monotonic()
        # Its own process group: if the step does hang, the stub's sleep is
        # killed with it instead of outliving the test.
        proc = subprocess.Popen(["bash", "-e", "-o", "pipefail", "-c", self.script], env=self.env,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                                start_new_session=True)
        try:
            stdout, stderr = proc.communicate(timeout=60)
        except subprocess.TimeoutExpired:
            os.killpg(proc.pid, signal.SIGKILL)
            proc.communicate()
            self.fail("the install step hung on the stalled mirror: no time limit cut it short")
        result = subprocess.CompletedProcess(proc.args, proc.returncode, stdout, stderr)
        elapsed = time.monotonic() - start
        log = (self.root / "log").read_text()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertLess(elapsed, 30, "the hang was not cut short")
        self.assertIn("timed out on the runner's mirror", result.stdout)
        self.assertIn("archive.ubuntu.com", (self.root / "etc/apt/sources.list.d/ubuntu.sources").read_text())
        self.assertIn("dpkg --configure -a", log)
        calls = [line for line in log.splitlines() if line.startswith("apt-get")]
        self.assertEqual([c.split()[-1] if "update" in c else "install" for c in calls if "autoclean" not in c],
                         ["update", "update", "install"], log)
        self.assertTrue(all("Acquire::http::Timeout=30" in c for c in calls), log)


if __name__ == "__main__":
    unittest.main()
