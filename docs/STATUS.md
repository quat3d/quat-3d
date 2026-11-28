# Status & handoff

**Read this first when you pick the project up.** It records what is in
flight, what is verified, what is blocked, and what to do next. Whoever ends a
work session updates it (keep it short — history belongs in git and
`ROADMAP.md`).

_Last updated: 2026-11-28 20:30 UTC (v0.1.0 prepared; the tag waits for the owner)._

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

Decisions already made (do not re-litigate without the owner):

- macOS: ship through Vulkan-on-Metal (MoltenVK / KosmicKrisp) now; keep the
  RHI ready for a native Metal backend later (P2 seam, P5 backend).
- Audio: miniaudio. Scripting: Lua 5.4 + sol2 (G7).
- MCP: a Rust server (`tools/quat-mcp`, rmcp crate) bridging to the engine's
  loopback JSON-RPC endpoint; the engine never speaks MCP itself.
- Steam: Steamworks behind an engine interface; the owner must add the SDK
  manually (Valve partner download).

## Release v0.1.0

- **Prepared at master `b6741a5`** (#152's notes on top of #138's merge
  `19d37a8`). The release dry run passed on Linux, Windows and macOS:
  run 46178505819 (`workflow_dispatch` on `19d37a8`; `b6741a5` only adds
  lines to `docs/releases/v0.1.0.md`).
- **The tag waits for the owner.** Cloud sessions cannot push tags, so the
  owner creates `v0.1.0` on `b6741a5` ([`RELEASING.md`](RELEASING.md)).
- Master has since moved to `b050696` (#147, then the leftover deltas of
  #126 and #132); those commits are not in `b6741a5`.

## Merged since the last update

Earlier on 2026-11-28: trains #93 and #120, then #96 (release notes,
licences), #102 (E8.5), #111 (G5.1/G15.1), #114 (P8 SDK) and #124. Since
then:

- #138 — macOS: no UNORM views of the swapchain on MoltenVK before 1.4.3;
  stacked on a preview branch, it also landed #126 and #132 (release
  blockers).
- #152 — v0.1.0 notes for the MoltenVK and packaged-build fixes.
- #147 — CI: per-PR screenshot publish group; authenticated Vulkan SDK
  action.
- #126 — packaged-player crashes found by the release smoke tests
  (leftover delta after #138).
- #132 — MoltenVK: no atomics through buffer-device-address pointers
  (leftover delta after #138).

## In flight (open PRs)

| PR | Item | State |
|---|---|---|
| #154 | A11.2 scene-change events + MCP resource subscriptions | draft |
| #151 | R9.4.1 GPU per-view instance culling (GBuffer, shadow cascades) | draft |
| #150 | R26 terrain material layers + foliage alpha quality (fixes #15) | draft |
| #149 | HiDPI rendering: pixel-density window, editor viewport, auto render scale | draft |
| #148 | R23.2.1 dynamic meshes, generator specs, village scene | draft |
| #145 | R13.4 / R13.3 volumetric clouds v2, aerial perspective, froxel fog | draft |
| #144 | R23.1 geometry kernel (`engine_geometry`) | draft |
| #143 | R9.3 grass v2 (fixes #119) | ready |
| #141 | #136 fix: Slang 2025.12 + cook-time spirv-val gate | draft |
| #140 | G17.1 native game modules | draft |
| #139 | R21 one sun owner per mode: HDRI vs world clock (fixes #121) | ready |
| #137 | R20.x closest-depth footprint for DoF / motion blur after TAAU (fixes #115) | ready |
| #135 | G19.1 terrain edit layers | ready |
| #134 | R25.1 season state + climate | draft |
| #133 | A11.1 MCP tool surface: annotations, structured output, resources | ready |
| #131 | G18.1–G18.3 splines, curve networks, stroke capture | ready |
| #129 | S9 conflict-resistant registration | ready |
| #127 | R22.2.1 night sky slice 1 (owns the #142 exposure fix) | draft |
| #125 | S CI hardening: warnings as errors, supply chain, validation layer | draft |
| #123 | #110 GPU fault handling: device-lost path with recovery save | ready |

## Known issues

- **#109** — the macOS GPU test step is informational, not blocking.
- **#136** — cooked SPIR-V is invalid under current spirv-val (Slang
  explicit layouts); fix in #141.
- **#142** — #127's auto-exposure washes out daylight scenes and crushes the
  back-lit cinematic; fix in #127.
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
- Merge a cycle PR once its CI is fully green (CYCLE.md "Merge rule").
- `tools/quat-mcp`: idiomatic Rust built on well-known crates (rmcp, serde, schemars, thiserror/anyhow, tokio-util codecs, tracing, clap) — never hand-roll what a standard crate does.

## Blockers

- **Release tag:** only the owner can push `v0.1.0` (see above).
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

1. Owner: tag `v0.1.0` on `b6741a5`, and confirm the Mac flicker is gone
   with #138.
2. Land #141 (#136) and #127 with its #142 fix; land the ready PRs one at a
   time as each goes green, merging `master` into a PR only when GitHub
   reports a conflict.
3. Run `release.yml` as a dry run on the merge result before any later
   release train, and before the next tag.
4. Start ROADMAP items in priority order as agents free up (8 at most).
