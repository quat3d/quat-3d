#!/usr/bin/env python3
"""Which screenshot jobs .github/workflows/ci.yml runs, per MODAL_SCREENSHOTS
setting and Modal outcome (ROADMAP S11.5 phase B).

Evaluates the real `if:` conditions of the jobs modal-screenshots,
linux-shots and linux-screenshots with a small GitHub Actions expression
evaluator, then runs the `linux` aggregate's shell check and the
modal-screenshots `result` step with the values Actions would give them.
The rule under test (the owner's): with MODAL_SCREENSHOTS=replace the
lavapipe shards do not run when the GPU rendered the screenshots, and they
are the automatic fallback in every other case (budget caps, a Modal error,
a failed upload, a crashed job). Pull requests never start a Modal job (the
owner's allocation: merge queue, master pushes, dispatch). Unset or `alongside`, CI renders
on lavapipe as before. No network; needs PyYAML (skips without it).
"""

import os
import pathlib
import re
import subprocess
import sys
import unittest

try:
    import yaml
except ImportError:  # Windows/macOS runners; Linux CI has python3-yaml
    yaml = None

CI_YML = pathlib.Path(__file__).resolve().parents[2] / ".github" / "workflows" / "ci.yml"
REPO = "quat3d/quat-3d"


class _Expr:
    """GitHub Actions expressions: literals, context paths, !, ==, !=, &&,
    ||, parentheses and the status functions. Strings compare
    case-insensitively; a missing value is ''."""

    TOKEN = re.compile(r"\s*(\(|\)|!=|==|!|&&|\|\||'(?:[^']|'')*'|[A-Za-z_][\w.\-]*\(\)|"
                       r"[A-Za-z_][\w.\-]*|\d+)")

    def __init__(self, text: str, ctx: dict, status: dict):
        text = text.strip()
        if text.startswith("${{"):
            if not text.endswith("}}"):
                raise ValueError(f"unterminated expression: {text}")
            text = text[3:-2]
        self.toks = self._lex(text)
        self.pos = 0
        self.ctx = ctx
        self.status = status

    def _lex(self, text: str) -> list[str]:
        toks, i = [], 0
        while i < len(text):
            if text[i:].strip() == "":
                break
            m = self.TOKEN.match(text, i)
            if not m:
                raise ValueError(f"cannot parse {text[i:]!r}")
            toks.append(m.group(1))
            i = m.end()
        return toks

    def value(self):
        v = self._or()
        if self.pos != len(self.toks):
            raise ValueError(f"trailing tokens {self.toks[self.pos:]}")
        return v

    def _peek(self):
        return self.toks[self.pos] if self.pos < len(self.toks) else None

    def _take(self):
        self.pos += 1
        return self.toks[self.pos - 1]

    def _or(self):
        v = self._and()
        while self._peek() == "||":
            self._take()
            rhs = self._and()
            v = v if _truthy(v) else rhs
        return v

    def _and(self):
        v = self._unary()
        while self._peek() == "&&":
            self._take()
            rhs = self._unary()
            v = rhs if _truthy(v) else v
        return v

    def _unary(self):
        if self._peek() == "!":
            self._take()
            return not _truthy(self._unary())
        return self._cmp()

    def _cmp(self):
        v = self._primary()
        if self._peek() in ("==", "!="):
            op = self._take()
            rhs = self._primary()
            eq = str(v).lower() == str(rhs).lower()
            return eq if op == "==" else not eq
        return v

    def _primary(self):
        t = self._take()
        if t == "(":
            v = self._or()
            if self._take() != ")":
                raise ValueError("missing )")
            return v
        if t.startswith("'"):
            return t[1:-1].replace("''", "'")
        if t.endswith("()"):
            return self.status[t[:-2]]
        if t.isdigit():
            return int(t)
        if t in ("true", "false"):
            return t == "true"
        v = self.ctx
        for part in t.split("."):
            v = v.get(part, "") if isinstance(v, dict) else ""
        return v


def _truthy(v) -> bool:
    return v not in ("", False, 0, None)


def _str(v) -> str:
    return ("true" if v else "false") if isinstance(v, bool) else str(v)


