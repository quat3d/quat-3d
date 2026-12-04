#!/usr/bin/env python3
"""Checks for .github/actions/cache-restore-retry and where CI uses it (#465).

GitHub's cache service rate-limits restores under load, and
actions/cache/restore reports a refused restore ("(429) Too Many Requests")
only as a warning and a miss. For the caches whose miss is expensive (vcpkg's
binary cache: a cold dependency build of ~47 min on Windows; the showcase's
cooked models: a re-cook of every model) CI restores through a wrapper that
retries a miss up to four times (max-attempts), each retry 1-10 s after the
next minute boundary, where the service's per-minute limit resets (#473),
and annotates the run when every attempt missed. These checks pin the
wrapper's steps and the places that must use it, run its input check and its
wait with stubbed `date` and `sleep`, and walk its step conditions through
each sequence of hits and misses.

Needs PyYAML: without it, exits 77 (a ctest skip) locally and fails on CI.
"""

import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

try:
    import yaml
except ImportError:  # pragma: no cover - the CI images ship PyYAML
    if os.environ.get("CI"):
        sys.exit("ci_cache_restore_retry: PyYAML is missing on CI")
    print("ci_cache_restore_retry: skipped, PyYAML is not installed")
    sys.exit(77)

ROOT = pathlib.Path(__file__).resolve().parents[2]
WRAPPER = ROOT / ".github" / "actions" / "cache-restore-retry" / "action.yml"
SETUP = ROOT / ".github" / "actions" / "setup-build" / "action.yml"
CI = ROOT / ".github" / "workflows" / "ci.yml"
RESTORE = "actions/cache/restore@"
LOCAL = "./.github/actions/cache-restore-retry"


def load(path):
    return yaml.safe_load(path.read_text(encoding="utf-8"))


def all_steps(doc):
    if "runs" in doc:
        yield "setup-build", doc["runs"]["steps"]
    for name, job in doc.get("jobs", {}).items():
        yield name, job.get("steps", [])


def run_bash(script, env=None, path_dir=None):
    """Runs a step's script the way a composite bash step does."""
    full_env = dict(os.environ, **(env or {}))
    if path_dir:
        full_env["PATH"] = f"{path_dir}:{full_env['PATH']}"
    return subprocess.run(["bash", "--noprofile", "--norc", "-e", "-o", "pipefail", "-c", script],
                          env=full_env, capture_output=True, text=True, timeout=30, check=False)


ATTEMPTS = 5


