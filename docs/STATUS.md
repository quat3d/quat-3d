# Status & handoff

**Read this first when you pick the project up.** It records what is in
flight, what is verified, what is blocked, and what to do next. Whoever ends a
work session updates it (keep it short — history belongs in git and
`ROADMAP.md`).

_Last updated: 2026-11-30 14:00 UTC by the orchestrator session `session_012i2vySKTmnuwx1Gi4o8Q15`. **Usage paused until Saturday evening**: every session stops; resume from this file, the PR bodies' Handoff sections and FACTORY.md "Scheduled tasks"._012i2vySKTmnuwx1Gi4o8Q15`. This file and the PR bodies are the
whole state; cloud sessions do not carry over between accounts._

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
| v0.6.0 | shipping a game | G6.1 in-game UI, G20 window and display modes (incl. starting a scene fullscreen), G11, P7, P8.1 |

Standing direction: **MCP and Claude Code should reach almost everything.** Anything a Lua script or the editor can do needs an MCP path too (the "MCP parity" rule below). A coverage audit is still to do.

Decisions already made:

- macOS: ship through Vulkan-on-Metal (MoltenVK / KosmicKrisp) now; keep the RHI ready for a native Metal backend later (P2 seam, P5 backend).
- Audio: miniaudio. Scripting: Lua 5.4 + sol2 (G7).
- MCP: a Rust server (`tools/quat-mcp`, rmcp crate) bridging to the engine's loopback JSON-RPC endpoint; the engine never speaks MCP itself.
- Steam: Steamworks behind an engine interface; the owner must add the SDK manually (Valve partner download).

## Releases

