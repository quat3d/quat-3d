# Software factory

How work flows through quat-3d without a human in the loop for routine
steps. The owner sets direction (ROADMAP.md, requests); agents find
problems, fix them, review each other and merge what is green.

```
 hourly Scanner ──opens──▶ GitHub issues (label: factory)
                                 │
 Orchestrator (live session) ◀───┘ triages, verifies, groups
        │ fans out ──▶ Worker agents (one worktree + feat/<id> branch each)
        │                    │ push
        │ opens PR ◀─────────┘
        │        └──▶ Reviewer session (one per PR) ──comments──▶ PR
        │ addresses review, CI green ──▶ merge (merge commit) ──▶ issue closed
```

## Roles

### Scanner (every 4 hours, its own session)
- Works on the latest `master`, read-only: never pushes, never edits files in
  the repository, never opens pull requests.
- Each run picks the **next area in rotation** (below) so successive runs
  cover the whole engine; it records the area it scanned in its run summary.
- Looks for real defects: crashes, hangs, memory/lifetime bugs, Vulkan
  synchronisation or validation errors, data races, unchecked untrusted input,
  path traversal, broken invariants, determinism breaks, performance
  pathologies, and violations of CLAUDE.md rules. Each finding must be traced
  through the actual code path; where cheap, demonstrated with a compile check
  or a tiny test.
- **Before opening an issue**, searches open and recently closed issues for
  the same problem (and `docs/audit/`) — no duplicates.
- Opens at most **2 issues per run**, only for findings of **severity medium
  or higher**, using the template below and the labels `factory`, `bug` (or
  `rule`/`perf`), one `severity:*` and one `area:*`.
- **Low-severity findings get no issue of their own** (owner, 2026-12-02: the
  backlog grew faster than it closed). Each becomes a checklist line (file:line
  plus one sentence) in that area's rolling `[papercuts] <area>` issue, labelled
  `factory`, `papercuts`, `area:<area>`. Workers fix papercuts in batches.
- If it finds nothing solid, opens nothing. Precision over volume.

Area rotation: `rhi` (device, allocator, pipeline cache, render graph,
descriptor buffers) → `renderer` (passes, shaders) → `scene` (ECS, codec,
scene files, glTF) → `physics` + `nav` + `ai` → `remote` + `tools/quat-mcp` →
`app` + `editor` → `terrain` + `audio` + `net` → `build` (CMake, CI, vcpkg,
platform code) → back to `rhi`.

### Visual QA (every 4 hours, its own session)
Code review can't see what the engine draws. Visual QA looks at real renders.
- Source: the CI screenshot pipeline publishes every run's renders to the
  `ci-screenshots` branch (`runs/<pr-N or branch>/<sha>/<scene>.png`, plus
  `index.md`); every scene, the editor UI included, is rendered on each push
  and PR. Fetch with `git fetch origin ci-screenshots`.
- Each run: inspect the newest renders for `master` and every open PR, and
  compare each scene against the previous run of the same scene (regressions).
  A baseline ("previous run", "master's latest") is always the newest run
  **without `incomplete.txt`**: a run directory holding that file stopped
  before every scene had a result (a cancelled build or shard). Review an
  incomplete run only for the scenes it rendered, never as a baseline.
- Looks for: wrong or missing materials (black/unlit/NaN pixels, missing
  emission), lighting/shadow defects (acne, peter-panning, cascade seams,
  light leaks, missing contact shadows/AO), objects floating or buried,
  z-fighting, aliasing/shimmer, banding, over/under-exposure, TAA ghosting,
  sky/horizon/fog errors, LOD pops, terrain/foliage problems, and in the
  **editor**: overlapping or clipped panels, unreadable text, broken icons,
  layout regressions, missing panels, wrong selection gizmos.
- Opens at most 2 issues per run, only for severity medium or higher (minor
  looks go into the rolling `[papercuts] visual` issue as a checklist line with
  an image link), labelled `factory`, `visual`, a severity and an area, linking the exact image (blob URL pinned to the commit) and the
  previous good image for regressions, with a concrete description and the
  likely cause; de-duplicates against open issues first. Never edits code.
- Also proposes **missing coverage**: scenes or editor states that should be
  in the screenshot set (a feature merged without a scene that shows it).

### Reviewer (one session per pull request)
- Created by the orchestrator when a PR opens; reviews the full diff against
  CLAUDE.md, ROADMAP.md scope and docs/LEARNINGS.md.
- Also checks the PR's renders on the `ci-screenshots` branch
  (`runs/pr-<N>/<sha>/`) against `master`'s latest complete run (the newest
  `runs/master/<sha>/` without `incomplete.txt`); a visual regression is a
  blocking finding. A PR run with `incomplete.txt` is reviewed only for the
  scenes it rendered.
- Posts one review on the PR: inline comments for concrete defects (with a
  failure scenario and a suggested fix), a summary comment with an overall
  verdict. Severity on every comment: **blocking** (bug, rule violation, missing
  test for new behaviour) or **non-blocking** (nit, follow-up).
