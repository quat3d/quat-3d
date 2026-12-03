#!/usr/bin/env python3
"""A partial re-run ("re-run failed jobs") must find the artifacts of the jobs
it does not re-run (.github/workflows/ci.yml).

Artifacts are named per run attempt, and a job re-run in attempt 2 used to
download `<name>-${{ github.run_attempt }}`, i.e. `linux-game-2`, which the
build job (not re-run) never uploaded: every partial re-run of a screenshot
failure failed (#425, #419). And the merge read only the current attempt's
shard results, so it dropped the shards that had passed in attempt 1. This
test reads the workflow and pins the rules:

- no download names the current attempt: a consumer downloads the name its
  producer's job outputs, or a pattern;
- the shards download linux-build's `game` output, never an empty name;
- shard results are named per shard, then attempt, and the merge reads each
  shard's newest attempt (scripts/ci_shard_attempts.py, self-tested).

Needs PyYAML: without it, exits 77 (a ctest skip) locally and fails on CI.
"""

import os
import pathlib
import subprocess
import sys
import unittest

try:
    import yaml
except ImportError:
    yaml = None

ROOT = pathlib.Path(__file__).resolve().parents[2]
CI_YML = ROOT / ".github" / "workflows" / "ci.yml"


def steps_using(jobs, action):
    for job_name, job in jobs.items():
        for step in job.get("steps", []):
            if str(step.get("uses", "")).startswith(action):
                yield job_name, step


class RerunArtifacts(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.jobs = yaml.safe_load(CI_YML.read_text(encoding="utf-8"))["jobs"]

    def test_no_download_names_the_current_attempt(self):
        for job, step in steps_using(self.jobs, "actions/download-artifact"):
            with_ = step.get("with", {})
            for key in ("name", "pattern"):
                self.assertNotIn("run_attempt", str(with_.get(key, "")),
                                 f"{job}: {step.get('name')}: downloads by the current attempt; "
                                 "a partial re-run won't find a job it didn't re-run")

    def test_shards_download_the_game_linux_build_uploaded(self):
        build = self.jobs["linux-build"]
        self.assertIn("steps.upload-game.outcome == 'success'", build["outputs"]["game"])
        self.assertIn("github.run_attempt", build["outputs"]["game"])
        upload = next(s for s in build["steps"] if s.get("id") == "upload-game")
        self.assertEqual(upload["with"]["name"], "linux-game-${{ github.run_attempt }}")
        shards = self.jobs["linux-shots"]
        self.assertIn("linux-build", shards["needs"])
        download = next(s for s in shards["steps"] if s.get("id") == "game")
        self.assertEqual(download["with"]["name"], "${{ needs.linux-build.outputs.game }}")
        # An empty name downloads every artifact of the run.
        self.assertIn("needs.linux-build.outputs.game != ''", download["if"])

    def test_merge_reads_each_shards_newest_attempt(self):
        upload = next(s for _, s in steps_using({"linux-shots": self.jobs["linux-shots"]},
                                                "actions/upload-artifact")
                      if "shard" in str(s.get("with", {}).get("name", "")))
        self.assertEqual(upload["with"]["name"],
                         "linux-screenshots-shard-${{ strategy.job-index }}-${{ github.run_attempt }}")
        merge = self.jobs["linux-screenshots"]
        download = next(s for _, s in steps_using({"linux-screenshots": merge},
                                                  "actions/download-artifact"))
        self.assertEqual(download["with"]["pattern"], "linux-screenshots-shard-*")
        run = next(s["run"] for s in merge["steps"] if s.get("name") == "Merge the shards")
        self.assertIn("scripts/ci_shard_attempts.py --min-attempt", run)
        self.assertIn("needs.linux-build.outputs.game", run)
        self.assertIn("linux-build", merge["needs"])

    def test_attempt_picker(self):
        r = subprocess.run([sys.executable, str(ROOT / "scripts" / "ci_shard_attempts.py"),
                            "--self-test"], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)


if __name__ == "__main__":
    if yaml is None:
        # On CI a missing PyYAML must not switch the guard off unnoticed.
        if os.environ.get("GITHUB_ACTIONS") == "true":
            print("ci_rerun_artifacts: PyYAML is not installed on this CI runner", file=sys.stderr)
            sys.exit(1)
        print("ci_rerun_artifacts: PyYAML is not installed: skipped")
        sys.exit(77)
    unittest.main()
