# Status & handoff

**Read this first when you pick the project up.** It records what is in
flight, what is verified, what is blocked, and what to do next. Whoever ends a
work session updates it (keep it short — history belongs in git and
`ROADMAP.md`).

_Last updated: 2026-12-01 18:55 UTC by the orchestrator session `session_015P3uaHvjtKGZbT52tEQbCB` (new account; it took over from `session_012i2vySKTmnuwx1Gi4o8Q15`, which stopped on 2026-11-30 for a usage pause). This file and the PR bodies are the whole state; cloud sessions do not carry over between accounts._

## How work runs

As a software factory — see [`FACTORY.md`](FACTORY.md) (hourly Scanner and
Visual QA sessions open issues; one Reviewer session per PR; the live
orchestrator session fans issues and ROADMAP items out to worktree agents,
one `feat/<id>` branch + PR each) on top of the cycle mechanics in
[`CYCLE.md`](CYCLE.md) and the lessons in [`LEARNINGS.md`](LEARNINGS.md).
Feature PRs never edit `LEARNINGS.md` or this file; their lessons go in the
PR body under "Lessons for LEARNINGS" and the orchestrator carries them over.

## Current focus

The owner's release plan, re-ordered on 2026-11-29. Do not re-litigate it without the owner:

| Release | Theme | Contents |
|---|---|---|
| **v0.3.0** | vistas and weather | clouds v2 + AP + froxel fog, vista terrain, aerial perspective at range, weather, packaging fixes, world-clock SDK views |
| v0.4.0 | lighting and world | R15 GI, R16 water, R14 foliage, R24 decals, #212 / #246, #192, asset and texture import via MCP, look-target CI |
| v0.5.0 | editor | E1, E2, E3, E8 |
| v0.6.0 | shipping a game: **an RTS skirmish** | G21 RTS building blocks + the G21.5 sample skirmish, G6.1 in-game UI, G20 window and display modes (incl. starting a scene fullscreen), G11, P7, P8.1 |

**The engine's edge (owner, 2026-12-01): RTS building blocks (G21) plus a comprehensive MCP for debugging and editing (A14).** v0.6.0 ships an RTS skirmish as its sample game. A14 has one continuous worker (started 2026-12-02 00:35). Standing direction: **MCP and Claude Code should reach almost everything.** Anything a Lua script or the editor can do needs an MCP path too (the "MCP parity" rule below). The coverage audit is done (`docs/mcp-coverage.md`).

Decisions already made:

- macOS: ship through Vulkan-on-Metal (MoltenVK / KosmicKrisp) now; keep the RHI ready for a native Metal backend later (P2 seam, P5 backend).
- Audio: miniaudio. Scripting: Lua 5.4 + sol2 (G7).
- MCP: a Rust server (`tools/quat-mcp`, rmcp crate) bridging to the engine's loopback JSON-RPC endpoint; the engine never speaks MCP itself.
- Steam: Steamworks behind an engine interface; the owner must add the SDK manually (Valve partner download).

## Releases

- **v0.1.0** on `b6741a5`; **v0.2.0** on `8cbfa4d7` (2026-11-29). cozy-builder pins v0.2.0.
- **v0.3.0** on `8b4a1510`, published 2026-11-30 13:48 UTC with 9 archives; the `release.yml` run was green.
- Stale branches (`claude/release-v0.3.0-dryrun`, `feat/asset-import-293-wip`, `feat/mcp-parity-275-276-278-wip`) and the stray `V0.2.0` tag were deleted by the owner on 2026-12-01; the real `v0.2.0` stays. Sessions get HTTP 403 on branch deletes, so list future deletions here for the owner.
- Release steps: `docs/RELEASING.md`. Notes plus version bumps (`scripts/check-versions.py` lists every place), the dry run, then **the owner pushes the tag** (cloud sessions get HTTP 403 on tag pushes).

## Merged since v0.3.0 (2026-11-30)