- Non-blocking follow-ups the PR doesn't fix go into **one** follow-up issue
  per PR (a checklist), never one issue each, labelled `backlog`.
- Never pushes, never approves, never merges. When asked to re-review after
  fixes, reviews only what changed and resolves threads that are addressed.
- Every comment ends with the attribution footer:
  `---` / `_Generated by [Claude Code](https://claude.ai/code)_`.

### Orchestrator (the live session, plus its scheduled check-ins)
- Each check-in: read new `factory` issues → verify each (reject with a
  comment if not reproducible from the code) → label `triaged` → group related
  ones → spawn worker agents (up to the agent budget in CYCLE.md) → comment on
  each issue with the worker branch.
- Opens a PR per worker branch (or per cycle where items are interdependent),
  `Fixes #N` in the body, creates its Reviewer session, addresses blocking
  review comments (or sends them back to the worker), and once CI is fully
  green and no blocking comment is open (CYCLE.md merge rule) merges it, or,
  once the merge queue is on, enqueues it (see "Merging through the queue").
- Records process failures in docs/LEARNINGS.md and carries workers'
  "Lessons for LEARNINGS" from their PR bodies into it. It is the only role
  that edits docs/LEARNINGS.md and docs/STATUS.md.

### Worker (worktree agent)
- Exactly as in CYCLE.md's brief template; the brief names the issue(s), and
  commits reference them (`[ID] … (#N)`).

## Visibility (owner requirement)
Work must be visible on GitHub while it happens, not only when it lands:
- **Every worker branch has a PR from the moment it's pushed**: a draft while
  in progress, marked ready for review when the worker reports done. While a
  cycle PR is open, PRs stack on the cycle branch (diff = the item only) and
  are retargeted to `master` after it merges. Each ready PR gets its **own**
  Reviewer session.
- **Every open issue carries a status label** — `triaged` (verified, queued),
  `in-progress` (a worker owns it), `in-review` (fix in an open PR) — and a
  comment naming the branch/PR whenever the status changes. Fixes reference
  `Fixes #N` so the issue closes on merge; rejected issues are closed with a
  comment saying why.
- PR descriptions list what is verified (local and CI) and what is open, and
  are updated when that changes.

## Issue template (Scanner)

```markdown
**Severity:** high | medium | low      **Area:** <area>
**Where:** path/file.cpp:LINE (function)

### What is wrong
<one paragraph>

### Failure scenario
<concrete inputs/state → wrong result / crash / hang>

### Evidence
<the code path traced, with file:line references; test or compile output if run>

### Suggested fix
<specific>

---
_Generated by [Claude Code](https://claude.ai/code)_
```

## Labels
`factory` (opened by the scanner or Visual QA) · `visual` · `bug` / `rule` / `perf` ·
`severity:high|medium|low` · `area:<area>` · `triaged` (orchestrator verified)
· `in-progress` (a worker owns it) · `wontfix` (with a reason) · `backlog`
(an enhancement or follow-up that is planned work, not a defect: the open
*bug* count is the health number) · `papercuts` (a rolling checklist issue
per area, fixed in batches).

## Scheduled tasks

Scheduled tasks belong to an account and a session, so they do not move
with the repository. On a new account (or after the sessions are gone),
recreate these three. Each **resumes its own long-lived session**
(fire into that session, not a fresh one per run: fresh sessions started
without repository access, see LEARNINGS). Start the session first, with
this repository attached, then create the task bound to it. Name the
branch the orchestrator may push to in its prompt.

| Task | Schedule (UTC) | Session |
|---|---|---|
| `quat-3d improvement cycle (this session)` | hourly, minute 33 | the orchestrator |
| `quat-3d factory: hourly scan` | every 4 h, minute 32 | the Scanner |
| `quat-3d factory: hourly visual QA` | every 4 h, minute 5 | Visual QA |

**Orchestrator check-in prompt:**

```text
Factory check-in for quat-3d (orchestrator role, docs/FACTORY.md + docs/CYCLE.md;
re-read CLAUDE.md, docs/STATUS.md, docs/LEARNINGS.md, docs/FACTORY.md if no
longer in context).

Each check-in:
1. Collect finished worker agents: review each branch (diff, structure rules,
   compile check finished BEFORE pushing), merge or mark its PR ready, and create
   its Reviewer session (one per PR).
2. VISIBILITY (owner requirement, FACTORY.md "Visibility"): every worker branch
   has a PR (draft while in progress, ready when done). Every open issue has a
   status label (triaged / in-progress / in-review) and a comment naming its
   branch or PR whenever that changes. PR descriptions say what is verified and
   what is open.
3. Reviewers: after pushes that address review, message the reviewer to
   re-review. Address blocking comments (fix, or send back to the worker).
4. CI: fix failures at the root cause. Once every CI job on a PR's head is
   green on all OSes and no blocking review comment is open, merge it with a
   merge commit, or, once the merge queue is on, enqueue it
   (`enable_pr_auto_merge`, method MERGE). Retarget stacked PRs to master
   after their base merges.
5. Triage new `factory` issues from the Scanner and Visual QA sessions: verify
   against the code or the renders; label and comment them; fan them out to
   worker agents (up to 8 running in total).
6. When agent slots are free and no triaged issues wait, start the next ROADMAP
   items by priority.
7. Check the Scanner and Visual QA sessions ran and could open issues; fix their
   setup if not.
8. Record lessons in docs/LEARNINGS.md; keep STATUS.md, ROADMAP.md and README.md
   current (batch docs with code pushes).
Push only to this session's designated branch and workers' feat/* branches;
never force-push or push to master directly.
```

