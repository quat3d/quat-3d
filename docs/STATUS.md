# Status & handoff

**Read this first when you pick the project up.** It records what is in
flight, what is verified, what is blocked, and what to do next. Whoever ends a
work session updates it (keep it short — history belongs in git and
`ROADMAP.md`).

_Last updated: 2026-11-29 00:15 UTC (overnight handoff; the work may resume
from another account, so this file and the PR bodies are the whole state)._

## How work runs

As a software factory — see [`FACTORY.md`](FACTORY.md) (hourly Scanner and
Visual QA sessions open issues; one Reviewer session per PR; the live
orchestrator session fans issues and ROADMAP items out to worktree agents,
one `feat/<id>` branch + PR each) on top of the cycle mechanics in
[`CYCLE.md`](CYCLE.md) and the lessons in [`LEARNINGS.md`](LEARNINGS.md).
Feature PRs never edit `LEARNINGS.md` or this file; their lessons go in the
PR body under "Lessons for LEARNINGS" and the orchestrator carries them over.

## Current focus

Priority order agreed with the project owner: **stability (track S) → AI
tooling / MCP (track A) → macOS via Vulkan-on-Metal (P1/P2) → audio with
miniaudio (G1)**, then the rest of [`ROADMAP.md`](../ROADMAP.md). The tech
radar ([`research/reports/`](research/reports/)) fed R11–R17 and G8–G10.
The near-term goal is **SDK v0.2.0** for the cozy-builder game (below).

Decisions already made (do not re-litigate without the owner):

- macOS: ship through Vulkan-on-Metal (MoltenVK / KosmicKrisp) now; keep the
  RHI ready for a native Metal backend later (P2 seam, P5 backend).
- Audio: miniaudio. Scripting: Lua 5.4 + sol2 (G7).
- MCP: a Rust server (`tools/quat-mcp`, rmcp crate) bridging to the engine's
  loopback JSON-RPC endpoint; the engine never speaks MCP itself.
- Steam: Steamworks behind an engine interface; the owner must add the SDK
  manually (Valve partner download).

## Release v0.1.0 — done

Tagged by the owner on `b6741a5`; the GitHub Release (archives + SDK) was
published 2026-11-28 23:05 UTC. cozy-builder pins it in `engine.lock`.

## Merged since the last update

#129 (S9 registration), #131 (G18.1–G18.3 splines), #143 (R9.3 grass v2),
#137 (R20.x DoF / motion-blur footprint), #139 (R21 one sun owner), #151
(R9.4.1 GPU instance culling), #158 (S9.1 per-file `order` / `after`), #133
(A11.1 MCP tool surface). **#131 + #133 together broke master's quat-mcp
build** (`cannot find value POLICIES in module spline_tools`); #170 fixes it.

## Handoff

### Starting fresh on a new account

Cloud sessions, their IDs, containers and scheduled tasks do not carry over;
only the GitHub repos do. To resume:

1. Read, in order: `CLAUDE.md`, this file, [`LEARNINGS.md`](LEARNINGS.md),
   [`FACTORY.md`](FACTORY.md), [`CYCLE.md`](CYCLE.md), `ROADMAP.md`, and
   [`RELEASING.md`](RELEASING.md) before any release work.
2. List the open PRs and issues (REST works; `gh` GraphQL is refused in
   cloud sessions): `gh api 'repos/tomerab1/quat-3d/pulls?state=open&per_page=100'`
   and `gh api 'repos/tomerab1/quat-3d/issues?state=open&per_page=100'`
   (the GitHub MCP `list_pull_requests` / `pull_request_read` tools work
   too). Same for `tomerab1/cozy-builder`.
3. Resume each PR from **its branch and its PR body**: every body has
   "Verified", "Open" and usually "Handoff" / "Next steps" / "Pitfalls"
   sections written for a fresh session. Review state:
   `pulls/<n>/reviews` and `pulls/<n>/ccr/review_threads` (unresolved
   threads). CI: `commits/<sha>/check-runs`. Renders:
   `git fetch origin ci-screenshots` → `runs/pr-<n>/<sha>/`.
