#!/usr/bin/env python3
"""Structure checks for ci.yml's quat-mcp jobs off Linux (#520).

The owner runs quat-mcp on macOS and release.yml builds it on Windows, so
`rust-platforms` runs fmt, clippy and both test passes there. These checks
keep what is easy to break in an edit: it is gated on the changes job's
`rust` output (no runner minutes on a PR that touches nothing quat-mcp
reads), covers macOS and Windows, runs the same cargo steps as the required
Linux job, and does not take over a required check's name.
"""

import os
import pathlib
import sys
import unittest

try:
    import yaml
except ImportError:  # pragma: no cover - the CI images ship PyYAML
    if os.environ.get("CI"):
        sys.exit("ci_rust_platforms: PyYAML is missing on CI")
    print("ci_rust_platforms: skipped, PyYAML is not installed")
    sys.exit(77)

ROOT = pathlib.Path(__file__).resolve().parents[2]
CI = ROOT / ".github" / "workflows" / "ci.yml"
REQUIRED_RUST = "quat-mcp (Rust fmt, clippy, tests)"


class RustPlatforms(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        jobs = yaml.safe_load(CI.read_text(encoding="utf-8"))["jobs"]
        cls.linux = jobs["rust"]
        cls.job = jobs.get("rust-platforms")

    def test_job_exists(self):
        self.assertIsNotNone(self.job, "ci.yml has no rust-platforms job")

    def test_gated_on_the_rust_output_only(self):
        cond = " ".join(str(self.job["if"]).split())
        self.assertIn("needs.changes.outputs.rust != 'false'", cond)
        # `full` would run the macOS runners on every full-tier run that
        # changed nothing quat-mcp reads; `rust` is true on the full tier.
        self.assertNotIn("outputs.full", cond)
        self.assertEqual(self.job["needs"], "changes")

    def test_covers_macos_and_windows(self):
        include = self.job["strategy"]["matrix"]["include"]
        self.assertEqual(
            sorted(e["name"] for e in include), ["Windows", "macOS"])
        self.assertTrue(any(e["os"].startswith("macos-") for e in include))
        self.assertTrue(any(e["os"].startswith("windows-") for e in include))
        self.assertIs(self.job["strategy"]["fail-fast"], False)

    def test_does_not_take_a_required_check_name(self):
        name = self.job["name"]
        self.assertNotEqual(name, REQUIRED_RUST)
        self.assertEqual(self.linux["name"], REQUIRED_RUST)
        self.assertIn("matrix.name", name)

    def test_same_cargo_steps_as_linux(self):
        def cargo(job):
            return [s["run"].strip() for s in job["steps"]
                    if str(s.get("run", "")).strip().startswith("cargo ")
                    and "fetch" not in s["run"]]
        platforms = cargo(self.job)
        for cmd in ("cargo fmt --check",
                    "cargo clippy --locked --all-targets -- -D warnings",
                    "cargo test --locked",
                    "cargo test --locked --tests"):
            self.assertIn(cmd, platforms)
            self.assertIn(cmd, cargo(self.linux))


if __name__ == "__main__":
    unittest.main()
