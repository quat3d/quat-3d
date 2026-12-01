# Status & handoff

**Read this first when you pick the project up.** It records what is in
flight, what is verified, what is blocked, and what to do next. Whoever ends a
work session updates it (keep it short — history belongs in git and
`ROADMAP.md`).

_Last updated: 2026-12-01 12:45 UTC by the orchestrator session `session_015P3uaHvjtKGZbT52tEQbCB` (new account; it took over from `session_012i2vySKTmnuwx1Gi4o8Q15`, which stopped on 2026-11-30 for a usage pause). This file and the PR bodies are the whole state; cloud sessions do not carry over between accounts._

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

**The engine's edge (owner, 2026-12-01): RTS building blocks (G21) plus a comprehensive MCP for debugging and editing (A14).** v0.6.0 ships an RTS skirmish as its sample game. A14 has one continuous worker once a slot frees up. Standing direction: **MCP and Claude Code should reach almost everything.** Anything a Lua script or the editor can do needs an MCP path too (the "MCP parity" rule below). A coverage audit is still to do.

Decisions already made:

- macOS: ship through Vulkan-on-Metal (MoltenVK / KosmicKrisp) now; keep the RHI ready for a native Metal backend later (P2 seam, P5 backend).
- Audio: miniaudio. Scripting: Lua 5.4 + sol2 (G7).
- MCP: a Rust server (`tools/quat-mcp`, rmcp crate) bridging to the engine's loopback JSON-RPC endpoint; the engine never speaks MCP itself.
- Steam: Steamworks behind an engine interface; the owner must add the SDK manually (Valve partner download).

## Releases