- **v0.1.0** on `b6741a5`; **v0.2.0** on `8cbfa4d7`, published 2026-11-29 17:49 UTC (9 archives). cozy-builder pins v0.2.0.
- A stray `V0.2.0` tag (capital V) points at the same commit; the owner deletes it.
- **v0.3.0 tagged by the owner on `8b4a1510`** (2026-11-30 ~13:48 UTC). The dry run was green with all 9 archives. The tag's release run (`release.yml` run 46432237224) was in progress at 14:00. **First thing on resume:** check that it published the GitHub Release with 9 archives and the notes from `docs/releases/v0.3.0.md`. If it failed, diagnose it (a re-tag needs the owner). Delete the leftover branch `claude/release-v0.3.0-dryrun` (the proxy refused the delete; the owner can do it).
  - The release dry run on master `1be5dab8` was green on all three OSes, with all 9 archives uploaded by upload-artifact v7.
  - The Windows smoke test passes again (#269).
  - #266's star-field check passed on every OS in a verify run.
  - Steps: release notes `docs/releases/v0.3.0.md` plus version bumps (`scripts/check-versions.py` lists every place), then the dry run, then **the owner pushes the tag**. Cloud sessions get HTTP 403 on tag pushes.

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

## Open PRs (2026-11-30 14:00)

Merge rule: CI green on every OS, no open blocking review, renders checked numerically against master. Every PR body has What / Verified / Open / **Handoff**; resume from the branch + body (+ the `feat/<id>-wip` branch named there).

| PR | Branch | What | State / next |
|---|---|---|---|
| #284 | `claude/status-handoff` | This file, FACTORY docs-only wording, lessons | Docs-only; queued twice and dropped twice by transient CI network errors. Re-queue (auto-merge MERGE). |
| #286 | `feat/mcp-parity-275-276-278` | MCP parity: `scene.duplicate`, `input.inject_device`, `asset.list` (#275, #276, #278) | Review clean (both blockers fixed at 7acebe7b); auto-merge on; check it landed. Leftovers: unnamed descendants get an empty name; large embedded-buffer glTFs land in `unchecked`. |
| #282 | `feat/r16-1-fft-ocean` | R16.1 FFT ocean, shading, buoyancy | Head eba9dd23 (all pushed). Review clean at eba9dd23 (clock fix, det::sincos heading, render-lead clamp). Remaining: confirm eba9dd23's renders (ocean rows vs e7df8c1e, the rest vs master c44834b7), then queue. Follow-ups #289, #290. |
| #285 | `feat/r15-1-gi-probes` | R15.1 GI tier 0 (voxel + DDA tracer, DDGI probes, cascades) | Draft, head f51eb91f (normal bias 0.25). At cedabfde the corner seam and blotches are fixed and the bleed passes the `--red-excess` check. **Still blocking:** with GI on, `gi-room` is washed out (desaturated walls, pale box, hazy ceiling; see the orchestrator's PR comment). Suspect GI double-counting the sky/IBL diffuse, or exposure. Check with the indirect-only view; re-check the wall-base marks at f51eb91f. R15.2 list is in the PR. Then performance (owner, RTX 3070): per-pass GPU timing via `profile_capture`, amortised probe updates, target ~1.5 ms at 1080p; see the PR comment. Tier 2 (ray query) follows R15.1. |
| #291 | `feat/mcp-parity-279-280` | MCP parity: editor selection (#279), audio state / profile_reset / module-method docs (#280) | Draft, head 5dcb5e5d; take out of draft and review once CI is green. |
| #292 | `feat/r14-1-wet-ground` | #255 + #202: one `standing_water` module drives puddles (concavity + flow) and grass thinning | Draft, head 034642a1; CI green apart from the screenshots; render table pending (expected: season-spring/autumn change in the foreground hollow). Land after #282 (shared weather/frame-graph code). |
| #294 | `feat/asset-import-293` (head 773efbe3) | #293 `asset_import`: Poly Haven, ambientCG, Kenney, Quaternius, Poly Pizza (key), Sketchfab (token), OpenGameArt, URL, local file; licences, provenance, CREDITS | Ready (out of draft); CI green on 773efbe3. **Next: start its Reviewer session** (close look at confirm.rs `extra`, policy.rs `confirm_when`; held for the usage pause). The ROADMAP A13 edit is reverted at 773efbe3. Owner smoke-tests the sources on their machine (list in the PR). Follow-ups at merge: quat-pack ships assets/CREDITS.md; plugin userConfig for the keys. |
| #296 | `feat/ci-network-retries` | CI: curl/apt/Invoke-WebRequest/brew retries + 3-attempt vcpkg clone in setup (two queue drops on #284: Slang download 500, apt 503) | Orchestrator-reviewed, no blockers; auto-merge on. If Windows setup fails with "parameter cannot be found", the steps need `shell: pwsh` (`-MaximumRetryCount` is PowerShell 7+). |

## Next steps

1. **Release:** confirm v0.3.0 published (above).
2. **Queue / merge:** #284, #286, the CI-retry PR, then #282 once its renders are confirmed.
3. **Reviews:** #285 (after gi-room is clean), #291, #292, #294; one Reviewer session each.
4. **Next work, bugs and packaging first:** #187 + #295 (ship the terrain sets in packages; custom terrain texture sets), then the clouds bundle #157/#223/#212/#246, then medium bugs #184, #186, #191, #213.
5. **Owner-held:** cozy-builder G16.2 (unblocked by v0.3.0; waits on the owner's go), #257 bone attachments. The owner asked not to add roadmap items now (ships/floaters can wait).

## Live sessions (2026-11-30; they do not carry over to a new account)

| Role | Session | Notes |
|---|---|---|
| Orchestrator | `session_012i2vySKTmnuwx1Gi4o8Q15` | hourly check-in task at minute 33 |
| Worker #270 | `session_012i2vyTp8DcuDAMeku5ZKef` | #281 |
| Worker R15.1 | `session_012i2vyT87vFWfEkAYpmonMd` | `feat/r15-1-gi-probes` |
| Worker R16.1 | `session_012i2vyRVSmWRLpmokDKj37X` | #282 |
| Worker MCP parity | `session_012i2vyT2ZYh8geyyFYrbyY9` | `feat/mcp-parity-275-276-278` |
| Reviewer #274 | `session_012i2vyVaZhckZoLKQTzBxeT` | |
| Reviewer #281 | `session_012i2vyVcDQpmRDAh9rkCxvY` | |
| Scanner / Visual QA | `session_012i2vyTyubF5jNPBRKmpzez` / `session_012i2vyTWnw2oHFrqz3i4TDu` | created before the repo move: cannot write to quat3d/quat-3d, so they send findings to the orchestrator, which files them |

**Durability rule (owner, 2026-11-30):** usage can hit 100 % at any time and the owner must be able to continue from a new account with only GitHub. Workers commit and push WIP (compiling) at every step and at least every ~30 min, and keep their PR body's Handoff section current after every push. While a PR's CI run must finish (a PR push cancels it), WIP goes to `feat/<id>-wip` (no PR, so no CI), and the PR body's Handoff names its head; the orchestrator deletes `-wip` branches after merge. The orchestrator keeps this file current in a docs PR.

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
- #254: CLAUDE.md describes a core thread pool that does not exist.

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
- **Usage:** the 7-day limit is at the warning level, so new workers need the owner's go.
- **Local builds in cloud sessions:** vcpkg needs `codeload.github.com`, which the proxy may refuse. A no-vcpkg build works for most targets (`~/deps/build-local.sh`; see the #181 notes). CI is the source of truth.

## Starting fresh on a new account

Cloud sessions, their IDs, containers and scheduled tasks do not carry over; only the GitHub repos do. To resume:

1. Read, in order: `CLAUDE.md`, this file, [`LEARNINGS.md`](LEARNINGS.md), [`FACTORY.md`](FACTORY.md), [`CYCLE.md`](CYCLE.md), `ROADMAP.md`, and [`RELEASING.md`](RELEASING.md) before any release work.
2. List the open PRs and issues, with the GitHub MCP tools or REST (`repos/quat3d/quat-3d/pulls?state=open`). Do the same for cozy-builder.
3. Resume each PR from **its branch and its PR body**. Every body has "Verified", "Open" and usually "Handoff" sections. Renders are on the `ci-screenshots` branch under `runs/pr-<n>/<sha>/`.
4. Run one worker session per PR you resume, and one Reviewer session per PR that needs a review.
5. Recreate the scheduled tasks from [`FACTORY.md` "Scheduled tasks"](FACTORY.md#scheduled-tasks).