4. One worker session per PR you resume (brief: CYCLE.md template + "read
   the PR body first"); one Reviewer session per PR that needs a (re-)review.
5. Recreate the scheduled tasks from [`FACTORY.md` "Scheduled
   tasks"](FACTORY.md#scheduled-tasks): the hourly orchestrator check-in,
   the hourly Scanner and the hourly Visual QA.

### Merge order and dependencies

1. **#170** — fixes master's quat-mcp build. Merge first.
2. **#154** — after #170 (it already contains #170's commit).
3. Close to merge, any order: **#134**, **#135**, **#149**, **#123**, **#168**.
4. Blocking review items: **#144** (fixes pushed, needs re-review), then
   **#148** (stacked on #144; 3 blocking items open).
5. **#141** (1 blocking item, fix pushed) → then **#125** (waits on #141).
6. **#127** waits on its #166 fixes (pushed; renders to check).
7. In progress: #145, #150, #165, #163, #167 (R9.4.2 LOD), #169 (R13.2
   precipitation), #171 (R25.2.1, stacked on #134).

### Open PRs

State as of 00:10 UTC. "CI pending" means runs are queued behind the
runner backlog. Merge rule: green on all OSes + no open blocking comment.

| PR | Branch | What | State | Next step |
|---|---|---|---|---|
| #170 | `feat/a11-spline-policies` | A11.1: spline tools' `POLICIES` rows; fixes master | ready; no review yet; CI queued | Green → merge first |
| #154 | `feat/a11-2-subscriptions` | A11.2 scene-change events + MCP resource subscriptions | draft; re-review clean (5ad2a74), non-blocking race fixed in c46d385; CI pending | After #170: merge master, green → ready → merge |
| #134 | `feat/r25-1-seasons` | R25.1 season state + climate | draft; re-review clean (6cba1b9); CI pending on 7c2c962 | Green → check `season-*` renders → ready → merge |
| #135 | `feat/g19-terrain-edits` | G19.1 terrain edit layers | ready; review clean (cd06b13); CI running on 7459d9c | Green → merge (re-merge master after #170 if quat-mcp fails) |
| #149 | `fix/hidpi-rendering` | HiDPI window, pixel-sized viewport, `auto` render scale | ready; re-review clean (2b92365); CI running on e030881 | Green → merge; owner's Retina check is open |
| #123 | `feat/device-lost` | #110 GPU fault handling, device-lost recovery save | ready; no review on GitHub; CI running on bef17c4 (green on 32efef0) | Reviewer pass, then merge on green |
| #168 | `fix/r9-4-1-review` | #151's stranded review fixes | ready; no review; CI: Linux running, rest green | Green → merge |
| #144 | `feat/r23-geometry` | R23.1 geometry kernel (`engine_geometry`) | draft; 2 blocking (round-join DoS, Clipper2 determinism) answered in 855c54d, 6 threads unresolved; CI running | Re-review → resolve threads → green → merge |
| #148 | `feat/r23-2-dynamic-meshes` (base `feat/r23-geometry`) | R23.2.1 dynamic meshes, generator specs, village scene | draft; **3 blocking open**: retired-buffer use-after-free, version race, main-thread hang on large specs | Fix, re-review; retarget to `master` after #144 |
| #141 | `fix/slang-spirv-layout` | #136: Slang 2025.12 + cook-time spirv-val gate | draft; 1 blocking (`SV_VertexID` → DrawParameters in 9 shaders), fix c51a870 pushed, 4 threads open; CI queued on d58a364 | Re-review → green on all OSes → ready → merge; then #125 |
| #125 | `feat/ci-hardening` | CI: warnings as errors, supply chain, validation layer, deterministic captures | draft; conflicts with master; Windows red on #136 (expected) | After #141: merge master, Windows green under validation, add `Fixes #72 #73 #113 #128` |
| #127 | `feat/r22-2-night-sky` | R22.2.1 night sky: wide-range exposure, lit ground, stars | draft; #166 and #142 fixes pushed (fa973e2c, breaking: `point_light.lumens`, `emissive_nits`); no review; CI running | Check `night` / `twilight` renders, post on #166 / #142 → Reviewer → merge |
| #140 | `feat/g17-1-game-modules` | G17.1 native game modules (for cozy-builder) | draft; no review; CI running on 1ef6af5 | Green → `release.yml` dry run on the branch → ready → Reviewer → merge |
| #145 | `feat/r13-3-clouds-v2` | R13.4 / R13.3 clouds v2, aerial perspective, froxel fog | draft; visual issue #157 open; macOS first-cloud-test flake open; CI running | Fix #157, chase the macOS flake, green → ready → Reviewer |
| #150 | `feat/terrain-materials` | R26 terrain material layers + hashed foliage alpha | draft; **conflicts with master** (no CI until merged); #156 fix CI was green | Merge master, check renders vs #156, tick R26.4 → ready → Reviewer |
| #165 | `feat/grass-look` | R9.3 diffuse transmission, backlit grass (fixes #164) | draft; Windows failed on 4f11d147 | Fix Windows, before/after cinematic render → ready → Reviewer |
| #163 | `feat/r9-5-curve-placement` | R9.5 scatter along curves, surfaces, masks, brushes | draft; **conflicts with master** (no CI); predates #158 | Merge master, move to per-file `order` / `after`, green → ready |
| #167 | `feat/r9-4-2-lod` | R9.4.2 + R17.1 instance / shadow LOD, cooked mesh LODs | draft; CI pending on 562ac01; real-scene profile open | Green, real-scene before/after, Visual QA → ready → Reviewer |
| #169 | `feat/r13-2-precipitation` | R13.2 rain / snow / sleet, occlusion map, lightning | draft, WIP (CPU core only; plan steps 2–5 open); conflicts with master | Continue the plan in the PR body; batch commits locally and push once per CI run |
| #171 | `feat/r25-2-seasonal-materials` (base `feat/r25-1-seasons`) | R25.2.1 seasonal foliage and grass | draft; CI queued | After #134 merges: retarget to `master`, merge master, check `season-*` renders |

### v0.2.0 plan (the SDK cozy-builder needs)

Waits for **#140** (G17.1), **#134** (R25.1), **#135** (G19.1), **#144 /
#148** (R23.1 / R23.2.1) and **#149** (HiDPI). cozy-builder's G16.2 also
lists R9.5 (#163). Then, per [`RELEASING.md`](RELEASING.md):

1. Release notes `docs/releases/v0.2.0.md`, modelled on
   [`v0.1.0.md`](releases/v0.1.0.md) (every bullet traces to a merged PR;
   breaking changes in an old → new table), plus a new top row in
   `CHANGELOG.md`.
2. Version bumps in the three places: `project(quat_3d VERSION …)` in
   `CMakeLists.txt`, `version-string` in `vcpkg.json`, `version` in
   `tools/quat-mcp/Cargo.toml` (then `cargo update -p quat-mcp`).
3. Release dry run: `workflow_dispatch` of `release.yml` on master after
   the notes PR merges.
4. **The owner pushes the `v0.2.0` tag** — cloud sessions get HTTP 403 on
   tag pushes.

Also worth landing for v0.2.0: the cozy-builder SDK asks #172 (Windows SDK
`bin/` DLL closure), #173 (public `WorldClock` header), #174 (scene decode
without a GPU) and #175 (spirv-val for game material shaders).