**Scanner prompt:**

```text
Scan (every 4 hours): fetch the latest master, scan the next area in your
rotation per your Scanner role (docs/FACTORY.md), open at most 2 verified,
de-duplicated issues of severity medium or higher (low ones go into the area's
[papercuts] issue), and end with your 3-line summary.
```

**Visual QA prompt:**

```text
Visual QA (every 4 hours): fetch the ci-screenshots branch, review the newest
renders for master and every open PR against their previous complete runs
(newest without incomplete.txt), open at most 2 de-duplicated [visual] issues
of severity medium or higher with pinned image links (minor looks go into
[papercuts] visual), and end with your 3-line summary.
```

Workers also set one-shot reminders ("re-check PR #N CI") in their own
sessions. Those are not recreated: the PR body's next steps replace them.

## Limits
- Scanner and Visual QA: ≤ 2 issues/run (medium+), every 4 hours. Reviewer: one review pass per push, one follow-up issue per PR.
- Agents never merge non-cycle PRs from people, never force-push, never push
  to `master` directly, never skip or disable tests to get green.

## Merging through the queue
Once the owner enables the merge queue for `master` (after #125, which makes
`ci.yml` run on `merge_group`), nobody merges a PR directly. Until then, the
orchestrator merges with a merge commit under the merge rule above, as
before.

With the queue on, the orchestrator enqueues a PR once the merge rule holds:
the GitHub MCP tool `enable_pr_auto_merge` with merge method `MERGE` (factory
sessions have no `gh` CLI; a person can use "Merge when ready" or
`gh pr merge <N> --merge --auto`). The queue then:
1. builds the PR on top of current master plus every PR ahead of it, as a
   `merge_group` run of `ci.yml` on a `gh-readonly-queue/master/pr-<N>-<sha>`
   ref (never cancelled, no path filters, no screenshot publish);
2. merges it with a merge commit when the four required checks pass there —
   `Linux (clang + libc++, lavapipe)`, `Windows (MSVC, lavapipe)`,
   `macOS (Apple clang, MoltenVK)` and `quat-mcp (Rust fmt, clippy, tests)`;
3. drops it from the queue when one fails. The PR stays open; fix the cause on
   its branch (usually an interaction with a PR merged ahead of it) and
   enqueue it again.

Docs-only PRs (the orchestrator's LEARNINGS/STATUS PRs, README fixes) go
through the same way: their `pull_request` run's `changes` job finds no code,
so the build and test jobs don't run and the four required checks report
success (on Linux the `Linux (clang + libc++, lavapipe)` aggregator does so,
once #281 lands). The queue itself builds them in full, since `merge_group`
runs have no path filters, so batch docs changes rather than queueing many
tiny PRs, and run the cheap checks a docs change can break before queueing
(`python3 -I scripts/check-versions.py`: it scans `docs/*.md`, #273).

**A PR merges `master` into its branch only when it conflicts.** The queue
builds every entry on top of the current master and the PRs ahead of it,
and a `pull_request` run already builds the PR merged with its base, so
merging master into a clean PR only starts another full set of runs (and
queues behind the 5 concurrent macOS jobs the plan allows). Merge master
only when GitHub reports the PR unmergeable (`mergeable_state: dirty`), or
when a failure in the queue needs a change on the branch that depends on
what master gained.

**What CI runs on a PR is a subset** (docs/DEVELOPMENT.md, "What runs
when"): the build and CPU tests everywhere, a GPU smoke subset on Linux,
screenshots only for render-affecting changes, quat-mcp only when it is
affected. The queue runs the full suite, so a PR can be green and still drop
out of the queue on a GPU, determinism or Windows-GPU failure. When a PR's
risk is exactly there (a new GPU path outside the smoke suites, a
platform-specific change, anything time-driven), label it `ci:full` before
enqueueing: adding the label re-runs the PR's CI at the full tier. Render-affecting PRs still publish
their screenshots on the PR, so diff them before merging as before.

This is what keeps master green: a PR that was green against an older master
can no longer break it (for example by adding a warning that `ENGINE_WERROR`
then rejects on every other branch). Renaming a required job breaks branch
protection; change the protection rule in the same step.
