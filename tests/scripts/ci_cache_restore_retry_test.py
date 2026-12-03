#!/usr/bin/env python3
"""Checks for .github/actions/cache-restore-retry and where CI uses it (#465).

GitHub's cache service rate-limits restores under load, and
actions/cache/restore reports a refused restore ("(429) Too Many Requests")
only as a warning and a miss. For the caches whose miss is expensive (vcpkg's
binary cache: a cold dependency build of ~47 min on Windows; the showcase's
cooked models: a re-cook of every model) CI restores through a wrapper that
retries a miss twice, 20 s and then 60 s later, and warns when every attempt
missed. These checks pin the wrapper's steps and the places that must use it,
and walk its step conditions through each sequence of hits and misses.

Needs PyYAML: without it, exits 77 (a ctest skip) locally and fails on CI.
"""

import os
import pathlib
import re
import sys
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


class Wrapper(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.action = load(WRAPPER)
        cls.steps = cls.action["runs"]["steps"]
        cls.restores = [s for s in cls.steps if str(s.get("uses", "")).startswith(RESTORE)]

    def test_three_identical_restore_attempts(self):
        self.assertEqual([s["id"] for s in self.restores], ["attempt-1", "attempt-2", "attempt-3"])
        for step in self.restores:
            self.assertEqual(step["uses"], self.restores[0]["uses"])  # one pinned version
            self.assertEqual(step["with"], {"path": "${{ inputs.path }}", "key": "${{ inputs.key }}",
                                            "restore-keys": "${{ inputs.restore-keys }}"})

    def test_waits_back_off_between_attempts(self):
        sleeps = [int(m) for s in self.steps for m in re.findall(r"\bsleep (\d+)", s.get("run", ""))]
        self.assertEqual(sleeps, [20, 60])

    def run_sequence(self, matched):
        """The steps whose `if` holds when attempt N restores matched[N-1]
        (a key, or '' for a miss); a step without `if` always runs."""
        outputs, ran = {}, []
        for step in self.steps:
            condition = step.get("if", "")
            terms = re.findall(r"steps\.(attempt-\d)\.outputs\.cache-matched-key == ''", condition)
            # Only conjunctions of "attempt N missed" are expected here.
            self.assertEqual(condition.replace("\n", " ").count("&&"), max(len(terms) - 1, 0), condition)
            if all(outputs.get(t, "") == "" for t in terms):
                ran.append(step.get("id") or step["name"])
                if step.get("id", "").startswith("attempt-"):
                    outputs[step["id"]] = matched[int(step["id"][-1]) - 1]
        return ran

    def test_a_hit_stops_the_retries_and_every_miss_is_retried(self):
        self.assertEqual(self.run_sequence(["k", "", ""]), ["attempt-1"])
        self.assertEqual(self.run_sequence(["", "k", ""]),
                         ["attempt-1", "Wait before retrying", "attempt-2"])
        self.assertEqual(self.run_sequence(["", "", "k"]),
                         ["attempt-1", "Wait before retrying", "attempt-2",
                          "Wait before the last retry", "attempt-3"])
        self.assertEqual(self.run_sequence(["", "", ""]),
                         ["attempt-1", "Wait before retrying", "attempt-2",
                          "Wait before the last retry", "attempt-3", "Report a cache miss"])

    def test_a_final_miss_is_a_warning_naming_the_cache(self):
        report = next(s for s in self.steps if s.get("name") == "Report a cache miss")
        self.assertIn("::${LEVEL} title=Cache miss (${LABEL})::", report["run"])
        # Workflow-command properties end at ':' or ',': the title has neither.
        title = re.search(r"title=([^:]*)::", report["run"]).group(1)
        self.assertNotIn(",", title)
        self.assertEqual(report["env"]["LABEL"], "${{ inputs.label }}")
        self.assertEqual(report["env"]["COST"], "${{ inputs.miss-cost }}")

    def test_outputs_are_those_of_actions_cache_restore(self):
        # Exact expressions (#473): a hit from any attempt counts, the first
        # matched key wins, and the primary key comes from attempt 1, which
        # always runs. Taken from a skipped attempt, the primary key would
        # be empty and every vcpkg save (`cache-key != ''`) would skip.
        outputs = {name: out["value"] for name, out in self.action["outputs"].items()}
        self.assertEqual(outputs["cache-hit"],
                         "${{ steps.attempt-1.outputs.cache-hit == 'true' || "
                         "steps.attempt-2.outputs.cache-hit == 'true' || "
                         "steps.attempt-3.outputs.cache-hit == 'true' }}")
        self.assertEqual(outputs["cache-matched-key"],
                         "${{ steps.attempt-1.outputs.cache-matched-key || "
                         "steps.attempt-2.outputs.cache-matched-key || "
                         "steps.attempt-3.outputs.cache-matched-key }}")
        self.assertEqual(outputs["cache-primary-key"], "${{ steps.attempt-1.outputs.cache-primary-key }}")
        # attempt-1 is the one restore without an `if`.
        self.assertNotIn("if", self.restores[0])

    def test_a_final_miss_is_a_warning_unless_the_caller_expects_misses(self):
        self.assertEqual(self.action["inputs"]["miss-level"]["default"], "warning")
        report = next(s for s in self.steps if s.get("name") == "Report a cache miss")
        self.assertEqual(report["env"]["LEVEL"], "${{ inputs.miss-level }}")
        self.assertIn('echo "::${LEVEL} title=', report["run"])
        # Anything but warning or notice is refused, not emitted as a command.
        self.assertIn("warning|notice) ;;", report["run"])
        self.assertIn("exit 1", report["run"])


class Users(unittest.TestCase):
    def test_vcpkg_binary_cache_restores_through_the_wrapper(self):
        setup = load(SETUP)
        step = next(s for s in setup["runs"]["steps"] if s.get("id") == "vcpkg-cache")
        self.assertEqual(step["uses"], LOCAL)
        self.assertIn(".vcpkg-archives", step["with"]["path"])
        self.assertTrue(step["with"]["label"] and step["with"]["miss-cost"])
        # A vcpkg miss is never expected: it stays a warning.
        self.assertNotIn("miss-level", step["with"])
        # ci.yml saves under this key (setup-build's cache-key output).
        self.assertEqual(setup["outputs"]["cache-key"]["value"],
                         "${{ steps.vcpkg-cache.outputs.cache-primary-key }}")

    def test_no_expensive_cache_is_restored_without_retries(self):
        for doc in (load(SETUP), load(CI)):
            for job, steps in all_steps(doc):
                for step in steps:
                    # Included paths only ("!..." lines exclude).
                    path = [line.strip() for line in str(step.get("with", {}).get("path", "")).splitlines()
                            if not line.strip().startswith("!")]
                    if any(".vcpkg-archives" in p or "polyhaven/*/*.glb" in p for p in path):
                        if step.get("name", "").startswith("Save"):
                            continue
                        self.assertEqual(step.get("uses"), LOCAL, f"{job}: {step.get('name')}")

    def test_the_cooked_model_restores_use_the_wrapper(self):
        users = [s for _, steps in all_steps(load(CI)) for s in steps if s.get("uses") == LOCAL]
        self.assertEqual(len(users), 3)
        for step in users:
            self.assertEqual(step["with"]["label"], "showcase cooked models")
            # Keyed on the quat-cook binary: a cooker change is a genuine,
            # expected miss, so a notice rather than a warning (#473).
            self.assertEqual(step["with"]["miss-level"], "notice")


if __name__ == "__main__":
    unittest.main()