### cozy-builder

- **G16.1 phase A** is cozy-builder#4 (`g16.1/sdk-v0.1.0`, draft): pins SDK
  v0.1.0; Linux, Windows and checks green on a94bd56, macOS queued. Its body
  is the handoff (next: ready + tick phase A when CI is fully green).
- **Phase B and G16.2 (walls) need SDK v0.2.0.** The bump flow is
  `scripts/sdk-bump.sh 0.2.0` (cozy-builder `docs/sdk-bump.md`).

### How the factory runs (owner's standing rules)

- Merge when CI is green on all OSes and no blocking review comment is open
  (merge commit; read `head.sha` right before merging).
- One Reviewer session per PR.
- Workers never edit `LEARNINGS.md` or `STATUS.md`.
- S9 per-file registration (#129 / #158): components, inspectors, remote
  modules and tool groups live in their own files with `order` / `after`;
  never add to a central list.
- Visual QA judges the CI screenshots (`ci-screenshots` branch); a visual
  regression blocks a merge.
- Never spend the owner's free usage reset.
- CI runners are the bottleneck: batch commits locally and push once per
  CI run; never use `[skip ci]` (refused as undermining oversight); don't
  re-run or dispatch extra runs needlessly.

## Known issues

- **master's quat-mcp does not compile** until #170 merges.
- **#109** — the macOS GPU test step is informational, not blocking.
- **#136** — cooked SPIR-V is invalid under current spirv-val; fix in #141.
- **#142 / #166** — #127's exposure and night / twilight renders; fixes in
  #127, renders pending.
- **#156** (#150), **#157** (#145), **#164** (#165) — visual issues on open
  PRs.
- **Mac flicker** — the owner's report; #138's fix is pending the owner's
  confirmation on their Mac (ask for the `[rhi] driver:` line).

## Standing instructions from the owner

- Keep `src/main.cpp` thin — new features get their own modules (S7).
- No very long files: aim under ~600 lines per `.cpp`, split past ~1000 (S8).
- Tests in GoogleTest under `tests/`; no new `run_*_self_test()` functions.
- Behaviour/shader node editors use `imgui-node-editor` (thedmd, vcpkg port).
- Use compute shaders wherever data-parallel work can move to the GPU (CLAUDE.md "GPU compute first", ROADMAP R10).
- Instancing for trees/grass is wanted (R9); the owner recalls navmesh/NPC bugs — a dedicated nav audit is part of S1.
- Keep `README.md` human-readable and current; keep this file current.
- `tools/quat-mcp`: idiomatic Rust built on well-known crates (rmcp, serde, schemars, thiserror/anyhow, tokio-util codecs, tracing, clap) — never hand-roll what a standard crate does.

## Blockers

- **Release tags:** only the owner can push them (v0.2.0 next).
- **CI runner saturation:** with ~15 parallel workers, jobs queue for 40+
  minutes. During a release window, feature pushes are frozen and no extra
  runs are dispatched (LEARNINGS.md).
- **Local builds in cloud sessions:** vcpkg needs `codeload.github.com`, and
  the cloud proxy has refused it. CI is the source of truth for linking and
  tests. Single files can still be compile-checked locally against
  header-only dependency clones; see "Compile-checking without vcpkg" in
  [`DEVELOPMENT.md`](DEVELOPMENT.md) and the no-vcpkg lessons in
  LEARNINGS.md.

## Next steps

1. Merge #170, then #154; land the close-to-merge PRs as each goes green.
2. Re-review #144 and #141; fix #148's blocking items.
3. When the v0.2.0 set has landed, write the notes + bumps PR, run the dry
   run, and ask the owner to tag `v0.2.0`.
4. Then cozy-builder phase B (`sdk/v0.2.0`) and G16.2.