class Wrapper(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.action = load(WRAPPER)
        cls.steps = cls.action["runs"]["steps"]
        cls.restores = [s for s in cls.steps if str(s.get("uses", "")).startswith(RESTORE)]
        cls.waits = [s for s in cls.steps if s.get("name", "").startswith("Wait")]

    def test_identical_restore_attempts(self):
        self.assertEqual([s["id"] for s in self.restores], [f"attempt-{n}" for n in range(1, ATTEMPTS + 1)])
        for step in self.restores:
            self.assertEqual(step["uses"], self.restores[0]["uses"])  # one pinned version
            self.assertEqual(step["with"], {"path": "${{ inputs.path }}", "key": "${{ inputs.key }}",
                                            "restore-keys": "${{ inputs.restore-keys }}"})
        self.assertEqual(self.action["inputs"]["max-attempts"]["default"], str(ATTEMPTS))

    def test_inputs_are_checked_before_anything_is_restored(self):
        check = self.steps[0]
        self.assertEqual(check["name"], "Check inputs")
        self.assertNotIn("if", check)
        for level, maximum, ok in [("warning", "5", True), ("notice", "2", True), ("warning", "3", True),
                                   ("error", "5", False), ("", "5", False), ("warning", "1", False),
                                   ("warning", "6", False), ("warning", "three", False)]:
            result = run_bash(check["run"], {"LEVEL": level, "MAX": maximum})
            self.assertEqual(result.returncode == 0, ok, (level, maximum, result.stdout))
            if not ok:
                self.assertIn("::error title=cache-restore-retry::", result.stdout)

    @unittest.skipUnless(shutil.which("bash"), "needs bash")
    def test_each_retry_waits_for_the_next_rate_limit_window(self):
        # The service's limit resets on the wall-clock minute (run
        # 47043213268: "will reset in 26 s" at :34, "in 6 s" at :54). A
        # fixed back-off of 60 s lands at the same, exhausted, point of the
        # next window; every retry must land 1-10 s after a minute boundary.
        self.assertEqual(len(self.waits), ATTEMPTS - 1)
        for wait in self.waits:
            self.assertEqual(wait["run"], self.waits[0]["run"])
            self.assertEqual(wait["env"]["LABEL"], "${{ inputs.label }}")
        with tempfile.TemporaryDirectory() as scratch:
            stubs = pathlib.Path(scratch)
            delays = set()
            # Every second of the minute: "08" and "09" are invalid octal
            # unless the script forces base 10 (`10#`), and `date` must be
            # asked for exactly the seconds, in UTC (the stub fails on any
            # other arguments, such as `+%M` or `+%s`).
            for now in (f"{n:02d}" for n in range(60)):
                (stubs / "date").write_text(
                    '#!/usr/bin/env bash\n'
                    '[ "$*" = "-u +%S" ] || { echo "unexpected date arguments: $*" >&2; exit 1; }\n'
                    f"echo {now}\n")
                (stubs / "sleep").write_text(f'#!/usr/bin/env bash\necho "$1" > "{stubs}/slept"\n')
                for stub in ("date", "sleep"):
                    (stubs / stub).chmod(0o755)
                for _ in range(3):  # RANDOM jitter
                    result = run_bash(self.waits[0]["run"], {"LABEL": "vcpkg binary cache", "MISSED": "1",
                                                             "MAX": "5"}, stubs)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    delay = int((stubs / "slept").read_text())
                    delays.add((int(now) + delay) % 60)
                    arrival = int(now) + delay
                    self.assertGreater(arrival, 60, (now, delay))
                    self.assertLessEqual(arrival, 70, (now, delay))
                    self.assertIn(f"retrying in {delay} s", result.stdout)
            # Jittered: jobs refused in the same window don't all retry in
            # the same second of the next one.
            self.assertGreater(len(delays), 3, delays)
        # No other waiting in the wrapper.
        others = [s for s in self.steps if s not in self.waits and "sleep" in s.get("run", "")]
        self.assertEqual(others, [])

    def run_sequence(self, matched, max_attempts=ATTEMPTS):
        """The steps whose `if` holds when attempt N restores matched[N-1]
        (a key, or '' for a miss) and max-attempts is max_attempts; a step
        without `if` always runs."""
        outputs, ran = {}, []
        for step in self.steps:
            terms = [t.strip() for t in step.get("if", "").replace("\n", " ").split("&&") if t.strip()]
            holds = True
            for term in terms:
                missed = re.fullmatch(r"steps\.(attempt-\d)\.outputs\.cache-matched-key == ''", term)
                limit = re.fullmatch(r"fromJSON\(inputs\.max-attempts\) >= (\d)", term)
                # Only conjunctions of these two kinds of term are expected.
                self.assertTrue(missed or limit, f"{step.get('name')}: unexpected term {term!r}")
                holds &= outputs.get(missed.group(1), "") == "" if missed else max_attempts >= int(limit.group(1))
            if holds:
                ran.append(step.get("id") or step["name"])
                if step.get("id", "").startswith("attempt-"):
                    outputs[step["id"]] = matched[int(step["id"][-1]) - 1]
        return ran

    def expected(self, last_attempt, report=False):
        ran = ["Check inputs", "attempt-1"]
        for n in range(2, last_attempt + 1):
            ran += [f"Wait for the next rate-limit window ({n - 1})", f"attempt-{n}"]
        return ran + (["Report a cache miss"] if report else [])

    def test_a_hit_stops_the_retries_and_every_miss_is_retried(self):
        for hit in range(1, ATTEMPTS + 1):
            matched = [""] * ATTEMPTS
            matched[hit - 1] = "k"
            self.assertEqual(self.run_sequence(matched), self.expected(hit), hit)
        self.assertEqual(self.run_sequence([""] * ATTEMPTS), self.expected(ATTEMPTS, report=True))

    def test_max_attempts_bounds_the_retries(self):
        for maximum in range(2, ATTEMPTS + 1):
            self.assertEqual(self.run_sequence([""] * ATTEMPTS, maximum), self.expected(maximum, report=True))
        # A key that only a later attempt would find is never reached.
        self.assertEqual(self.run_sequence(["", "", "", "k", ""], 3), self.expected(3, report=True))

    def test_a_final_miss_is_an_annotation_naming_the_cache(self):
        report = next(s for s in self.steps if s.get("name") == "Report a cache miss")
        self.assertIn("::${LEVEL} title=Cache miss (${LABEL})::", report["run"])
        # Workflow-command properties end at ':' or ',': the title has neither.
        title = re.search(r"title=([^:]*)::", report["run"]).group(1)
        self.assertNotIn(",", title)
        self.assertEqual(report["env"]["LABEL"], "${{ inputs.label }}")
        self.assertEqual(report["env"]["COST"], "${{ inputs.miss-cost }}")
        self.assertEqual(report["env"]["LEVEL"], "${{ inputs.miss-level }}")
        self.assertEqual(self.action["inputs"]["miss-level"]["default"], "warning")

    def test_outputs_are_those_of_actions_cache_restore(self):
        # Exact expressions (#473): a hit from any attempt counts, the first
        # matched key wins, and the primary key comes from attempt 1, which
        # always runs. Taken from a skipped attempt, the primary key would
        # be empty and every vcpkg save (`cache-key != ''`) would skip.
        outputs = {name: out["value"] for name, out in self.action["outputs"].items()}
        attempts = range(1, ATTEMPTS + 1)
        self.assertEqual(outputs["cache-hit"], "${{ " + " || ".join(
            f"steps.attempt-{n}.outputs.cache-hit == 'true'" for n in attempts) + " }}")
        self.assertEqual(outputs["cache-matched-key"], "${{ " + " || ".join(
            f"steps.attempt-{n}.outputs.cache-matched-key" for n in attempts) + " }}")
        self.assertEqual(outputs["cache-primary-key"], "${{ steps.attempt-1.outputs.cache-primary-key }}")
        self.assertEqual(outputs["attempts"], "${{ " + " || ".join(
            f"steps.attempt-{n}.outcome != 'skipped' && '{n}'" for n in reversed(attempts) if n > 1) + " || '1' }}")
        # attempt-1 is the one restore without an `if`.
        self.assertNotIn("if", self.restores[0])


class Users(unittest.TestCase):
    def test_vcpkg_binary_cache_restores_through_the_wrapper(self):
        setup = load(SETUP)
        step = next(s for s in setup["runs"]["steps"] if s.get("id") == "vcpkg-cache")
        self.assertEqual(step["uses"], LOCAL)
        self.assertIn(".vcpkg-archives", step["with"]["path"])
        self.assertTrue(step["with"]["label"] and step["with"]["miss-cost"])
        # A vcpkg miss is never expected: it stays a warning, with every
        # retry (a miss costs a cold dependency build, 46-47 min).
        self.assertNotIn("miss-level", step["with"])
        self.assertNotIn("max-attempts", step["with"])
        # ci.yml saves under this key (setup-build's cache-key output).
        self.assertEqual(setup["outputs"]["cache-key"]["value"],
                         "${{ steps.vcpkg-cache.outputs.cache-primary-key }}")

    def test_apt_downloads_restore_through_the_wrapper(self):
        # A refused apt restore made screenshots 3/3 of run 47053770655
        # download every package from a slow mirror: 472 s, against the 600 s
        # install limit, where one retry waits at most 70 s (#473). The
        # install still works after a miss, so it is a notice.
        setup = load(SETUP)
        steps = setup["runs"]["steps"]
        step = next(s for s in steps if s.get("id") == "apt-cache")
        self.assertEqual(step["uses"], LOCAL)
        self.assertEqual(step["with"]["path"], "/var/cache/apt/quat-archives")
        self.assertEqual(step["with"]["max-attempts"], 2)
        self.assertEqual(step["with"]["miss-level"], "notice")
        self.assertTrue(step["with"]["label"] and step["with"]["miss-cost"])
        # The save still uses the key asked for (the wrapper's attempt 1).
        save = next(s for s in steps if s.get("with", {}).get("path") == "/var/cache/apt/quat-archives"
                    and str(s.get("uses", "")).startswith("actions/cache/save@"))
        self.assertEqual(save["with"]["key"], "${{ steps.apt-cache.outputs.cache-primary-key }}")

    def test_no_expensive_cache_is_restored_without_retries(self):
        for doc in (load(SETUP), load(CI)):
            for job, steps in all_steps(doc):
                for step in steps:
                    # Included paths only ("!..." lines exclude).
                    path = [line.strip() for line in str(step.get("with", {}).get("path", "")).splitlines()
                            if not line.strip().startswith("!")]
                    if any(".vcpkg-archives" in p or "polyhaven/*/*.glb" in p or "quat-archives" in p
                           for p in path):
                        if step.get("name", "").startswith("Save"):
                            continue
                        self.assertEqual(step.get("uses"), LOCAL, f"{job}: {step.get('name')}")

    def test_the_cooked_model_restores_use_the_wrapper(self):
        users = [(job, s) for job, steps in all_steps(load(CI)) for s in steps
                 if s.get("uses") == LOCAL]
        # linux-build, linux-tests and linux-shots, plus the jobs that render
        # the same scenes elsewhere (S11.5 phase B): linux-headless and
        # modal-screenshots.
        self.assertEqual(sorted(job for job, _ in users),
                         sorted(["linux-build", "linux-tests", "linux-shots",
                                 "linux-headless", "modal-screenshots"]))
        users = [s for _, s in users]
        for step in users:
            self.assertEqual(step["with"]["label"], "showcase cooked models")
            # Keyed on the quat-cook binary: a cooker change is a genuine,
            # expected miss, so a notice rather than a warning (#473).
            self.assertEqual(step["with"]["miss-level"], "notice")
            # No restore-keys: a genuine miss pays every wait, so fewer.
            self.assertNotIn("restore-keys", step["with"])
            self.assertEqual(step["with"]["max-attempts"], 3)


class Bounded(unittest.TestCase):
    """A restore that stalls (cache service RateLimited or hung) must read as
    a miss, not hold the job until its timeout (#494)."""

    MAX_STEP_MINUTES = 2
    WAIT_SECONDS = 71  # 60 s to the next window + 1 s + up to 10 s jitter

    @staticmethod
    def restores():
        docs = [("ci.yml", load(CI)), ("release.yml", load(CI.with_name("release.yml")))]
        docs += [(p.parent.name, load(p)) for p in (ROOT / ".github" / "actions").glob("*/action.yml")]
        for name, doc in docs:
            for job, steps in all_steps(doc):
                for step in steps:
                    if str(step.get("uses", "")).startswith(RESTORE):
                        yield f"{name}/{job}: {step.get('name')}", step

    def test_every_restore_is_time_limited_and_degrades_to_a_miss(self):
        found = list(self.restores())
        self.assertGreaterEqual(len(found), 16, "restore steps not found: the check would pass vacuously")
        for where, step in found:
            self.assertIs(step.get("continue-on-error"), True, f"{where}: a failed restore must read as a miss")
            if where.split("/")[0] in ("ci.yml", "release.yml"):
                limit = step.get("timeout-minutes")
                self.assertIsInstance(limit, int, f"{where}: no timeout-minutes")
                self.assertTrue(0 < limit <= self.MAX_STEP_MINUTES, f"{where}: timeout-minutes {limit}")
            else:
                # Composite steps reject timeout-minutes ("Unexpected value",
                # run 47145529357): the cache action's own download bound.
                self.assertNotIn("timeout-minutes", step, where)
                bound = int(step.get("env", {}).get("SEGMENT_DOWNLOAD_TIMEOUT_MINS", 0))
                self.assertTrue(0 < bound <= self.MAX_STEP_MINUTES, f"{where}: download bound {bound}")

    def test_the_showcase_wrapper_calls_are_bounded_by_their_worst_case(self):
        calls = [s for _, steps in all_steps(load(CI)) for s in steps if s.get("uses") == LOCAL]
        # The five cooked-model restores (see test_the_cooked_model_restores_use_the_wrapper).
        self.assertEqual(len(calls), 5)
        for step in calls:
            self.assertIs(step.get("continue-on-error"), True)
            worst = 3 * self.MAX_STEP_MINUTES + 2 * self.WAIT_SECONDS / 60
            self.assertGreater(step["timeout-minutes"], worst)
            self.assertLessEqual(step["timeout-minutes"], 15)

    def test_the_wrappers_worst_case_fits_the_arithmetic_in_its_description(self):
        action = load(WRAPPER)
        attempt = int(next(s for s in action["runs"]["steps"] if s.get("id") == "attempt-1")["env"]["SEGMENT_DOWNLOAD_TIMEOUT_MINS"])
        worst = {n: n * attempt + (n - 1) * self.WAIT_SECONDS / 60 for n in range(2, ATTEMPTS + 1)}
        # The description states 14.7 / 8.4 / 5.2 min for 5 / 3 / 2 attempts.
        self.assertAlmostEqual(worst[5], 14.7, delta=0.1)
        self.assertAlmostEqual(worst[3], 8.4, delta=0.1)
        self.assertAlmostEqual(worst[2], 5.2, delta=0.1)
        for figure in ("14.7 min", "8.4 min", "5.2 min"):
            self.assertIn(figure, action["description"])
        self.assertLess(worst[ATTEMPTS], 20)


if __name__ == "__main__":
    unittest.main()