- 2026-12-01 18:50: #340, the pinned, checksummed vcpkg-tool fetch (closes #308). It was the first merge after a 5-hour runner stall.
- 2026-12-02 09:18: #382, A14.2 crash and assert reports readable after the engine dies (closes #329; follow-ups #386).
- 2026-12-02 09:01: #371, one file per CI screenshot row (closes #369; ends the ci-screenshots.sh conflicts).
- 2026-12-02 08:35: #384, the basisu job-pool deadlock fix and thread-count-independent KTX2 cooks (closes **#361**, the Windows test hang).
- 2026-12-02 08:31: #372, A14.2 scene.query (closes #326; follow-ups #381).
- 2026-12-02 07:58: #366, scene and glTF asset paths confined to the project root (closes #363; TOCTOU follow-up #385). 06:5x: #364, G21 RTS design doc (owner's decisions recorded).
- 2026-12-02 06:19: **#285, R15.1 dynamic GI tier 0** (DDGI-style probe cache over a voxel scene, off by default; the original GI goal). gi-room shows wall colour bleed. Follow-ups: #344 toroidal voxel scrolling and R15.2 in ROADMAP. **Owner:** RTX 3070 timings per #285's "For the owner" section (target ≈1.5 ms for all GI passes).
- 2026-12-02 06:02: #377, cook stamps and the cooked-model cache key on the quat-cook binary hash (closes #376).
- 2026-12-02 05:50: #375, A14.3 project authoring over remote and MCP: input map, game.json, data files, build folder (#335).
- 2026-12-02 05:32: #357, CI per-job timeout-minutes (≈2× p95, cold-build headroom; closes #360) and the ocean-coast timeout + "Not rendered" reporting (closes #355).
- 2026-12-02 ~05:00: #373 animation.pose (part of #333) and #374 atomic scene.batch with rollback (#334), the first A14 merges.
- 2026-12-02 03:09: #316, clouds look pass: Eddington two-stream multiple scattering, closed overcast decks, mostly-cloudy seasons, grey night clouds, #310 speck fix (closes #157/#223/#246/#310/#341/#343). Look targets re-blessed (39 rows). Debt: sunset hue window pending the owner's #367 (ACES vs AgX); #368 IBL cloud fill; #351 cost (+40 % cloud pass).
- 2026-12-02 ~02:15: #362, per-test watchdog + test names on stderr (refs #361; the hang's root cause stays open, #370 follow-up).
- 2026-12-02 ~01:30: #352, glTF morph targets (load, animate, GPU compute pass before skinning; closes #302; overlay port for #353; follow-ups #350, #359).
- 2026-12-02 ~00:37: #342, FBX import (ufbx) and declared commercial licences in asset_import / quat-cook (closes #338). Packaging option A; KTX2 loose images are #354.
- 2026-12-02 00:36: #322, S10 look-target CI: 40 scenes checked against blessed references with FLIP and Lab bands (closes #321). Follow-up S10.4: move CAPTURE_CHECKS flags into targets. #316 re-blesses 39 rows (cloud look).
- 2026-12-02 ~00:09: #314, G15.2 follow camera with Lua hooks (closes #309; covers #305's first point via `camera.active.set`). #358, ocean.heights batch bounds + float wrap (closes #356; follow-up #365).
- 2026-12-01 23:48: #349, CI caches pinned tool downloads (verified digests) and apt `.deb`s (#348); macOS runs on PRs only for macOS-relevant paths (owner-approved), always in the queue and on master. Verify the skip on the first renderer-only PR run.
- 2026-12-01 22:08: #323, the macOS editor crash when moving between displays (closes #320). Owner: the 2-minute manual Mac check is in the PR body. Follow-up #339.
- 2026-12-01 ~20:45: #318, fog cluster binning + IBL reflected bindings (#212 parts 2–3, ticks R13.3).
- 2026-12-01 ~20:30: #315, glTF animation fixes (#301 skin hierarchy, #302 morph part, #300); #313, terrain texture sets (#187 + #295). #352 (morph targets) retargets to master.
- 2026-12-01 19:52: #292, R14.1 wet ground (puddles, wet albedo/roughness, the wet normal in its own target). Follow-up #347.
- 2026-12-01: #282 R16.1 FFT ocean (renders checked: only the 3 ocean rows are new).
- 2026-12-01:
  - #291: MCP parity for editor selection, audio state and `profile_reset` (#279, #280).
  - #294: `asset_import` (#293). Every review finding is fixed, plus a DNS filter for private addresses. **The owner smoke-tests the live sources on master.**
