# Status & handoff

**Read this first when you pick the project up.** It records what is in
flight, what is verified, what is blocked, and what to do next. Whoever ends a
work session updates it (keep it short — history belongs in git and
`ROADMAP.md`).

_Last updated: 2026-11-30 07:10 UTC. This file and the PR bodies are the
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
- **v0.3.0 is ready to tag once #256 and #178 land.**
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

## Open PRs

Both are in the merge queue. Merge rule: CI green on every OS, no open blocking review, renders checked.

| PR | What | State |
|---|---|---|
| #178 | R27.4 aerial perspective at range + height fog | Renders accepted at a169b28a; delta review (e1) resolved by a header note + #271. Queued. |
| #256 | P8.1 world clock / Sun / season SDK views (fixes #173) | Review fixes in; re-queued after a `docs/sdk.md` conflict with #181 (d7998693). |

## Next steps

1. **Land #178 and #256**, then the v0.3.0 notes and bumps PR, the dry run, and the owner's tag.
2. **#178's worker takes #271** (the ambient estimate from the live LUTs, with a non-default-medium test) plus the vista.json cloud base, in one PR.
3. **#255 (high):** the mountain-forest foreground stream has been buried under grass since #183. Check it against master's renders and fix it before v0.3.0 if possible.
4. **#257 bone attachments** (the owner's agent needed a lantern in a hand). Waiting on the owner's go, because usage is at the warning level.
5. **#270:** split the full-tier Linux CI job. Each queue run takes ~2 h; the target is ≤ 50 min.
6. **Reversed-Z (R27.2.3):** a fresh session. Use #183's handoff notes (view_clip.hpp near/far, rain occlusion keeps the shadow convention, fixture in terrain_cdlod_gpu_test.cpp).
7. **MCP parity:** a coverage audit (Lua and editor actions vs MCP tools). File the gaps as issues.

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
- **Never spend the owner's free usage reset.** At the usage warning level, start no new worker sessions without the owner's go; reuse idle sessions where their brief allows.
- S9 per-file registration (#129 / #158): components, inspectors, remote modules and tool groups live in their own files with `order` / `after`; never add to a central list.
- CI runners are the bottleneck: batch commits and push once per CI run. Never use `[skip ci]`, and don't dispatch extra runs needlessly.

## Known issues

- **#255 (high):** the foreground stream in mountain-forest and the season scenes is buried under grass (since #183).
- #208 / #222: horizon and vista-haze bands. Re-check after #178.
- #223: the vista foreground cloud is streaked.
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