@unittest.skipIf(yaml is None, "PyYAML is not installed")
class ScreenshotFlow(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.jobs = yaml.safe_load(CI_YML.read_text())["jobs"]

    def ctx(self, mode, needs, event="merge_group", fork=False, render=True, full=False):
        head = "someone/fork" if fork else REPO
        return {
            "vars": {"MODAL_SCREENSHOTS": mode or ""},
            "needs": needs,
            "github": {
                "event_name": event, "repository": REPO,
                "ref": {"pull_request": "refs/pull/1/merge", "push": "refs/heads/master",
                        "merge_group": "refs/heads/gh-readonly-queue/master/pr-1-abc"
                        }.get(event, "refs/heads/master"),
                "event": {"pull_request": {"head": {"repo": {"full_name": head}}}},
            },
        }

    def runs(self, job, ctx):
        cond = self.jobs[job]["if"]
        # A condition without a status function gets an implied success(),
        # which a skipped need would turn false: these must all say what
        # they do with skipped jobs.
        self.assertRegex(cond, r"cancelled\(\)|always\(\)", job)
        return _truthy(_Expr(cond, ctx, {"cancelled": False, "always": True,
                                         "success": True, "failure": False}).value())

    def simulate(self, mode, modal_path=None, fork=False, render=True, full=False,
                 event="merge_group",
                 shots_result="success", merge_result="success", granted=True,
                 headless_result="success"):
        """granted: modal-admission's output if it runs (None: it crashed, no
        output). modal_path: modal-screenshots' `path` if it runs ('' when it
        crashed before its result step). Returns (jobs run, aggregate exit
        code)."""
        needs = {"changes": {"result": "success", "outputs": {
                     "code": "true", "full": "true" if full else "false",
                     "render": "true" if render else "false", "packaging": "false"}},
                 "linux-build": {"result": "success", "outputs": {}}}
        ran = set()
        ctx = self.ctx(mode, needs, event=event, fork=fork)

        def job(name, result, outputs=None):
            if self.runs(name, ctx):
                ran.add(name)
                needs[name] = {"result": result, "outputs": outputs or {}}
            else:
                needs[name] = {"result": "skipped", "outputs": {}}
        job("modal-admission", "success" if granted is not None else "failure",
            {"granted": "" if granted is None else str(granted).lower()})
        job("modal-screenshots", "success" if modal_path else "failure",
            {"path": modal_path or ""})
        job("linux-shots", shots_result)
        job("linux-headless", headless_result)
        job("linux-screenshots", merge_result)
        # linux-packaging (master's #403) runs on the full tier or a packaging
        # change; the changes job's `packaging` stays false here.
        for name in ("linux-tests", "linux-noeditor", "linux-packaging"):
            needs[name] = {"result": "success" if full else "skipped", "outputs": {}}
        return ran, self.aggregate(ctx)

    def aggregate(self, ctx):
        (step,) = self.jobs["linux"]["steps"]
        env = {k: _str(_Expr(str(v), ctx, {"cancelled": False}).value())
               for k, v in step["env"].items()}
        r = subprocess.run(["bash", "-c", step["run"]], env={**os.environ, **env},
                           capture_output=True, text=True, check=False)
        return r.returncode

    def test_unset_renders_on_lavapipe_as_before(self):
        ran, code = self.simulate(None)
        self.assertEqual(ran, {"linux-shots", "linux-screenshots"})
        self.assertEqual(code, 0)

    def test_alongside_renders_both(self):
        for path in ("modal", "lavapipe", ""):
            ran, code = self.simulate("alongside", path)
            self.assertEqual(ran, {"modal-admission", "modal-screenshots", "linux-shots",
                                   "linux-screenshots"}, path)
            self.assertEqual(code, 0)

    def test_replace_skips_the_lavapipe_shards_when_the_gpu_rendered(self):
        ran, code = self.simulate("replace", "modal")
        self.assertEqual(ran, {"modal-admission", "modal-screenshots", "linux-headless",
                               "linux-screenshots"})
        self.assertEqual(code, 0)
        # The merge job still has to pass on the GPU screenshots ...
        _, code = self.simulate("replace", "modal", merge_result="failure")
        self.assertNotEqual(code, 0)
        # ... and the headless check, now a job of its own (review C3).
        _, code = self.simulate("replace", "modal", headless_result="failure")
        self.assertNotEqual(code, 0)
        _, code = self.simulate("replace", "modal", headless_result="skipped")
        self.assertNotEqual(code, 0)

    def test_replace_refused_at_admission_starts_the_shards_without_the_gpu_job(self):
        # Review C2: a refused precheck (budget, pacing, live runs) or a
        # crashed admission job skips modal-screenshots, so the shards need
        # not wait for it.
        for granted in (False, None):
            ran, code = self.simulate("replace", "modal", granted=granted)
            self.assertEqual(ran, {"modal-admission", "linux-shots", "linux-screenshots"},
                             granted)
            self.assertEqual(code, 0)
            _, code = self.simulate("replace", "modal", granted=granted, shots_result="failure")
            self.assertNotEqual(code, 0)

    def test_replace_falls_back_to_the_shards(self):
        # Granted, then lavapipe: a refusal once its app existed, a Modal
        # error, a failed scene or upload, a partial or non-deterministic run
        # (ci_screenshots.py and the result step); '': the job crashed.
        for path in ("lavapipe", ""):
            ran, code = self.simulate("replace", path)
            self.assertEqual(ran, {"modal-admission", "modal-screenshots", "linux-shots",
                                   "linux-headless", "linux-screenshots"}, path)
            self.assertEqual(code, 0)
            # ... and the fallback shards must then pass.
            _, code = self.simulate("replace", path, shots_result="failure")
            self.assertNotEqual(code, 0, path)

    def test_pull_requests_never_start_a_modal_job(self):
        # The owner's allocation (2026-12-02): the L4 only for the merge
        # queue, master pushes and manual runs; every PR, ours or a fork's,
        # renders on lavapipe whatever the switch says.
        for mode in (None, "alongside", "replace"):
            for fork in (False, True):
                ran, code = self.simulate(mode, "modal", event="pull_request", fork=fork)
                self.assertEqual(ran, {"linux-shots", "linux-screenshots"}, (mode, fork))
                self.assertEqual(code, 0)
        for event in ("push", "workflow_dispatch"):
            ran, _ = self.simulate("replace", "modal", event=event)
            self.assertIn("modal-screenshots", ran, event)

    def test_replace_on_a_forks_pr_renders_on_lavapipe(self):
        ran, code = self.simulate("replace", "modal", event="pull_request", fork=True)
        self.assertEqual(ran, {"linux-shots", "linux-screenshots"})
        self.assertEqual(code, 0)

    def test_no_screenshots_without_a_render_change(self):
        for mode in (None, "alongside", "replace"):
            ran, code = self.simulate(mode, "modal", render=False)
            self.assertEqual(ran, set(), mode)
            self.assertEqual(code, 0)

    def test_full_tier_replace(self):
        ran, code = self.simulate("replace", "modal", full=True)
        self.assertEqual(ran, {"modal-admission", "modal-screenshots", "linux-headless",
                               "linux-screenshots"})
        self.assertEqual(code, 0)

    LAVAPIPE_ONLY_SCENES = {"vista", "scatter-curves"}

    def test_the_gpu_checks_determinism_on_the_shards_scenes(self):
        # Review C3: the full tier's determinism check (#128) runs on the GPU
        # too, on the same scenes as the shards' step.
        gpu = next(st for st in self.jobs["modal-screenshots"]["steps"]
                   if st.get("id") == "modal")["run"]
        shards = next(st for st in self.jobs["linux-shots"]["steps"]
                      if st.get("id") == "determinism")["run"]
        m = re.search(r'det="([^"]+)"', gpu)
        self.assertIsNotNone(m)
        self.assertIn('--determinism "$det"', gpu)
        self.assertIn("needs.changes.outputs.full != 'false'", gpu)
        # The invariant (reviews of #600 / #601): each shard loop checks the
        # GPU scenes plus the lavapipe-only ones, and the Screenshots step
        # keeps the PPMs of all of them. A scene that joins the lavapipe check
        # alone (vista, #529: lockstep makes it reproducible on lavapipe; a
        # GPU render of it is not budgeted) is added to LAVAPIPE_ONLY_SCENES.
        loops = [l for l in re.findall(r"for scene in ([^;]+); do", shards) if "$" not in l]
        self.assertTrue(loops, "the shards' determinism step has no scene loop")
        expected = set(m.group(1).split()) | self.LAVAPIPE_ONLY_SCENES
        for loop in loops:
            self.assertEqual(set(loop.split()), expected, loop)
        shots = next(st for st in self.jobs["linux-shots"]["steps"] if st.get("id") == "shots")
        kept = set(shots["env"]["KEEP_PPM"].split())
        self.assertLessEqual(expected, kept, "KEEP_PPM must cover the determinism scenes")

    def result_step(self, ran, uploaded):
        step = next(s for s in self.jobs["modal-screenshots"]["steps"]
                    if s.get("id") == "result")
        out = pathlib.Path(os.environ.get("TMPDIR", "/tmp")) / f"gh-output-{os.getpid()}"
        out.write_text("")
        try:
            subprocess.run(["bash", "-c", step["run"]], check=True, capture_output=True,
                           env={**os.environ, "RAN": ran, "UPLOADED": uploaded,
                                "GITHUB_OUTPUT": str(out)})
            return out.read_text().strip()
        finally:
            out.unlink()

    def test_the_job_says_modal_only_after_the_upload(self):
        self.assertEqual(
            self.jobs["modal-screenshots"]["outputs"]["path"],
            "${{ steps.result.outputs.path }}")
        self.assertEqual(self.result_step("modal", "true"), "path=modal")
        self.assertEqual(self.result_step("modal", "false"), "path=lavapipe")
        self.assertEqual(self.result_step("lavapipe", "false"), "path=lavapipe")
        self.assertEqual(self.result_step("", "false"), "path=lavapipe")


class Evaluator(unittest.TestCase):
    def test_operators(self):
        ctx = {"a": {"b": "X"}, "e": ""}
        st = {"cancelled": False}
        for text, want in [("a.b == 'x'", True), ("a.b != 'x'", False), ("!e", True),
                           ("e || 'y'", "y"), ("a.b && e", ""), ("(e || a.b) == 'X'", True),
                           ("!cancelled() && missing.path != 'modal'", True),
                           ("${{ 'it''s' }}", "it's")]:
            self.assertEqual(_Expr(text, ctx, st).value(), want, text)


if __name__ == "__main__":
    if yaml is None:
        # ctest reports this as skipped (SKIP_RETURN_CODE), not passed.
        print("ci_modal_screenshots_flow: PyYAML is not installed: skipped")
        sys.exit(77)
    unittest.main()