- #284 and #297 (STATUS handoffs), #286 (MCP parity: `scene.duplicate`, `input.inject_device`, `asset.list`), #296 (CI network retries).
- `c36c8251`: the CI screenshot merge for single-shard PR runs (#299; it closes once a PR's screenshots publish again).

## Merged on 2026-11-29 / 30

- **Rendering:**
  - #145 clouds v2 (Nubis), aerial perspective, froxel fog;
  - #150 terrain material layers;
  - #183 CDLOD far field to the horizon;
  - #181 vista terrain (R27.1);
  - #169 precipitation;
  - #214 exposure key / dusk compensation;
  - #283 v0.3.0 notes and version bumps; #274 (#271) ambient estimate from the live atmosphere;
  - #178 R27.4 aerial perspective at range + height fog;
  - #263 lightning strike requests in the registry context.
- **SDK and packaging:**
  - #216 v0.2.0;
  - #266, which ships engine runtime data and the `mcp` folder, checks versions, and fixes the Windows star-field path;
  - #269 fixes the Windows release smoke (cp1252);
  - #267 bounds glTF accessors (security; follow-ups in #268).
- **CI:**
  - #244 tiers (light PR tier, full queue tier) plus sccache;
  - #258 `ci:full` label re-run;
  - #240 action bumps;
  - #272 Linux job timeout of 180 min.
- **Other:** #245 persisted pipeline cache, #250 S9.7.2 snapshot hooks, #239 editor input and app icon.

## Open PRs (2026-12-02 03:35 UTC)

Merge rule: CI green on every OS, no open blocking review, and every render row diffed against the **latest** master run (mean abs + max), with every unintended row over ~2 explained. cinematic and terrain-forest render in one of two states from run to run (#319, bistable). Signature before #316: 0.046/60 and 0.021/29; **since #316's sky (master 8b7b2263): 0.045/51 and 0.027/68**, with vista-valley ≤ 0.05/14. Table those two rows as #319 when the numbers match exactly.

| PR | What | State / next |
|---|---|---|
| #340 | #308 CI: pinned and checksummed vcpkg-tool download on every OS | Draft; CI running. Land first: the curl-618 flake failed 5+ jobs today. |
| #357 | #355 ocean-coast timeout + missing-row reporting, #360 per-job timeout-minutes | Review clean at 165815b6 (second master merge). **Auto-merge set.** Nit for later: a "bad look" row also lists on the Not rendered line. |
| R28 | Parallax occlusion mapping (owner request 08:25: brick walls etc.) | Worker `session_015P3uaJ7ghjP4yNfCKVSxjh` on `feat/r28-parallax-occlusion` (started 08:30): POM with pixel depth offset in the depth/shadow/velocity passes, self-shadowing, a material height channel, MCP parity, a CPU-reference GPU test and a brick/cobble screenshot scene. |
| #364 | G21 RTS design doc (`docs/design/rts.md`, docs only) | **Owner approved all nine §18 recommendations on 2026-12-02.** ROADMAP now has G21.0 sim core and G21.0b map bake plus the decisions, and mcp-coverage A14.4 links the doc (in #306). The design worker marks §18 decided in one push, then it queues. |
| #363 | Scene asset paths not confined at load (medium, security) | Worker `session_015P3uaLxxQs11tqqQTTBeGq` started 22:34, branch `fix/scene-path-confinement-363`. |
| #369 | Split ci-screenshots.sh rows into per-scene files (stops the central-list conflicts) | Worker `session_015P3uaMwPBhJbFEHQzaeERF` started 00:34, branch `feat/ci-screenshot-rows-369`. |
| A14 | Continuous MCP worker: #326 scene.query → #333 → #334 → #327 → #335 → the rest of docs/mcp-coverage.md | Worker `session_015P3uaMvEyTUSfnk2dTwyeH` started 00:35; it sends a design note before #327 and anything larger. |
| #366 | #363 confine asset paths in loaded scenes + glTF buffer/image URIs | Worker on CI. One confinement implementation (core::resolve_project_path on confine_to_root). Root-less entry points (SDK loaders, quat-cook) use the nearest game.json project. Reviewer when ready. |
| #372–#375, #378–#380 | A14 (MCP): #326 scene.query, animation.pose (#333a), #334 atomic scene.batch, #335 project authoring, render.pick (#333b), #327 Lua inspect/call/eval, #328 snapshot/diff | #373 and #374 review-clean, auto-merge set. #372: 3 blocking (integer equality, type mismatch, paging). #375/#378 CI fixes. #379/#380 drafts. Worker capped at 3 PRs in flight (02:35). |
| #306 | This file, LEARNINGS, ROADMAP G21 + A14, docs/mcp-coverage.md | Docs PR; queue when the queue is quiet. |

## Next steps (the owner's order; don't re-litigate it)

1. #282 is queued; check that it lands, then #292 (fix its puddle look after review).
2. Reviews for #285 (after `gi-room` is clean) and the new worker PRs as they leave draft. #291 and #294 merged.
3. Bugs and packaging first: #187 + #295 (worker running), then the clouds bundle #157 / #223 / #212 / #246 (worker running), then #184, #186, #191 and #213.
4. The animation bugs by severity: #301 (high), #302, #300 (worker running). Owner requests started on 2026-12-01: #309 (follow camera), #320 (Mac crash), #321 (look-target CI). Triaged and next when a slot frees: R24 decals and #192 (v0.4.0 scope, not started), #303 (.ogg has no decoder), #304 (`spawn_model` ignores `parent`), #305 (the `scene_update` teleport, the game-camera toggle and model invalidation are real; HUD text belongs with G6.1).
5. **Deferred by the owner (2026-12-01):** #324, Apple GPU performance. "Necessary, but can wait a little." Start it after the current worker wave; it needs the owner's M2 profiling runs.
6. **G21 RTS (owner, 2026-12-01):** v0.6.0's game, in ROADMAP. Its blocks start during v0.5.0 alongside G6.1. **A14 comprehensive MCP:** one continuous worker as soon as a slot frees up, working from the coverage audit. The design doc (`docs/design/rts.md`) is in progress; the owner reviews it.
7. **Owner-held, waiting for the owner's go:** cozy-builder G16.2 (unblocked by v0.3.0) and #257 bone attachments. No new roadmap items for now (the owner's request).

## Live sessions (account of 2026-12-01)

Workers: #285 `session_015P3uaHLmUfhMfsw3cLofvQ`, #292 `session_015P3uaJrzSGS5wWXF5LigWF`, #313 `session_015P3uaMgMoNcQQyPYKWsKQq`, #314 `session_015P3uaKxHDMdNzWeSec5Ghq`, #315 `session_015P3uaKscR83KtCdPbqgchj`, #316/#318/#341 `session_015P3uaKXYRvRa3iBTdgBUxD`, #322 `session_015P3uaJcuMj4hzMbF4xxpv4`, #323 `session_015P3uaHUxrGufU99XYu81Eh`, #340 `session_015P3uaHsfqULYdM87AUcK9S`, #342 `session_015P3uaLURRyADbC3bk8r5Bn`.
Reviewers: #285 `session_015P3uaKMRy4o1DWV9qyFjbt`, #292 `session_015P3uaJ4GZws141xBnuktZN`, #314 `session_015P3uaMiMcUUht94H6d9WnK`, #318 `session_015P3uaKtx3RPBDtDQCHmEdm`, #322 `session_015P3uaHnT4hhGBx8TBmvooB`, #323 `session_015P3uaHryAwthviaYJM1A5J`.
Scanner `session_015P3uaLz5PQp5SDxnbAiXyk` (minute 32), Visual QA `session_015P3uaKhwVpEW4DsUHpFafo` (minute 5), orchestrator `session_015P3uaHvjtKGZbT52tEQbCB` (minute 33, branch `claude/kind-heisenberg-ur6962`).

Scheduled tasks (recreated 2026-12-01, as in FACTORY.md): `quat-3d improvement cycle (this session)`, `quat-3d factory: hourly scan` and `quat-3d factory: hourly visual QA`.

**Durability rule (owner, 2026-11-30):** usage can hit 100 % at any time, and the owner must be able to continue from a new account with only GitHub.
- Workers commit and push compiling WIP at every step, and at least every ~30 min.
- They keep their PR body's Handoff section current after every push.
- While a PR's CI run must finish, WIP goes to `feat/<id>-wip` (no PR, so no CI).
- The orchestrator deletes `-wip` branches after merge and keeps this file current in a docs PR.

## cozy-builder (`quat3d/cozy-builder`, tools still reach it as `tomerab1/cozy-builder`)

- **cozy-builder#6 (G16.1 phase B)** merged 2026-11-30. The game runs on SDK v0.2.0 with its native module and player, seasons, and packaged smoke tests on three OSes. The id stays `io.github.tomerab1.cozy-builder`.
- **G16.2** starts after v0.3.0 is tagged and the owner says go. It needs #256's views, and #266 lets it drop the `content: mcp` and starless-night workarounds.
- **The orchestrator merges cozy-builder PRs** (owner, 2026-11-30), with the same rule as quat-3d.

## How the factory runs (owner's standing rules)

- **Merges go through the merge queue** (`enable_pr_auto_merge` with MERGE; a direct merge returns 405). Read `head.sha` right before queueing. After each queue wave, check every auto-merge PR against master's log: a run killed by a timeout drops the PR silently.
- **Render check before merge:** diff every row against master (mean abs + max). Explain every unintended row over ~2, or it blocks the merge.
- **One Reviewer session per PR.** If a review is overdue, check the session's status; the text may be stuck behind a blocked message.
- Workers never edit `LEARNINGS.md` or `STATUS.md`; lessons go in their PR body.
- **MCP parity:** a feature reachable from Lua, the editor or scene JSON ships with its MCP path in the same PR, or the PR says why not.
- Release tags are pushed by the owner. cozy-builder PRs are merged by the orchestrator.
- **Never spend the owner's free usage reset.** The orchestrator provisions workers itself (owner, 2026-11-30: "you provision agents that work on features based on the roadmap and your decisions"); at the usage warning level, at most ~4 workers at once, and idle sessions are reused for read-only work.
- S9 per-file registration (#129 / #158): components, inspectors, remote modules and tool groups live in their own files with `order` / `after`; never add to a central list.
- CI runners are the bottleneck, but durability comes first: push WIP at least every ~30 min (a push cancels the PR's previous run). Never use `[skip ci]`, and don't dispatch extra runs needlessly.

## Known issues

- #255 (now an R14 feature): grass hides rain puddles. Not a #183 regression: #183 un-buried grass that the old terrain had buried (see #183's body).
- #223: cloud streaks remain in `physics` (gone in `vista`); #157 flat cloud bases.
- #212: the cloud look pass, plus a faint 2-pixel checker in near dense clouds (from the #145 render check).
- #251: editor screenshots depend on the CI cache state.
- #237: macOS paravirtual GPU tests (KTX2 BC vs ASTC).
- #109: the macOS GPU test step is informational.
- #254: CLAUDE.md is out of date: it describes a core thread pool that does not exist (`OceanPrefetcher` and others use their own `std::thread`), and its repository layout shows the original design.

## Standing instructions from the owner

- 2026-12-02: **Modal GPU credits: $30 per month (the plan allowance, resets on the 1st; owner confirmed 07:35); never spend more** (owner). The #387 guard: $25 default, $29 hard cap per month. MODAL_TOKEN_ID/SECRET are in the Default environment, so every session can read them. Only the orchestrator, or a session it starts for GPU work with a stated cap, uses Modal. Use `modal run` only, with function timeouts and no deploy/keep-warm, and log the cost of every run here. Ledger: two probes (`session_015P3uaJyDVQvTwYDyBz5Qum`, 3 L4 runs; `session_015P3uaJisnY6XAyN2VKqZPQ`, 1 L4 run), **< $0.06 total, about $29.94 left**. **Result: Modal's L4 runs NVIDIA Vulkan 1.4** (driver 620.70.06), with dynamic_rendering, sync2, descriptor_buffer, mesh_shader and ray tracing, once the image has the glvnd/EGL libraries (`libglvnd0 libgl1 libglx0 libegl1 libgles2 libx11-6 libxext6`). Instance and device creation are verified; a real draw under gVisor is not yet. Owner OK'd the runner (07:00): **PR #387** (`session_015P3uaLq1BeNzk2eygge4hL`; reviewer `session_015P3uaJfZ7QfgM9vSpBcmCN`). First real-GPU run, at 07:20 on an L4: 452 pass and **16 fail only on NVIDIA**; validation is clean, and lavapipe passes all 471. Filed: **#389 (high) GI ignores occlusion** (8 GpuGi tests; it blocks the GI timings; worker `session_015P3uaJLabBZFaGz8KBPzW8`, Modal cap $1), #388 night IBL, #390 instance LOD, #391 cloud-noise bake, #392 terrain height, #393 PBR blue +3 %, plus the #237 half-float ULPs. NVIDIA on Modal has no VK_EXT_headless_surface, so profiling needs an offscreen present mode (issue to follow). Modal spend this month: **$0.037**.
- **2026-12-01: the orchestrator may cancel superseded CI runs** (owner's permission, given in chat). Allowed: merge-queue builds for an entry that was removed or rebuilt, and PR runs for a head that is no longer the PR's head. Never cancel the newest run of a PR, a live queue entry's current build, or a master push run, which publishes the screenshot baselines. Workers don't cancel runs.

- Keep `src/main.cpp` thin — new features get their own modules (S7).
- No very long files: aim under ~600 lines per `.cpp`, split past ~1000 (S8).
- Tests in GoogleTest under `tests/`; no new `run_*_self_test()` functions.
- Behaviour/shader node editors use `imgui-node-editor` (thedmd, vcpkg port).
- Use compute shaders wherever data-parallel work can move to the GPU (CLAUDE.md "GPU compute first", ROADMAP R10).
- Keep `README.md` human-readable and current; keep this file current.
- `tools/quat-mcp`: idiomatic Rust built on well-known crates (rmcp, serde, schemars, thiserror/anyhow, tokio-util codecs, tracing, clap) — never hand-roll what a standard crate does.

## Blockers

- **CI runner capacity (2026-12-01, owner action).** Nothing merged from about 14:00 to 16:25. Every merge-queue entry runs a full macOS job, and with about 6 queue builds plus PR runs, GitHub cancels macOS jobs ("not acquired by Runner of type hosted"). A cancellation drops the PR from the queue (#323 twice, #340 once). The orchestrator re-queues infra drops. **Owner levers:**
  - set the `master` ruleset's merge-queue "Maximum pull requests to build" to 2;
  - add macOS capacity: a larger plan, or a self-hosted runner such as the owner's M2.

  Owner (2026-12-01) approved lighter macOS work on PRs: the macOS job runs on a PR only for macOS-relevant paths, and always in the merge queue and on master (added to PR #349 with the #348 tool cache; verify on the first renderer-only PR run after it lands). The queue-concurrency setting and a self-hosted M2 runner are still the owner's to do.
  Workers were told to push only when they need a CI result. #348 (cache pinned tools) cuts per-run downloads and the HTTP 618 failures.
- **2026-12-01 19:52:** #292 (R14.1 wet ground) merged; #314, #322 and #285 were told to merge master. **At 05:35:** queue #375, #377, #285 (GI; renders = master + new gi-room rows). Auto-merge on #371. #372 re-merging master (list conflicts with #373/#374). Reviews: #378 clean (render confirm pending), #366 started, #382/#384 not ready yet. **#361 root cause found by #362's watchdog:** a basisu job-pool deadlock inside libktx's KTX2 encode (terrain-layer cook test); worker `session_015P3uaKAwwGKCs5kVBmnPbi` on `fix/ktx-basisu-deadlock-361`. Auto-merge set (join on green CI): #357, #373, #374. #285 needs a master merge (conflict with #352 in mesh files). #323 merged 22:08 after 4 macOS-capacity drops. **Windows test hang #361 (high):** engine_tests_cpu hangs right after the ACL clip-compression tests, intermittently (#313 at 13:33, #285 at 20:42); worker `session_015P3uaMfPWoNkUcgpktf2ZQ`. Re-run Windows on a PR when it shows that signature. #323 has been dropped 3× on macOS capacity, re-queued each time. At 19:30 the 18:50 queue builds were past macOS and Linux tests and waiting on Windows (~35 min) and the screenshot shards. Those obsolete queue builds finished on their own by 21:35 (the orchestrator may now cancel superseded runs; see Standing instructions). **Ready behind them:**
  - #314 (merges master after #292; it conflicts in `scripts/ci-screenshots.sh`);
  - #313 and #322 (CI);
  - #315 (CI on c0daff56).

- **Release tags:** only the owner can push them (v0.3.0 next).
- **Merge-queue latency:** the full tier takes ~2 h per PR on Linux (#270).
- **Usage:** the new account's 7-day limit read "allowed" on 2026-12-01. Four workers run; drop to the ~4-worker cap at the warning level.
- **Local builds in cloud sessions:** vcpkg needs `codeload.github.com`, which the proxy may refuse. A no-vcpkg build works for most targets (`~/deps/build-local.sh`; see the #181 notes). CI is the source of truth.

## Starting fresh on a new account

Cloud sessions, their IDs, containers and scheduled tasks do not carry over; only the GitHub repos do. To resume:

1. Read, in order: `CLAUDE.md`, this file, [`LEARNINGS.md`](LEARNINGS.md), [`FACTORY.md`](FACTORY.md), [`CYCLE.md`](CYCLE.md), `ROADMAP.md`, and [`RELEASING.md`](RELEASING.md) before any release work.
2. List the open PRs and issues, with the GitHub MCP tools or REST (`repos/quat3d/quat-3d/pulls?state=open`). Do the same for cozy-builder.
3. Resume each PR from **its branch and its PR body**. Every body has "Verified", "Open" and usually "Handoff" sections. Renders are on the `ci-screenshots` branch under `runs/pr-<n>/<sha>/`.
4. Run one worker session per PR you resume, and one Reviewer session per PR that needs a review.
5. Recreate the scheduled tasks from [`FACTORY.md` "Scheduled tasks"](FACTORY.md#scheduled-tasks).

- 2026-12-02 09:35: **Release packaging has been broken on master since 2026-11-30, unnoticed** (the owner's Mac test build, run 46843004056, failed). Mac and Linux are missing packaging/licenses/spdx/MPL-2.0.txt; on Windows, fetch-polyhaven `--cook-with` lacks `.exe`. Worker `session_015P3uaLAXQxC5gXkcurjAEj` on `fix/release-packaging` also adds a packaging check to CI. Once its CI is green, the orchestrator dispatches release.yml on that branch for the owner's #323 Mac test.
- 2026-12-02 09:36: **Owner: top priority is fast PR feedback ("don't want to wait 60 mins for a PR").** S11.3 headless present (#394): worker `session_015P3uaJ2jY85ZRGLkDS6sfv`, `feat/s11-headless-present`, Modal cap $0.50. S11.5 step 1 (three PR shards plus a tighter render classifier): the Modal runner worker `session_015P3uaLq1BeNzk2eygge4hL`, `feat/ci-faster-pr-screenshots`. Then step 2: screenshots and GPU tests on Modal in the merge queue.
- 2026-12-02 09:45: **Owner chose: CI screenshots on a Modal GPU** (S11.5 step 2), top priority with S11.3. The Modal runner worker does Phase A (GPU tests in CI now) on `feat/ci-modal-gpu`, then Phase B (screenshots) once #394 lands. **Owner action pending:** add Actions secrets MODAL_TOKEN_ID / MODAL_TOKEN_SECRET.
- 2026-12-02 10:00: S11.5 Phase A is draft **#406** (feat/ci-modal-gpu, stacked on #387): GPU tests on a Modal L4 in CI, with every failure mode falling back to lavapipe and the daily pacing cap. The owner has added the Actions secrets. Incident: a crash loop of about 10 min (≤ $0.29) on the first run, now fixed with a client deadline. Policy: block only on failures beyond `tests/gpu_known_failures.txt`, and not required until a clean day. #404 (three PR shards plus classifier) is back with its worker for 3 classifier holes.
- 2026-12-02 10:25: **Backlog control (owner OK).** Scanner and Visual QA now run every 4 h (cron changed; the new rules are in FACTORY.md and were sent to their sessions, because a routine's prompt can only be edited from its own session): ≤ 2 issues of medium+ severity per run, and low-severity findings go into rolling `[papercuts] <area>` issues. Reviews file one follow-up issue per PR. Label `backlog` is on the 80 open non-bug issues, so the open *bug* count is the health number. Cleanup closed #156, #159, #166, #226, #325 and #402 (dupe). **Next once worker slots free:** batch-fix workers, e.g. remote/net hardening (#71, #75, #249, #385) and build papercuts (#101, #213, #241, #194).
- 2026-12-02 10:35: Queue: #378 building, #387 queued. Auto-merge set: #404 (Windows re-run pending). #395 and #397 waiting for CI and render checks (reviewer-OK). S11.3 headless is draft **#405** (byte-identical headless vs Xvfb on lavapipe; remote and profile headless OK). S11.5 Phase B is draft **#407** (= #406 + #405): GPU screenshots on a Modal L4 run **alongside** lavapipe until the owner approves GPU references, then a repo variable switches them to replace the shards. Assets go into a hashed Modal image layer rather than a 0.6 GB upload per run. Packaging fix #403 and R28 POM #400: CI running.
- 2026-12-02 11:40: The queue dropped **#378** (GpuPick validation error, an unaligned copy offset; GPU tier is queue-only), taking #387's first attempt with it; #387 was re-queued at 10:59. The A14 worker is fixing #378 with ci:full. **#397** queued (renders = known noise; no GPU code). #404 in the queue. The GPU batch worker (`session_015P3uaJLabBZFaGz8KBPzW8`) has drafts #410 (vista host-read barrier), #411 (#388 env-bake barrier), #412 (capture-settle: the async-load race behind most L4 screenshot "bugs") and is working on #413 (owner-reported GI dark leak). Its L4 verifications wait for the owner's direct approval in that session, or the UTC reset.
- 2026-12-02 11:55: **Owner verified #323 on macOS** (Retina + 2 Dells): the DPI/font crash is fixed. The owner's "2-minute Mac check" item is done.