- **v0.1.0** on `b6741a5`; **v0.2.0** on `8cbfa4d7` (2026-11-29). cozy-builder pins v0.2.0.
- **v0.3.0** on `8b4a1510`, published 2026-11-30 13:48 UTC with 9 archives; the `release.yml` run was green.
- **Owner to delete** (this account's sessions get HTTP 403 on branch deletes): `claude/release-v0.3.0-dryrun`, the merged `feat/asset-import-293-wip` and `feat/mcp-parity-275-276-278-wip`, and the stray `V0.2.0` tag (capital V).
- Release steps: `docs/RELEASING.md`. Notes plus version bumps (`scripts/check-versions.py` lists every place), the dry run, then **the owner pushes the tag** (cloud sessions get HTTP 403 on tag pushes).

## Merged since v0.3.0 (2026-11-30)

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

## Open PRs (2026-12-01 12:45 UTC)

Merge rule: CI green on every OS, no open blocking review, and every render row diffed against master (mean abs and max), with every unintended row over ~2 explained. **PR runs differ from master in `cinematic` (max 60) and `terrain-forest` (max 29) whatever the PR changes (#319: 1 shard vs 3).** Also diff against a render-neutral PR run (`runs/pr-291/5dcb5e5d`).

| PR | Branch | What | State / next |
|---|---|---|---|
| #282 | `feat/r16-1-fft-ocean` | R16.1 FFT ocean | **In the merge queue** at 51341a01. Its renders are checked (table on the PR): only the 3 ocean rows are new. After it lands, the owner deletes `feat/r16-1-fft-ocean-wip`. |
| #285 | `feat/r15-1-gi-probes` | R15.1 GI tier 0 | Draft, worker running. Washed-out frame: root-caused and fixed (environment-map normalisation, Lazarov 2013; the IBL specular reflected the whole sky inside a closed room). Amortised probe updates are added (`gi.update_period`). Next: the gi-room render check, then the owner's RTX 3070 timing. The orchestrator decides when it is ready. |
| #292 | `feat/r14-1-wet-ground` | R14.1 wet ground | Ready at 3cbb18c8; Windows re-running (vcpkg flake). Reviewer running. The render comment flags the season-spring puddle: a near-white mirror that shifts exposure, dark speckles, a black wedge. It needs a fix worker after the review (the original worker is gone). Lands after #282. |
| #313 | `feat/terrain-sets-187-295` | #187 + #295 custom terrain sets, shipped in packages | Draft, worker running. |
| #314 | `feat/g15-2-follow-rig` | G15.2 follow camera, Lua hook, game camera over MCP (#309, owner request) | Draft, worker running. |
| #315 | `feat/anim-301-302` | glTF animation: skinning hierarchy (#301), u16 joints (#300), node TRS + morph targets (#302) | Draft, worker running. |
| #316 | `feat/clouds-look-157-223-212-246` | Clouds look pass, #223 streaks, #310 specks, #246 rain clouds | Draft, worker running (head 33e63410; render table pending). |
| #318 | `feat/r13-4-11-fog-ibl` | #212 items 2–3: fog-volume cluster binning (ticks R13.3), reflected IBL bindings | Draft, same worker as #316. |
| #322 | `feat/s10-look-targets` | S10 look-target CI (#321, owner request for v0.4.0) | Draft, worker running. |
| — | `feat/editor-dpi-crash-320` | #320: macOS editor crash on moving to a display with a different scale (null ImFontBaked after `atlas.Clear()`) | Worker running; the PR opens on first push. The owner checks it on their Mac. |
| #306 | `claude/kind-heisenberg-ur6962` | This file and LEARNINGS | Docs PR. Queue it when the queue is quiet. |

## Next steps (the owner's order; don't re-litigate it)

1. #282 is queued; check that it lands, then #292 (fix its puddle look after review).
2. Reviews for #285 (after `gi-room` is clean) and the new worker PRs as they leave draft. #291 and #294 merged.
3. Bugs and packaging first: #187 + #295 (worker running), then the clouds bundle #157 / #223 / #212 / #246 (worker running), then #184, #186, #191 and #213.
4. The animation bugs by severity: #301 (high), #302, #300 (worker running). Owner requests started on 2026-12-01: #309 (follow camera), #320 (Mac crash), #321 (look-target CI). Triaged and next when a slot frees: R24 decals and #192 (v0.4.0 scope, not started), #303 (.ogg has no decoder), #304 (`spawn_model` ignores `parent`), #305 (the `scene_update` teleport, the game-camera toggle and model invalidation are real; HUD text belongs with G6.1).
5. **Deferred by the owner (2026-12-01):** #324, Apple GPU performance. "Necessary, but can wait a little." Start it after the current worker wave; it needs the owner's M2 profiling runs.
6. **G21 RTS (owner, 2026-12-01):** v0.6.0's game, in ROADMAP. Its blocks start during v0.5.0 alongside G6.1. **A14 comprehensive MCP:** one continuous worker as soon as a slot frees up, working from the coverage audit.
7. **Owner-held, waiting for the owner's go:** cozy-builder G16.2 (unblocked by v0.3.0) and #257 bone attachments. No new roadmap items for now (the owner's request).

## Live sessions (account of 2026-12-01)

| Role | Session | Branch / notes |
|---|---|---|
| Orchestrator | `session_015P3uaHvjtKGZbT52tEQbCB` | `claude/kind-heisenberg-ur6962`; hourly check-in at minute 33 |
| Worker R15.1 | `session_015P3uaHLmUfhMfsw3cLofvQ` | #285 |
| Worker terrain sets | `session_015P3uaMgMoNcQQyPYKWsKQq` | #313 |
| Worker animation | `session_015P3uaKscR83KtCdPbqgchj` | #315 |
| Worker clouds | `session_015P3uaKXYRvRa3iBTdgBUxD` | #316, #318 |
| Worker follow camera | `session_015P3uaKxHDMdNzWeSec5Ghq` | #314 |
| Worker editor DPI crash | `session_015P3uaHUxrGufU99XYu81Eh` | `feat/editor-dpi-crash-320` |
| Worker look-target CI | `session_015P3uaJcuMj4hzMbF4xxpv4` | #322 |
| Reviewer #292 | `session_015P3uaJ4GZws141xBnuktZN` | |
| Scanner | `session_015P3uaLz5PQp5SDxnbAiXyk` | hourly at minute 32 (rotation: rhi → renderer → scene …) |
| Visual QA | `session_015P3uaKhwVpEW4DsUHpFafo` | hourly at minute 5 |

Seven workers are running, against CYCLE.md's limit of 8. Drop to ~4 at the usage warning level.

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

- Keep `src/main.cpp` thin — new features get their own modules (S7).
- No very long files: aim under ~600 lines per `.cpp`, split past ~1000 (S8).
- Tests in GoogleTest under `tests/`; no new `run_*_self_test()` functions.
- Behaviour/shader node editors use `imgui-node-editor` (thedmd, vcpkg port).
- Use compute shaders wherever data-parallel work can move to the GPU (CLAUDE.md "GPU compute first", ROADMAP R10).
- Keep `README.md` human-readable and current; keep this file current.
- `tools/quat-mcp`: idiomatic Rust built on well-known crates (rmcp, serde, schemars, thiserror/anyhow, tokio-util codecs, tracing, clap) — never hand-roll what a standard crate does.

## Blockers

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
