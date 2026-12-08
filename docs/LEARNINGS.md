# Learnings

Lessons from past cycles: what went wrong or cost time, and the rule that
prevents it. Every session and every worker brief reads this file. Add new
entries at the top of their section; when one keeps recurring, promote it
into CLAUDE.md or the brief template in [`CYCLE.md`](CYCLE.md).

## Agents and orchestration

- **A new account's environment blocks the hosts the factory needs** (2026-12-02): Modal needs `api.modal.com` *and* the function input plane (`input-plane.us-east.modal.com`); `gpu_tests.py --branch` downloads CI bundles from GitHub's artifact storage (`productionresultssa<N>.blob.core.windows.net`); vcpkg needs `codeload.github.com`. Each surfaced as a separate failure. → On a new environment, allow all of them up front (STATUS lists them). A Modal client that dies mid-launch can leave its ephemeral app running, and `gpu_tests.py` then refuses to start: stop only that app id (`modal app stop -y <id>`), never every app (CI's may be live).
- **An unquoted heredoc stripped a review's text** (#405 reviewer): `$`-expressions and backticks in the review body were expanded by the shell. → Post review JSON from a quoted heredoc (`<<'EOF'`) or a file.
- **An orchestrator that waits for hourly check-ins lets red CI sit for an hour** (2026-12-02, new account: #395's Windows failure was found only when the owner asked why nothing moved). PR event subscriptions don't cover PRs another account opened, CI success or the merge queue. → From the first minute, run `scripts/orchestrator/watchdog.py` in the background (it polls every PR's checks, mergeability, the queue, master and new issues and exits on the first actionable change); handle the events, then re-arm it. A failed check gets a root cause and an owner (worker or a new small worker) within minutes.
- **"[skip ci]" in a worker's commit is refused as undermining oversight.**
  Workers were told to mark WIP pushes `[skip ci]` to protect a queued run;
  the permission classifier refused the #150 push, and heads pushed that way
  carried no CI. → Never use `[skip ci]`. To avoid replacing a queued run,
  batch commits locally and push them together; if a head has no run,
  dispatch `ci.yml` on the branch (its checks attach to the same SHA).
- **Give workers branch names their own brief allows.** The orchestrator
  asked a worker briefed "push only to feat/ branches" to use
  `fix/sdk-stable-headers-189`; the classifier refused the push. → Name new
  branches inside the worker's allowed prefix (`feat/*`).
- **Stale green runs hid two more POLICIES breaks.** After #170, #134
  (season tools) and #135 (terrain tools) both lacked #133's `POLICIES`
  rows; each was green on a run that predated #133. Both were caught only
  because their workers merged master before merge. → A PR's merge run must
  include every master merge that touched its files or a shared contract
  (`overlap.sh`-style check: master merges since the run started vs the
  PR's files plus registration/policy files); otherwise merge master and
  re-run.
- **A reviewer's suggested fix can break a project rule.** cozy-builder#4's
  reviewer suggested rebuilding `ci-screenshots` as an orphan commit with
  `--force-with-lease`; the worker opened #5 doing so, which would have
  force-pushed a shared branch from CI. It was cancelled before its publish
  job ran. → Reviewers check their suggestions against CLAUDE.md; workers
  treat a suggestion that contradicts a rule as a question for the
  orchestrator, not a task.
- **Sessions cannot download Actions artifacts** (the blob host is blocked),
  so renders that live only in artifacts are invisible to reviewers and
  Visual QA. → Every repository the factory reviews publishes CI screenshots
  to a `ci-screenshots` branch (`runs/<pr-N or branch>/<sha>/`).
- **ROADMAP IDs collided across PRs.** The orchestrator added "R26 vista
  terrain" while #150 (open) already used R26 for terrain materials; it was
  renumbered to R27 (#182). → Before adding a ROADMAP ID, grep open PRs'
  diffs of ROADMAP.md (`git fetch origin pull/<N>/head`) as well as master.
- **Briefs must carry the docs rule.** The R27 briefs told workers to edit
  STATUS.md and LEARNINGS.md, contradicting the rule below; corrected by
  message. → Worker briefs say "lessons go in the PR body under Lessons for
  LEARNINGS; never edit STATUS.md or LEARNINGS.md".
- **Semantic merge conflicts between green PRs.** #133 made every quat-mcp
  tool group declare `POLICIES`; #131 added a spline group without one. Both
  PRs were green on their own, and after both merged master's quat-mcp no
  longer compiled (`cannot find value POLICIES in module spline_tools`;
  fixed by #170). → Before merging a PR that changes a shared contract (a
  trait or registration requirement, a schema, a central rule), make sure
  its CI ran against the current master (merge master or re-run CI), not
  the master it branched from.
- **Pinned "canonical order" tests are themselves central lists.** S9 (#129)
  removed the central registration lists but left the `EngineComponents` /
  `InspectorSections` order tests, which every component PR edited, so they
  conflicted again. S9.1 (#158) replaced them with per-file `order` /
  `after` constraints. → When removing central lists, also look for tests
  and docs that enumerate the same set.
- **A PR merged minutes before its worker's review-fix push strands the
  fixes.** #151 merged while its worker was still writing the review fixes,
  so they missed the merge and were cherry-picked onto master as #168.
  → Before merging, check that the PR's head is the worker's final commit, or ask. If
  fixes are stranded, cherry-pick them onto a fresh branch from master and
  open a follow-up PR.
- **CI runner saturation stalls a release.** With ~15 parallel workers
  pushing, GitHub's runners queued jobs for 40+ minutes, and the release PRs
  waited behind feature runs (v0.1.0, 2026-11-28). → Freeze feature pushes
  during a release window and batch commits; never re-run or dispatch extra
  runs then.
- **Cloud sessions cannot push tags.** The git proxy refuses tag pushes
  (HTTP 403). → The owner creates release tags; the orchestrator prepares
  the release commit and its dry run.
- **`merge_pull_request` needs the exact 40-character head SHA.** → Read
  `head.sha` from the API right before merging; never reconstruct it.
- **A stacked fix PR can land the PRs it was built on.** #138 was built on a
  preview branch that carried #126 and #132; once it was green, merging it
  landed all three at once. → Then the original PRs merge `master` and land
  only their leftover deltas.
- **Workers' own permission checks may refuse pushes**, to branches outside
  their brief and sometimes to their own branch. → Never push for a worker;
  surface the refusal to the owner. (This replaces the older rule that the
  orchestrator pushes a blocked worker's `feat/*` branch itself.)
- **Two branches split the same file two ways (A10.1 × G7).** #54 and #22
  each split `physics_world.cpp` into `physics_world_impl.hpp` +
  `physics_queries.cpp`; the train merge hit add/add conflicts with a design
  disagreement hidden inside. → A worker that splits a file another open PR
  touches says so in its PR body; the orchestrator lands one split first and
  the other branch merges it. Settle cross-PR design choices on one PR and
  record them in the merge commit.
- **The worktree isolation guard refuses complex shell commands** (heredocs
  with quotes, `cd` into computed paths, git on paths it cannot verify). A
  worker loses turns retrying them. → Write edit scripts / build scripts as
  files in the worker's scratch subdirectory and run them with one plain
  command; run git only as simple commands inside the worktree. If writes
  outside the worktree are refused too (P4), keep helper scripts and build
  outputs under the worktree's ignored `build/` and run them as
  `python3 build/...` / `bash build/...`.

- **Interleaved work on several issues is costly to split into per-issue
  commits.** A9 built #37–#39 in one working tree; splitting needed
  hunk-picking (`git apply --cached` of a filtered `git diff`), and one hunk
  mixed two issues, so the first staged commit did not compile — caught only
  because the staged tree was exported (`git checkout-index -a
  --prefix=<dir>/`) and compile-checked on its own. → Commit each issue as
  soon as it is done; when a split is unavoidable, compile-check the staged
  tree, not the working tree.
- **Worktree-isolated agents get compound shell commands refused.** `cd`
  into a computed path, heredoc scripts, or `sed -i 'a\'` next to a `git`
  call are rejected as unverifiable. → Write edit scripts to the
  scratchpad and run them with a plain `python3 <script>`; run `git`
  commands on their own from the worktree root.
- **`origin/master` moves under a worktree agent.** Worktrees share the
  repository's refs, so another session's fetch can advance `origin/master`
  mid-task: A9 merged one master and then restored two files "from
  `origin/master`", silently taking them from a newer one. → Resolve merges
  against the merge's own parent (`HEAD^2`, or a SHA noted when merging),
  never a moving ref.
- **Merge `master` into a long-running feature branch before handing it
  back.** A9's branch base was overtaken by A8 (#17) and G8 during the work;
  merging `origin/master` at the end (7 conflicts in remote / quat-mcp
  files) and re-running the checks there saves the orchestrator the same
  resolution with less context.
- **Unpushed worktree commits die with the container.** Worker agents push
  their `feat/<id>` branch to origin after every commit (owner's rule,
  2026-11-27). `feat/**` pushes don't trigger CI, so they never cancel a
  running build.
- **Worktree agents start from `master`, not the session's branch.** Two of
  six agents on 2026-11-27 began on a commit predating the code they were
  meant to extend. → Every brief states the base commit and makes the agent
  verify `git log` and `git checkout -B <branch> <sha>` first.
- **Reviewers' findings must be re-verified before fixing.** Audits are
  confident even when wrong; each finding is traced in the code before work
  starts (and recorded as verified/rejected in `audit/`).
- **Give parallel agents a written contract when their work meets.** The
  engine remote API and the Rust MCP server were built in parallel against
  the method table in `remote-control.md`; write the contract first.
- **Agents must not edit STATUS.md / ROADMAP.md** — the orchestrator owns
  them; parallel edits always conflict.

## Build and CI

- **An installed header may not include a private one** (#660). `scene.hpp` is installed with the SDK; including the non-installed `fog_volume.hpp` from it failed CI's `layering_check`. → After touching anything under `include/engine/`, run `cmake -DROOT=$PWD -P cmake/CheckLayering.cmake` (about a second); views over private components go in a private header (`src/app/frame_views.hpp`).
- **Local test binaries without vcpkg** (#657, #661). A GPU test binary can be linked from the check-compile libraries with `lld --unresolved-symbols=ignore-all`, compiling fastgltf + simdjson + Lua from source and cooking shaders with the real slangc into `QUAT_COOKED_SHADER_DIR` (about 15 min the first time). Jolt builds from the header clone in about 5 min with the engine's check-compile flags (`-std=c++17 -O1 -fno-exceptions -fno-rtti`), so physics tests run too. A container restart loses this harness: rebuild it before claiming a local `--validation` run (#666).
- **A clean merge-tree is not a clean build** (#654, 2026-12-06). #654's CI
  ran before #649 merged; #649 renamed the type #654's new code used, and the
  queue build failed although `git merge-tree` was clean. → Before queueing,
  run `git log $(git merge-base origin/master <pr>)..origin/master -- $(git
  diff --name-only <base> <pr>)`; if a merged PR touched the same files, ask for
  master merged in and a fresh green run first.
- **Size job timeouts for a cold dependency build** (#357). Merge-queue runs restore only master's cache, so they build vcpkg ports cold after any bump; a timeout sized on warm runs strands the bump in the queue (a re-run only continues within the same run). Use ~2× p95 per job (DEVELOPMENT.md table) and re-measure when a job grows.
- **A screenshot row that fails must be visible outside the red job** (#357, #355). It used to show as "—" on the ci-screenshots table and read as "no change". Rows carry their timeout, rows at ≥ 80 % of it warn, and `entry.md` lists every scene without an image on a "Not rendered" line.

- **With `GTEST_BRIEF` and a piped stdout, the last stderr line is the only position a hung run reports** (#362). stdout is block-buffered (4 KB) and lost when ctest kills the process. CI sets `QUAT_TEST_PROGRESS=1`, and the per-test watchdog names a hang within 120 s (CPU) instead of 900 s.
- **Before calling a hang new, search older failed jobs for the same last line** (#361 had three occurrences, not two). Repeating the suspect window blindly (300× on Windows) didn't reproduce it; keep the watchdog on so the next natural occurrence names its test and stacks.

- **vcpkg can build in a plain cloud container** (A14 worker, #378). The proxy refuses github.com archive URLs, but `git clone` works, and GitHub's tarballs are byte-identical to `git archive --format=tar --prefix=<repo>-<ref without v>/ <tag> | gzip -n` (default level). Use an `X_VCPKG_ASSET_SOURCES="x-script,<script> {url} {sha512} {dst}"` script that clones and archives, so downloads pass vcpkg's SHA-512 check, and export `GIT_LFS_SKIP_SMUDGE=1` (archives hold LFS pointer files; KTX failed without it). This replaces the "no-vcpkg local build" workaround for full local builds; see #378's body for the script.
- **A pass that must match what the GBuffer shows reuses its programs, not copies** (#378). Pick entry points live in the same Slang modules and share `gbuffer_shade`'s body order, so they inherit every future material, alpha or LOD change; a SPIR-V test pins that each twin's discard behaviour matches.

- **`gh api` corrupts binary responses unless you ask for raw** (#322). With `Accept: application/vnd.github.raw+json` it failed on PNGs ("transform: short source buffer"). For binary files through the contents API use `-H "Accept: application/vnd.github.raw"`.
- **Look-target bands are calibrated on the published PNG, not the PPM** (#322). The PNG is 2× box-downscaled, so thresholds read differently (twilight glare share 26 % on the PPM vs 17.5 % on the PNG). Calibrate on the PNG the reference is blessed from; it's also the only one a session can read.
- **Append new test classes at the end of a shared test file** (#322). Two PRs adding classes at the same anchor in `check_capture_test.py` conflicted with #285 and #292. Also `git merge-tree` against every open PR that touches the file.

- **A public header goes in three lists** (#314): `docs/sdk.md`, `cmake/Quat3dSdkHeaders.cmake` and the §3.4 table of `docs/design/cozy-builder.md`; `sdk_docs_check` compares all three. Run `cmake -DROOT=$PWD -P cmake/CheckSdkDocs.cmake` after adding one.
- **Changing a sample game's camera breaks the tests that drive its old one** (#314). `tests/app/coin_collector_camera_test.cpp` and `tests/script/demo_test.cpp` run Coin Collector with its scripts; grep `tests/` for the scene and script names before changing a sample.

- **A macOS-only red in the merge queue on a PR that skipped macOS** (#349's PR tier) means `scripts/ci-changes.sh`'s `macos` path list missed something (extend it), or the PR needed `ci:full`. The tier trades macOS compile coverage of renderer and gameplay code for runner capacity: Apple clang/libc++ and `uint64_t` vs `unsigned long` differences break only there.
- **A cache verifier must cover everything the consumer uses** (#349). The sccache action puts its whole tool-cache directory on PATH, so checking only the binary's digest left room for a shim.
- **Shared tool caches are saved only by default-branch pushes** (#348). PR and merge-queue cache scopes are private to their ref, so a cache saved from a PR helps nobody else. To demo a master-only cache from a PR, push a temporary "PR saves too" commit and revert it in the next push.
- **apt caching:** `_apt` cannot read `/home/runner`, and docker-clean style hooks empty `/var/cache/apt/archives`. Point `Dir::Cache::Archives` at a separate directory (e.g. `/var/cache/apt/quat-archives`) created before the restore and handed to `_apt` (#348).
- **After caching downloads, grep the warm run's log for every `releases/download`** (#348). vcpkg itself fetches the CMake it needs from GitHub releases during configure, which stayed invisible until the other tools stopped downloading.

- **A PR that conflicts with its base gets no `pull_request` CI run** (#87).
  GitHub cannot build the merge commit, so it skips the workflow without
  showing a failure. → When a push starts no run, check the PR's
  `mergeable_state` (`dirty`) first.
- **A concurrency group shared across PRs cancels their queued jobs**
  (#147). GitHub holds one pending job per group and a newer one replaces
  it, even with `cancel-in-progress: false`. → Scope groups to the PR or
  ref; serialise a shared resource inside the job (append-only commits plus
  a retry on a lost push race), not with a repository-wide group.
- **Third-party actions that call the GitHub API need the job token**
  (#147). Anonymous calls share the runner's 60/hour limit, which busy days
  exhaust. → Give such actions the job's token.
- **A vcpkg build hides missing PUBLIC link dependencies** (P8). vcpkg puts
  every header in one include directory; installing against separate
  prefixes showed `engine_physics` and `engine_core` using glm in public
  headers without linking it. → A third-party include in a public header
  means a PUBLIC link.
- **`$<BUILD_INTERFACE:${LIST}>` splits on the list's `;`** (P8). → Wrap
  path lists such as FindLua's in an imported target, and recreate it in the
  package config.
- **Hand-written export lists rot** (P8). Master added `engine_weather`, and
  the SDK export would silently have lacked it. → Derive the list from the
  build, and keep a configure-time link-graph check that refuses an engine
  target linking a non-exported local target.
- **Headers and the install can be checked without vcpkg** (P8). A stand-in
  prefix of `INTERFACE IMPORTED` targets over the `~/deps` header clones is
  enough to configure, generate the export, build the static libraries,
  install and run the header test. Only linking needs the real libraries.
- **A real configure + link also works without vcpkg** (R13.1). Point CMake
  at a prefix of locally built libc++ dependencies (SDL3, Jolt, fastgltf,
  recast, GNS, GTest, VMA, EnTT with their CMake configs) instead of the
  vcpkg toolchain, with `FETCHCONTENT_FULLY_DISCONNECTED=ON` and
  `FETCHCONTENT_SOURCE_DIR_ACL` / `_RTM`. It links `game` and
  `engine_tests` as CI does, so missing CMake entries show up as link
  errors. → Check `df` first, and rerun ninja after editing CMake lists
  mid-build (the running build links the old target list).
- **Shader and C++ checks without vcpkg or slangc** (R20). Ubuntu's
  `libvulkan-memory-allocator-dev libgtest-dev libglm-dev
  nlohmann-json3-dev libvulkan-dev` let `g++-13 -std=c++23 -fsyntax-only`
  check RHI and renderer files (clang 18 with libstdc++ has no
  `std::expected`); PyPI's `slangpy` bundles the Slang compiler
  (`create_device` on lavapipe, `load_module`, `link_program`). → Prove the
  check is real with a deliberately broken copy first; it never replaces
  CI's build and GPU tests.
- **Dependency headers for compile checks come from conda-forge** (R4). With
  the GitHub proxy limited to this repository, conda-forge has entt, Jolt,
  SDL3, VMA, gtest, Tracy, Lua and sol2; crates.io's `dear-imgui-sys` /
  `dear-imguizmo-sys` vendor ImGui docking and ImGuizmo; apt's `googletest`
  builds a libc++ GoogleTest. → Try these mirrors before calling a compile
  check impossible, and say which versions differ from vcpkg's pins.
- **Killing a wrapper orphans the game it started** (R20, R21, cinematic
  showcase). `timeout` or a stopped task on a script running `xvfb-run game`
  killed only the wrapper; about a dozen games kept rendering on lavapipe
  for hours and held the 4-core container at load 50–70, so a full build
  took two hours instead of twenty minutes. → Run the game under `timeout`
  inside `xvfb-run`, in its own process group (`setsid` plus a `trap` that
  signals the group, as `scripts/render-shots.py` does), and afterwards
  check `pgrep -af build/game`, killing only your own leftovers.
- **The shared container can be 15× oversubscribed** (R4: load 64 on 4
  cores with about five agents building). → Start the real build in the
  background first and get fast feedback from `scripts/check-compile.sh` on
  the changed translation units meanwhile.
- **`check-compile.sh` over the whole tree outlasts a background command's
  time limit** (G5). → Batch the run, or rely on CI for the full tree.
- **Tracy's `TRACY_ON_DEMAND` is not free in a privileged process** (R4).
  The client starts kernel sampling and context-switch tracing at startup
  whenever it may (root in containers, administrator on Windows). → Run
  headless tests and benchmarks there with `TRACY_NO_SYS_TRACE=1`. vcpkg's
  port has no loopback-only option, so the overlay `ports/tracy` builds the
  client with `TRACY_ONLY_LOCALHOST`.
- **A local editor build must compile `src/main.cpp` with `ENGINE_EDITOR`
  too** (R14). `Application`'s members differ between the builds, so a
  non-editor `main.o` in an editor binary corrupted it at startup
  ("SDL_Init failed: No available video device"). → Recompile main,
  `src/app/*`, `shader_hot_reload.cpp`, `imgui_pass.cpp`, `src/editor/**`,
  ImGui, imgui-node-editor and ImGuizmo with the define; the rest is shared.
- **Code compiled into several executables is checked in each
  configuration** (P4). Train #93 grew `RemoteBridge` members that
  `quat-player-shipping` compiles out (`QUAT_SHIPPING`), and
  `check-compile.sh` (editor defines only) showed nothing. → It now also
  compiles `src/app/` and `src/player/` without the editor and with
  `QUAT_SHIPPING`; a library holding `#ifdef ENGINE_EDITOR` code is built
  once per configuration.
- **Remote-only wiring stays out of the shared world library** (P4).
  `quat_player_shipping_has_no_remote` flagged remote data types
  (`CameraPose`, a stored `TerrainStatus` callback) wired in the library the
  shipping player shares. → Wire them per executable (`Application`,
  `RemoteBridge`) under `!QUAT_SHIPPING`, and reproduce the check with
  `nm -C` on the shipping objects before pushing (`DEVELOPMENT.md`).
- **A conflicted list is resolved as the union of both sides** (P4). Taking
  one side of `engine_editor`'s source list dropped the E8 shell's 24
  sources, and `game` failed to link after a CI round-trip. → After the
  merge, confirm every `src/` and `tools/` `.cpp` is in a CMake list and
  nothing the other side added was dropped
  (`git diff <other-parent> -- CMakeLists.txt | grep '^-'`).
- **A signature changed while resolving a conflict has callers outside the
  merge's file list** (R14). The train merge gave
  `WorldRuntime::build_scene` a new parameter; every merged file compiled,
  but `tests/app/world_runtime_physics_test.cpp` broke CI. → `grep -rn` the
  name over `src/` and `tests/` and compile-check every caller.
- **Tests must not call third-party functions the engine configures away**
  (R21). `hdr_decode_test.cpp` used `stbi_write_hdr_to_func`, which the
  engine's `STBI_WRITE_NO_STDIO` removes, so `engine_tests` failed to link
  in CI. → Encode test inputs with a small encoder under `tests/support/`
  (`rgbe_encode.hpp`).
- **OS-dependent fakes derive "host" and "foreign" from `host_target()`**
  (P4). A fake that refused `windows-x64` as "not the host OS" failed on
  Windows, where it is the host. → Never name a fixed OS as foreign.
- **A test deleted a file it still had open** (A10.1, Windows). Linux allows
  it; Windows refused, the throwing `std::filesystem::remove` raised, and
  with exceptions off MSVC aborted the whole CPU test binary (`0xc0000409`,
  no test name under `GTEST_BRIEF`). → Scope streams before removing their
  files, and use the `std::error_code` overloads of `std::filesystem`
  everywhere. To find the aborting test, use the last log line plus the
  alphabetical link order of `tests/**`.
- **Budget landscape renders on lavapipe before art-directing them** (R14).
  The mountain showcase costs ~2.5 s per 720p frame for terrain, lighting
  and post; the distant forest stays cheap only with low-poly models, and
  grass adds ~0.8 s. → Iterate composition on a CPU heightmap preview and a
  few 12-frame renders; render 30 frames only for the keepers. Timings vary
  ±30 % while other agents share the machine.
- **Scene-level numbers can be checked locally without vcpkg** (R14).
  Linking the real `src/terrain` and `src/scene/scatter.cpp` into a small
  harness (header-only deps from conda-forge) reproduced CI's scatter counts
  exactly. → Check counts and slope statistics there instead of spending a
  CI round per guess.
- **A clean auto-merge can still break the build.** Merging master (#20)
  into the E8 branch raised no conflict, but master had renamed
  `WorldRuntime::clear_spin_entity` while the branch added a new call to it;
  the 40-minute forced rebuild failed late. → After any merge, compile-check
  the TUs both sides touched (`scripts/check-compile.sh` on the merge's file
  list) before starting a long build.
- **Hand-rolled local builds must rebuild dependents of changed headers.**
  The E8 worker's scratch build script recompiled a `.cpp` only when it was
  newer than its object; after a member was added to `EditorShell`, stale
  objects disagreed on its size and the game aborted in `free()` at exit
  (heap corruption, not a logic bug). → Scratch scripts rebuild every TU of a
  module when any of its headers is newer than the object (or use `FORCE=1`);
  a crash right after a header change is a stale-object suspect first.
- **The editor can be seen headless.** `QUAT_SCREENSHOT` copies the presented
  swapchain image, UI included; `scripts/editor-screenshots.sh` runs the
  game under Xvfb + lavapipe at 1600x900 with `QUAT_EDITOR_SELECT` /
  `QUAT_EDITOR_FOCUS` / `QUAT_EDITOR_LAYOUT=default` to pose it. CI's
  `showcase-editor` image was never broken, only useless: 1280x720 halved to
  640x360. Editor captures are taken at 1600x900 or larger without
  downscaling; the remote `view.screenshot` deliberately returns only the
  viewport image.
- **A full game build without vcpkg works in the container**: header clones
  in `~/deps` plus prebuilt `libJolt.a` / `libfastgltf.a` / SDL3 / GNS, and
  ImGui, ImGuizmo (tag 1.10), imgui-node-editor and Recast compiled from
  source, linked with `-lSDL3 -lGameNetworkingSockets -lvulkan`. It takes
  20-40 minutes of shared CPU from scratch; captures are then
  `scripts/editor-screenshots.sh <game> <dir> <prefix>`.
- **Don't tie the hitch clamp to the physics budget.** D2 first capped the
  sim frame dt at 1/15 s (8 physics substeps), so on slow machines (CI's
  lavapipe at 1-3 fps) the whole world ran several times slower than real
  time. The clamp is now 0.25 s (only true hitches are dropped) and frames
  above 1/15 s are sliced for physics; 1/15 s bounds only `debug.step`.
- **Half-float HDR targets overflow on mirror highlights (#45).** A punctual
  GGX peak of 1/(pi alpha^2) exceeds 65504 for alpha < ~0.003; some drivers
  round to +Inf (CI's lavapipe), others saturate (the container's), so the
  bug only showed in CI. Floor punctual roughness (0.089), clamp HDR writes
  (`lib/hdr.slang`), and test overflow with `<` 65504, not `<=`.

- **Look at every render you report on (issue #21).** A worker reported the
  physics demo "unchanged" after #7/#8 without opening the image; every box
  had fallen out of the world. Cause: `physics_system` creates bodies at
  `Transform.world`, and on frame 0 only `FlyCamera::create`'s `scene.tick()`
  had resolved those — #8 skipped it for the physics demo. → Systems resolve
  the transforms they read (`WorldRuntime::simulate` now does, every slice),
  and `tests/app/` drives the real `WorldRuntime` path (`game_world` library).

- **The real `game` runs locally under Xvfb + lavapipe.** Without vcpkg, a
  non-editor build links from the `~/deps` clones: build SDL3
  (`~/deps/sdl`, cmake, shared) and link libJolt / libfastgltf / GNS /
  Recast sources; then `scripts/ci-screenshots.sh <game>` renders the CI
  scenes (about 0.7 s per frame on 4 cores). libc++'s libunwind prints
  `__unw_add_dynamic_fde: bad fde` for every function lavapipe's JIT
  registers — hundreds of lines per run — so filter it before reading a log
  tail (the screenshot script does).
- **`git ls-files` + `check-compile.sh` catches includes lost in merges.**
  `skinning_pass.cpp` used `glm::mat4` with no glm include after S3.3
  removed the self-test that pulled it in.
- **The container disk is shared by every worktree agent and fills up.**
  During the A9 review fixes the volume hit 0 bytes free (command output was
  lost); quat-mcp's `target/` alone had grown to 11 GB, mostly
  `target/debug/incremental`. → Build Rust with `CARGO_INCREMENTAL=0` in
  agent worktrees, delete scratch build trees when done, and check
  `df -h /` before long builds.
- **Ad-hoc local test builds: cap parallel compiles at `nproc`.** Starting
  ~45 clang processes at once on a 4-core container crashed one with
  SIGBUS (exit 135), and a file edited while its object was compiling left
  an object newer than the source but built from the old text (a test
  silently missing). → Throttle (`while [ $(jobs -rp | wc -l) -ge 4 ];
  do wait -n; done`) and delete objects whose sources changed during a
  build.
- **The cloud container's proxy blocks api.polyhaven.com** (403 "no rule
  allows this host"; crates.io works). Network-facing tools are built
  against the documented API and tested offline: an in-memory fake behind
  an `Http` trait, plus a loopback HTTP stand-in for the real reqwest path.
- **reqwest 0.13's default TLS pulls in aws-lc-sys** (a CMake/C build);
  quat-mcp uses reqwest 0.12 with `rustls-tls-native-roots` (ring, the
  platform trust store, which also picks up the proxy CA).
- **Link the game executable locally after any merge that touches library
  targets.** R17 linked libktx into `game` directly while engine_asset only
  compiled against its headers; the tests (linking the full libktx) passed,
  but after the G8 merge engine_asset was re-emitted after `libktx_read.a`
  on the game's link line and GNU ld's single pass left the KTX2 symbols
  undefined (CI run 46028587322). A library now owns its archive dependency
  (engine_asset links libktx through a per-executable `QUAT_KTX_FULL`
  switch), and without vcpkg a stub prefix (`find_package` configs over the
  `~/deps` builds) is enough to configure and link `game` / `engine_tests`.

- **Local test builds must track header dependencies.** A scratch build that
  rebuilt only changed .cpp files linked objects compiled against an old
  class layout and crashed (R12). Compile with `-MMD -MF` and rebuild when
  any listed dependency is newer than the object.
- **Hand-compiling translation units proves neither that they are in a CMake
  target nor that they link.** G8.4 passed every `-fsyntax-only` check, but
  `game` failed to link: `compress_clips` was declared in
  `scene::gltf_detail` (internal.hpp) and defined in `scene`. → Before
  pushing, grep CMakeLists for every new `.cpp`, and for a new cross-file
  function compile caller and callee with `-c` and compare `nm` (the
  undefined symbol must match the defined one).
- **Local `-c` object caches go stale across merges.** A GPU test failed with
  "no Vulkan device" after master changed `rhi::Device`: unchanged test
  sources kept objects built against the old header. Rebuild from scratch
  after merging.

- **`--validation` silently runs without the layer when it isn't
  installed.** The container lacks the Khronos layer;
  `apt-get install -y vulkan-validationlayers` adds it (R10.2 ran its GPU
  tests under it, plus `VK_LAYER_ENABLES=VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT`
  for sync validation).
- **Parallel subagents share one scratchpad directory.** On 2026-11-27 two
  workers wrote `cc.sh` / `cook.sh` / `shaders/` at the scratchpad root and
  overwrote each other's build scripts (one script `cd`s into its own
  worktree, so the other would have compiled the wrong tree). → Each worker
  keeps its files in its own subdirectory (`scratchpad/<branch-or-agent>/`).
- **Jolt, Recast and GNS tests can run locally.** Jolt: build
  `~/deps/jolt/Build` with clang + `-stdlib=libc++`, `CPP_RTTI_ENABLED=OFF`,
  `CPP_EXCEPTIONS_ENABLED=OFF`, and compile the engine TUs with the same
  `JPH_*` defines and `-mavx2 -mbmi -mpopcnt -mlzcnt -mf16c -mfma` (read them
  from the generated `build.ninja`) plus `-DNDEBUG` (else `JPH::AssertFailed`
  is unresolved). Recast/Detour: compile `~/deps/recast/*/Source/*.cpp`
  directly. GNS: `apt install libprotobuf-dev protobuf-compiler libssl-dev`,
  build v1.4.1 as a shared library (default libstdc++ is fine — its API has
  no std types) and link the libc++ tests against it with an rpath.
- **Lavapipe's ICD file is `lvp_icd.json` on Ubuntu 24.04** (not
  `lvp_icd.x86_64.json`) — a wrong `VK_ICD_FILENAMES` gives
  `VK_ERROR_INCOMPATIBLE_DRIVER` from vkCreateInstance. CI globs for it.
  Lavapipe also runs in the cloud container (`apt install mesa-vulkan-drivers`
  or `/opt/lavapipe/lvp_icd.json`), so GPU tests can run locally.
- **Order-dependent / layout-dependent failures are memory bugs.** A test
  that fails only after another one, or passes under gdb (no ASLR), is
  reading invalid memory: run it under valgrind, which also instruments
  third-party static libraries that ASan builds don't (it found an OOB read
  inside fastgltf).
- **CI triggered on both `push` to `claude/**` and `pull_request` ran every
  commit twice.** Branch pushes now only build `master`; cycle branches build
  through their PR.
- **The owner may merge a cycle PR before CI finishes.** After a merge, merge
  `master` back into the cycle branch (no rewriting), open the next cycle's
  draft PR, and watch `master`'s CI — a red `master` is the next cycle's
  first item.
- **GPU tests can run locally without vcpkg.** The container has lavapipe
  (`VK_ICD_FILENAMES=/opt/lavapipe/lvp_icd.json`) and `libvulkan`; the RHI,
  asset and most renderer TUs only need the `~/deps` header clones (VMA,
  googletest) + `/usr/include` glm/nlohmann. Compile just the TUs a test
  needs (rhi/*.cpp incl. `vma_impl.cpp` with `-w`, the passes under test,
  `tests/support/gpu_context.cpp`, `tests/test_main.cpp`), link
  `libgtest.a -lvulkan`, and cook shaders with slangc into a scratch dir
  passed as `QUAT_COOKED_SHADER_DIR` (R10.1 ran its `Gpu*` suites this way).
  Avoid `scene::upload_mesh` (fastgltf) in tests that should run locally.
- **Compile-check the whole tree once, not only changed files.** The first
  full CI build failed on a pre-existing `std::jthread` use that no
  per-file check had touched; one `scripts/check-compile.sh $(git ls-files
  'src/*.cpp')` pass found it in a minute (missing-header failures for
  ImGui / GNS / Recast are expected locally). → Run it before every push
  that triggers CI.
- **libc++ 18 (Ubuntu 24.04 clang) gates `std::jthread`/`stop_token`**
  behind `-fexperimental-library`. Use `std::thread` + explicit join.
- **Cloud containers can't fetch vcpkg sources** (codeload.github.com is
  blocked even when allowed in the environment, as of 2026-11-27). CI is the
  source of truth for linking and tests; locally use
  `scripts/check-compile.sh` (header-only clones in `~/deps`; plain
  `git clone` from GitHub works) and run CPU tests that link without the
  heavy dependencies.
- **A push replaces the branch's pending CI run.** While a long run is in
  flight, keep intermediate commits local and push them together so one
  deliberate push triggers the next run. *(Superseded advice: this entry
  used to recommend `[skip ci]`; never use it — see "Agents and
  orchestration".)*
- **GitHub cache entries are immutable.** Save the vcpkg cache right after
  configure, with `if: always()`, under a per-run key restored by prefix —
  otherwise a failed run throws away the dependency build.
- **SDL3 (vcpkg, x11/wayland features) needs the X11/Wayland dev packages**
  on Linux: xcursor, xrandr, xi, xss, xtst, xfixes, xkbcommon,
  wayland-protocols, libdecor. The first CI run failed on xcursor.
- **MoltenVK mistranslates a pointer read from an array element (#103).**
  After the merge train, every GBuffer pipeline failed on macOS with no
  message: `InstanceMotion` (an array read through a buffer address) held a
  `float4*`, and SPIRV-Cross folded the `OpPtrAccessChain` index into the
  array index — `motion[instance].prev_positions[vertex]` became
  `motion[instance + vertex].prev_positions`, which Metal refused
  ("cannot initialize a variable of type 'float4' with an lvalue of type
  'const device float4 *const device'"; MoltenVK: VK_ERROR_INITIALIZATION_FAILED).
  Pointing it at a struct changed nothing. It is an upstream SPIRV-Cross
  bug, fixed on main by 89a33616 (#2705, "Do not fold OpPtrAccessChain into
  the chain of a loaded pointer", 2026-10-14), which neither MoltenVK 1.4.2
  nor its main branch pins yet. → Rule: never index a pointer that was
  reached through any `[...]` (array element, pointer index, StructuredBuffer
  or ConstantBuffer array element, pointer array in push constants); read
  per-draw addresses straight from push constants. `MslPortability.*`
  enforces it on every platform; relax it once the runners' MoltenVK ships
  a SPIRV-Cross with the fix. The informational macOS GPU step had shown
  108/192 for a whole train without anyone reading why;
  `scripts/msl-check.sh` (SPIRV-Cross + `xcrun metal`, run by the macOS
  job) names the shader and the Metal error in seconds. Homebrew's
  `spirv-cross` is not the revision MoltenVK embeds (it only shares this
  bug), and Ubuntu's 2021 package reports a different, spurious packing
  error for the same shader: confirm with the `mvk_debug` CI run.
- **A failed pipeline creation must carry its VkResult.** The macOS failure
  above printed only "vkCreateGraphicsPipelines failed"; the RHI's errors
  now include the result code.

## Rendering and look development (2026-12-02, #316)

- **When fixes trade failures, look for the shared model limit.** Black rain decks, dark cumulus bases and black night clouds were all the octave multiple scattering's missing diffusion through thick cloud; ambient-estimator tweaks traded one symptom for another. Fix it with the established model (two-stream, Stephens eq. 15.20b), not by tuning estimators.
- **A two-stream "γ" is a closure choice, not a constant.** Hemispheric, quadrature and Eddington closures differ by up to 2× (Toon et al. 1989, Table 1). For thick clouds use the one with the correct diffusion limit (Eddington, 3(1−g)/4).
- **A look metric is only as good as its tonemapping.** A harness luma-std proxy said a frame had more cloud form; CI's tonemapped frame said less, because the clouds sat on the tonemapper's shoulder. Score looks on HDR output through the game's exposure and tonemap, and calibrate the proxy against a CI row before trusting it.
- **Judge a sky change on the real sky, not the harness's flat background.** Read cloud radiance with and without aerial perspective (and sky/ground terms one at a time) before calling a look done, then diff the CI rows.
- **A per-texel artefact that survives temporal accumulation is a deterministic estimator, not noise.** Instrument the march at the bad texel against its neighbours before tuning jitter or frame counts.
- **When a shader stretches a stored value, its stored precision must cover the stretch.** 8-bit noise under a ~10× shape/coverage gain terraced visibly; check one stored step × gain stays below visibility, with a requantisation test. Judge streak fixes on an autocontrasted A/B crop, not FFT metrics on the composite PNG.
- **Talk formulas assume clamped inputs** (Nubis): the in-scatter exponent goes negative below h = 0.3 and `pow(0, −x) × 0` is NaN. A CPU-twin test over the full input grid catches it.
- **A capture check calibrated on one sky breaks when the sky changes.** #292's puddle rule (blue ≥ green) encoded a blue sky. Calibrate reflection/sky-lit checks under every sky the scene's caption allows, and say in the comment what the check cannot tell apart.

## Global illumination (2026-12-02, #285)

- **A fallback that equals "off" proves nothing.** The furnace test passed while the cache never covered the floor and lighting fell back to flat ambient, the expected value. → Every GI or cache test also asserts a change only the cache can cause (intensity 0.5 halves the light).
- **A restart must not inject a stand-in that the history keeps.** Using the sky as the first frame's bounce lit a closed room at 4.7 % of outside for many frames (hysteresis). → On restart the cache reports "dark, covered" inside its volume. Likewise, reset state *before* placing it: `ensure()` reallocating after placement reset the levels, and the first frame traced an empty scene.
- **When a feature replaces one lighting term, check every term sharing its assumption.** GI was energy-correct yet the frame washed out: GI darkened diffuse while the IBL specular stayed at full-sky level, and auto exposure amplified the imbalance. → Compare each term's *share* with and without the feature, at matched auto exposure.
- **Pin a value-plus-weight contract at partial weight.** `irradiance()` returned radiance premultiplied by coverage, and all three callers blended by coverage again. → Test the fade band, not only 0 and 1.
- **A regression test must fail on the unfixed code.** Two first-draft tests (floor on the probe lattice; walls beyond every probe) passed with the bug in place. → Run each new test against the old code and keep it only once it fails there.
- **Buffer-device-address structs use the relaxed block layout:** a `float3` at offset 12 straddles a 16-byte boundary and fails spirv-val. → Mirror vertex layouts with scalar members.
- **Lavapipe tolerates spec-limit violations** (oversized dispatches, saturating far float→int). → Run new GPU tests locally with `--validation`, as CI does.
- **Hand-written local builds need header dependencies.** Without `-MMD`, objects that only included a grown constants header kept binding the old 160-byte range, which looked like a shader layout bug. → Build with ninja and `-MMD`, or rebuild every TU that includes an edited header, before debugging the GPU side. Whole-tree `check-compile.sh` now takes ~2 h on 4 cores; check the TUs that include changed headers instead.

## Real-GPU access (2026-12-02)

- **"Could not get vkCreateInstance via vk_icdGetInstanceProcAddr" for libGLX_nvidia means missing user-space libraries, not a blocked GPU.** The first Modal probe blamed gVisor and stopped. The owner pushed back, and a second probe with `libglvnd0 libgl1 libglx0 libegl1 libgles2` got NVIDIA Vulkan 1.4 on an L4. → Before calling a platform incapable, rule out the cheap explanation (missing libraries, `ldd ... | grep "not found"`) and check the vendor's own claims. From a cloud session, the Modal client also needs `modal[api-proxy-support]` for HTTPS_PROXY. Debian's libgl1 pulls in Mesa's llvmpipe as a second device: pick the device by vendorID.

- **Modal's function `timeout` does not bound a container that never starts.** #406's first CI-path run crash-looped for about 10 min (up to $0.29): `run_suite` was pickled by reference to a module the container couldn't import. → Ship remote code with `add_local_python_source`, and enforce a client-side deadline (timeout + 180 s) that cancels the call and terminates its containers. The cost guard's lag allowance then correctly refused further runs.
- **Real GPUs find what lavapipe hides.** The first L4 run found 16 NVIDIA-only failures with validation clean, among them #389 (GI): the L4 driver evaluates a negative `OpSRem` as an unsigned remainder (`-1 % 12 = 3`). → Never use `%` on possibly negative ints in shaders; use `lib/int_mod.slang`'s `euclid_mod`.

## Releases, packaging and macOS

- **Packaged-binary regressions are caught only by the release dry run.**
  PR CI never launches the packaged `game` or players: both v0.1.0 blockers
  (#126) passed every PR check. → Dispatch `release.yml`
  (`workflow_dispatch`) on the merge result before merging a release train,
  and again before tagging.
- **A tag re-push after a remote delete reuses the old local tag** (v0.4.0,
  2026-12-05). The owner deleted the remote tag, then `git tag -a` failed with
  "already exists" and `git push origin v0.4.0` re-pushed the old commit. →
  When asking the owner to re-tag, give `git tag -d <tag>` first and tag the
  exact merge SHA, not a branch name.
- **The release notes PR merges before anyone tags** (v0.4.0). Tagging first
  fails the notes check, and creating the tag in GitHub's UI publishes an empty
  release. → Merge the notes + version PR, dry-run `release.yml` on that
  merge, then send the owner the SHA.
- **Sessions cannot delete releases or tags** (HTTP 403, and the auto-mode
  classifier refuses `git push origin :refs/tags/...` even with the owner's
  permission). → The owner does every tag and release deletion; don't try
  workarounds.
- **Release steps after a smoke test inherit what it did** (P8). The macOS
  smoke test uninstalls Homebrew's Vulkan; on Windows, `cargo` under Git
  Bash found Git's coreutils `link`. → Run toolchain-sensitive steps under
  the default shell, and restore what earlier steps removed.
- **A crash in a CI-only environment needs its backtrace before any
  guessing** (#126). ASan, UBSan, valgrind and validation were clean on
  Linux; the macOS crash report named MoltenVK's swapchain teardown in
  seconds. → The smoke test prints the crash report, and the real Windows
  NTSTATUS (Git Bash reports nearly every crash as 127).
- **Never `path::string()` / `generic_string()`** (#126). On Windows they
  throw, and so abort, for any character outside the ANSI code page. → Use
  `path_to_utf8`; `PathEncodingRule` enforces it. A fix that makes a path
  correct can expose a `.string()` that a mangled path never reached.
- **The LunarG Vulkan SDK environment overrides the bundled MoltenVK.**
  `VK_DRIVER_FILES` / `VK_ICD_FILENAMES` from a sourced `setup-env.sh` make
  a terminal launch use the SDK's MoltenVK; a Finder launch uses the one in
  the .app (#132). → Ask for the `[rhi] driver:` startup line in every macOS
  report.
- **Byte copies never reinterpret a presentable image's format** (#126).
  MoltenVK caches a per-format view of whichever drawable was current. →
  Store the other side in the swapchain's format and view it as UNORM;
  `rhi::add_byte_copy` enforces this.
- **A view that reinterprets a swapchain image's format goes stale on
  MoltenVK before 1.4.3** (#138). The editor UI's UNORM view of the sRGB
  swapchain image kept the first drawable's Metal texture view (fixed
  upstream by MoltenVK#2747). CI could not see it: the 1.4.1 GPU leg has no
  window, and Homebrew's 1.4.2 has the fix. → On MoltenVK, touch a
  swapchain image only in its own format unless the driver is known good
  (`rhi::swapchain_format_views_track_images`); the UI's copy-composite
  path exists for that.
- **Never key a driver workaround on the version a release first fixed
  something in** (#138). MoltenVK's main branch reports the next version for
  months before it ships, so a pre-release build carries the fixed number
  without the fix. → Require the version after it.
- **No atomics through a buffer device address** (#132). MoltenVK ≤ 1.4.1's
  and Vulkan SDK 1.4.341's SPIRV-Cross translate `InterlockedAdd(*pc.ptr, …)`
  to the address of the push-constant member, and Metal rejects it. → An
  atomic counter is a descriptor-bound `RWStructuredBuffer` /
  `RWByteAddressBuffer`, never a pointer; `msl_portability_test` enforces
  it. Per-counter buffers are laid out at `minStorageBufferOffsetAlignment`,
  since a BDA counter at a 4-byte offset cannot just be rebound.
- **One SPIRV-Cross is not enough, and CI ran the newest** (#132). Homebrew's
  CLI and MoltenVK 1.4.2 translated the shader correctly; the owner's older
  MoltenVK and SDK did not. → The MSL check runs SPIRV-Cross at the oldest
  supported revision (MoltenVK 1.4.0, Vulkan SDK 1.4.341) as well as the
  newest; only `xcrun metal` turns the bad MSL into an error.
  `scripts/build-mvk-spirv-cross.sh` reproduces any revision on Linux in
  under a minute.

## C++ in this codebase

- **Ubuntu's glm (0.9.9.8) doesn't enforce `GLM_ENABLE_EXPERIMENTAL`; vcpkg's (1.0.3) does** (#373). check-compile passed `gtx/euler_angles.hpp` without the define and CI failed on every OS. Check against the vcpkg glm (`git clone --depth 1 --branch 1.0.3 https://github.com/g-truc/glm.git ~/deps/glm`, `EXTRA_FLAGS="-isystem ~/deps/glm"`), or use the full local vcpkg build.
- **A dry run on a snapshot copy is a cheap, general rollback for scene-only edits** (#374). Running commands against a scratch `Scene` with empty services validates everything without side effects (no change-log events, no physics), so a live rollback is rarely needed; keep it for divergence.

- **check-compile.sh's `-Isrc` hides missing include paths** (A14 worker, #378). Engine targets have no `src/` include path, so `#include "renderer/mesh_pass_internal.hpp"` compiles under check-compile but fails in CI. Include module-private headers relative to their own directory (`#include "mesh_pass_internal.hpp"`), or verify with a full local build (vcpkg recipe under Build and CI).

- **When a parser rejects a valid file, read its source before working around it** (#352). fastgltf 0.9.0 rejects any node with `weights` (an inverted check); the fix is a one-line overlay port (#353), not a loader workaround.
- **Every per-entity GPU map in a frame slot needs pruning** (#352). `skin_gpu` had none, so every skinned entity ever drawn kept its buffers.

- **Lexical path confinement is not confinement** (#342). Checking `relative_inside` on a normalised path plus "the last component is not a link" let a symlinked directory below the root escape. Confine untrusted paths on the resolved (`canonical`) forms of both root and candidate, as `core::confine_to_root` does.
- **MSVC narrowing errors pass clang's `-Wall -Wextra`** (#342). C4267 (`size_t` → `uint32_t`) broke Windows after check-compile passed. Before pushing new C++, also check-compile with `EXTRA_FLAGS="-Wshorten-64-to-32 -Wconversion"`.
- **Converters that write untrusted-derived output re-validate it with the runtime parser before moving it into place** (#342). A truncated ASCII FBX that ufbx parses leniently produced a GLB with an empty buffer; the converter's own re-parse refused it.
- **When a third-party-format fixture disagrees with the library, check the spec before changing the converter** (#342). The FBX cluster `Transform` is inverse(link) × mesh, not the bind matrix; ufbx was right and the fixture wrong. Test skinned conversions through the runtime's product `Σ w · jointWorld · inverseBind · v`, not intermediate matrices (Z-up files put the axis change in the inverse binds).

- **`std::function` allocates once a capture outgrows its inline buffer, and the buffer differs by library** (#314): 16 bytes in libstdc++, 24 in libc++. A per-frame closure capturing a reference plus a span allocates on GCC but not on Clang. Rule: a per-frame closure captures one pointer to a context struct on the stack. For physics queries in a loop, use a closest-hit collector with a body filter, not an all-hits query that returns a vector.
- **Jolt asserts need NDEBUG to match the library** (#314). Linking engine physics sources against a Release Jolt without `-DNDEBUG` leaves `JPH::AssertFailed` unresolved. Compile with the library's exact `JPH_*` defines and NDEBUG (read them from `ninja -t commands`).
- **A camera collision chain starts at the target, not the damped pivot** (#314 review). Spring lag, look-ahead and script hooks all move the pivot, so a cast starting there can begin inside or past a wall. A minimum distance never pushes the eye past a hit; report it instead (fade the target).
- **A clamp can mask the branch it backs up** (#314). The follow rig's "pull in at once" branch was also implied by the ease-out branch's lower clamp, so deleting the branch alone passed every test. When checking that a test fails without a fix, mutate the behaviour, not one line.

- **A legacy ImGui renderer needs the atlas built before `NewFrame`** (#320, PR #323). With Dear ImGui ≥ 1.92 and no `ImGuiBackendFlags_RendererHasTextures`, `NewFrame` locks the atlas, and an unbuilt atlas gives a null `ImFontBaked`. Release builds crash on the first text; debug builds assert. Rule: whoever rebuilds fonts builds the atlas in the same call. A renderer re-upload later in the frame is too late. Moving to dynamic fonts is #339.
- **Reproduce UI crashes headlessly at the ImGui version vcpkg resolves** (#323). Read the version from `ports/imgui/vcpkg.json` at the `builtin-baseline` (raw.githubusercontent.com is reachable) and clone `v<ver>-docking`. ImGui's `master` and `docking` heads are a minor version ahead and behave differently.

- **An sRGB attachment decides the blending space, and ImGui's is gamma**
  (#92). Linearising ImGui's vertex colours round-tripped flat colours but
  blended glyph coverage in linear space: black text on white topped out at
  64/255, invisible to opaque-fill colour tests. → UI (and anything authored
  for gamma blending) renders through a UNORM view of the sRGB target
  (`RenderGraph::set_unorm_view`) or a UNORM scratch + byte copy; its pixel
  tests cover partial coverage (half-alpha quads, black-on-white vs
  white-on-black).
- **Interpolated depth invents a surface at every silhouette** (#86). The
  contact-shadow march's 2×2 depth interpolation is exact on planes but
  blends an object with the floor behind it; floor rays hit that phantom
  surface and the jitter drew a dotted halo. Nearest-texel tests are no cure
  either. → A screen-space march reconstructs depth per surface: the nearest
  texel extended along its own plane, with slopes from same-side neighbours
  (smaller second difference). Test with a silhouette over a depth gap, not
  only with planes.
- **Check BRDF integrals against an independent quadrature before building
  on them** (R21). The split-sum LUT used a k matching neither Karis's IBL k
  nor the punctual lights' height-correlated Smith; multiple scattering
  divides by A + B, so a mismatched LUT breaks energy conservation. → Two
  estimators now agree on E_ss(μ = 1, α = 1) = 0.307, and a GPU
  white-furnace test checks the shaded result.
- **Pair an invariant test with a control that depends on its inputs**
  (R21). White-furnace tests reach 1 at every angle with multiple
  scattering on, so when #70 started shading back faces with the reversed
  normal, the clockwise furnace quad was lit at NdotV ≈ 0 and only the
  single-scatter control noticed. → Build test geometry front-facing and
  single-sided unless the test is about back faces.
- **A test must fail without the fix** (A10.1). The first #48 test passed
  without the inner body, because an updated CharacterVirtual pushes
  dynamic bodies itself; only an idle character showed the bug. → Revert the
  fix locally once and watch the test fail.
- **Jolt reports a sleeping body's contacts as removed** (A10.1), and
  per-sub-shape callbacks arrive many times per body pair. → Never forward
  raw Jolt contact callbacks as gameplay events; count sub-shape contacts
  per body pair (adds before removals within a step) and park sleeping
  pairs until they wake, as `ContactTracker` does.
- **Jolt measures constraints as body 2 relative to body 1** (A10.1). A
  slider built as (this body, world) reported -0.5 while moving +0.5, and a
  [0, 1] limit locked it. → Create constraints as (target or world, this
  body).
- **Dry runs on a scratch registry cannot resolve references to other
  entities** (A10.1). → Resolve cross-entity fields (a joint `target`)
  against the live registry before the dry run, and dry-run the rest
  without them.
- **A `::testing::Test` subclass is abstract** (`TestBody` is pure), so a
  fixture cannot be instantiated twice for a determinism test. → Keep the
  state in a plain struct, derive the fixture from it, and instantiate the
  struct.
- **Two RNG draws in one expression are not deterministic across
  compilers** (R14). `glm::vec3(rng.uniform(..), .., rng.uniform(..))`
  evaluates right to left on MSVC and left to right on clang, so committed
  generated models failed `AssetGen.CommittedAssetsAreCurrent` on Windows.
  → Where output must be reproducible, take one draw per statement, into a
  named local.
- **libc++ 18 has no floating-point `std::from_chars`.** → Parse untrusted
  decimal text with `std::strtof` on a bounded, NUL-terminated copy of a
  character-checked token, and require the whole token to be consumed (R20's
  `.cube` parser).
- **Push and pop ImGui fonts and style inside the same window** (R4). A font
  pushed before `BeginTable(... ScrollY)` and popped after `EndTable` broke
  the font stack, because the table's scrolling child restores it. → Panel
  tests install ImGui's error callback and assert zero errors
  (`panel_sweep_test.cpp`).
- **A feature must not change scenes that do not use it** (R13.1). The first
  cut turned cloud shadows on, re-anchored clouds and swapped grass sway in
  every scene, breaking the CI baselines and the owner's scenes. → Gate new
  looks on the feature's presence, keep the old path verbatim, and test that
  the absent-feature constants equal the old ones.
- **A velocity input must exist for the previous frame too** (R13.1 × R11).
  A textual merge would have evaluated grass's previous-frame bend in this
  frame's wind field, so gusts produced no motion vectors. → An input added
  to something the velocity pass evaluates twice gets a previous-frame copy
  (`WindFieldPass` `prev_texture`) and a GPU test that its change reaches
  the velocity target.
- **Data constant over tens of metres belongs in a map, not a per-pixel
  march** (R13.1). Cloud shadows first ray-marched 12 fBm per pixel. → A
  cloud shadow map (one compute pass along the sun, texel-snapped) costs the
  same at any resolution, needs no TAA and can be shared with fog and
  transparents.
- **Travelling-wave phases must not use a turbulent direction** (R13.1).
  `dot(root, local_dir)` far from the origin jumps by radians when the local
  wind turns slightly. → Use the mean heading (or a hash) for phases and the
  local direction only for displacement.
- **A Slang pass shader and a library module must not share a name**
  (R13.1): `wind_field.slang` importing `lib/wind_field.slang` "recursively
  imports itself", then slangc segfaults. → Name libraries `<topic>_common`.
- **Per-pixel weather layers go in the lighting pass while A6 reshapes the
  GBuffer** (R13.1). Wet and snow layers modify the decoded surface in
  `lighting.slang` (`lib/weather_surface.slang`), so no GBuffer channel
  changed; porosity derives from dry roughness / metallic, as Lagarde's
  code does. → Per-material porosity needs a GBuffer channel later.
- **Grid erosion's talus is a hard cap once relaxation is on** (R14, #90,
  #116). The default talus (tan 0.5, ~27°) flattened peaks into mounds. With
  `erosion_relax`, a 45° talus turned 55–65° cliffs into uniform planes; a
  59° talus (1.65) restored them but left 40–55° micro-relief in the meadow,
  which grass skips. → Set the talus to the steepest face to keep, and check
  the slope histogram of both the peaks and the playable foreground on the
  CPU heightmap before re-rendering. Relaxation needs a 2^n + 1
  `resolution`.
- **Edge-collapse simplification deletes small cards** (#99). quat-cook's
  `--simplify` collapsed the fir's needle clusters and reached its triangle
  target with ~10 % of the leaf area. → LOD tests check coverage (area), not
  only the triangle count; aggregate foliage is thinned (Cook et al. 2007),
  never collapsed.
- **A frame-time regression can be a fix** (#99). The `cinematic` row got
  slower only because the foliage came back. → Budget against logged
  per-LOD triangle counts, not the last green timing.
- **Optimising a fixed-step system must not change its floats (#84).** Nav
  feeds network prediction, so the separation grid had to match the
  all-pairs loop bit for bit. Two traps: float sums depend on order (sort
  the neighbours back into view order), and kinematic agents move while the
  same loop is still running (the grid re-files each one as it moves). →
  Keep the old loop behind a reference switch that only tests can reach (a
  private field plus `friend struct NavSeparationTestAccess`, defined in
  `tests/`, as #90 did) and compare whole-registry state
  bytewise tick after tick. Mutating the new code (dropping the sort, the
  re-file, or the cell headroom) must make that test fail. The nav tests
  link locally without Jolt: recast sources plus a stub
  `collect_nav_geometry` for box colliders.
- **A new member of a class with a hand-written move must be added to the
  move too.** R10.3 added `Device::independent_blend_` and set it in
  `create()`, but `Device::operator=(Device&&)` copies members one by one:
  the moved-into device (the one everyone uses) reported the feature
  missing. → grep for the class's move constructor / assignment whenever a
  member is added; prefer `= default` moves where the class allows it.
- **Slang's `SV_InstanceID` needs the DrawParameters capability** (it lowers
  to InstanceIndex - BaseInstance), which the device does not enable — the
  validation layer flags every pipeline. Use `instancing.slang`'s
  `instance_index()` (plain InstanceIndex) in vertex shaders.
- **Half-float accumulation buffers stall and drift.** A running average
  whose per-frame weight falls below ~1/1000 (R11's TAAU at 50% render scale)
  loses its updates to RGBA16F rounding, and the float->half conversion mode
  is implementation-defined (lavapipe truncates: a systematic darkening that
  the 1/weight averaging amplifies); the upscale test's error rose from
  0.0017 to 0.0047. Round explicitly and stochastically onto the half grid in
  the shader (taa.slang `stochastic_round_half`) — it matches RGBA32F at half
  the bandwidth. Adding a dither and letting the hardware round is not enough
  (still biased under truncation).
- **A Slang pointer null test (`p != nullptr`) emits the Int64 capability**,
  which needs `shaderInt64` (not enabled): the validation layer rejects the
  pipeline. Pass a presence flag next to device addresses instead.
- **A pipeline without descriptor sets drawn while a descriptor buffer is
  bound** fails VUID-vkCmdDraw-None-08117 (it lacks the descriptor-buffer
  flag). Give it an empty descriptor-buffer set layout (VelocityPass).
- **Slang lays out `uint3` at 16-byte alignment in push constants**: `uint;
  uint3` is a 28-byte block, not 16. Pad with scalars.
- **Never raise a Lua error from a C++ frame.** The engine builds without
  exceptions, so Lua (compiled as C) unwinds errors with longjmp, which skips
  the destructors of every C++ frame in between. Script bindings return
  `Result<T>` and a plain C trampoline (`checked_call`, src/script/lua_bind)
  raises after the C++ function returned; C callbacks that raise (allocator,
  count hook, require) hold no C++ objects at that point. Look up callbacks
  with raw gets so no script metamethod runs outside a protected call (G7).
- **sol2 3.5.0 member-variable pointers do not compile with clang 18**
  (`address of overloaded function 'call' does not match required type`):
  bind fields with `sol::property(getter, setter)` lambdas instead.
- **A script's own pcall must not swallow a resource limit.** The sandbox's
  pcall/xpcall re-raise once the instruction or memory budget is exhausted;
  otherwise `while true do pcall(f) end` hangs the engine despite the hook.
- **slangc puts every `.slang` input of one run into one module** (A6):
  `extern struct` in one file and `export struct` in another conflict, and
  `-entry` cannot find a generic entry point for `-specialize`. Link-time
  specialisation works by passing the *cooked* driver module instead:
  `slangc material.slang cooked/driver.slang-module -I lib -I cooked`. A
  serialized module finds its own imports only as `.slang-module`s on an `-I`
  path, so the cooked directory must be on it.
- **Adding a field to an aggregate config struct warns at every positional
  `{a, b, c}` initialisation** (`-Wmissing-field-initializers`, part of
  `-Wextra`). Grep the call sites (tests included) in the same change.
- **Explicit thermal erosion is diffusion: a slope N cells long needs ~N²
  steps** (issue #69). The interior of a uniform ramp gives as much as it
  receives, so it only relaxes from its crest and toe; 400 steps left 55-75°
  faces on a 513² tile whatever the rate. Run it to its steady state with
  multigrid (talus_relax.cpp), and solve the coarsest level to convergence:
  with only 8 sweeps there, a uniform 60° ramp stayed at 59°, because every
  level sees the same ramp. Test with a ramp, not just a spike.
- **A multigrid cascade is not monotone just because its smoother is**
  (PR #90 review). Restriction by decimation turned a one-texel spike on an
  even index into a coarse plateau, and its correction, interpolated onto
  neighbours that never held material, dug 5 m pits. Restrict with the
  volume-weighted transpose of the prolongation (full weighting; [1 1]/2 on
  borders, where a sample is half a cell), weight the sweeps by the same
  volumes so borders conserve too, and test range and volume with spikes on
  even and odd texels, borders and corners.
- **A `std::async` future can be ready while its worker is still running.**
  The promise is fulfilled inside the lambda, so `wait_for(0)` on the
  task's own `future<void>` may still report "not ready" just after the
  result arrived. Tests that count finished workers must poll (#78).
- **A parameter range check per field is not a budget.** Terrain fields were
  each in range, but tiles x resolution² reached 78 GB (#67). When several
  untrusted fields multiply into memory or time, check the product, and
  have the error name the largest values that fit.

- **Designated initializers + `-Wextra` warn for every omitted field that
  has no default member initializer** (clang's
  `-Wmissing-field-initializers`). Option structs meant for `{.a = 1}` call
  sites (the editor's `PropOpts`, `Command`, `DragSpec`) give every member a
  default (`std::string id{};`), or each call site warns.
- **Inter (and other UI faces) put stylistic alternates in the Unicode
  Private Use Area**, where icon fonts live. Merging an icon font into it
  without `ImFontConfig::GlyphExcludeRanges = {0xE000, 0xF8FF}` on the text
  face makes some icons render as alternate digits / letters (E8: Inspector's
  icon showed "3", Stats' showed "ǒ").
- **ImGui docking: the focused window's tab stays in front.** New windows take
  focus as they appear, so the last panel submitted wins its tab group no
  matter what the DockBuilder said. Select tabs through the dock node's tab
  bar and move focus elsewhere (the viewport) for the first frames after
  building a layout.
- **An ImGui settings handler's `UserData` must outlive the context, or the
  ini must be written first.** `DestroyContext` saves the ini through every
  handler; the editor saves explicitly, clears `IniFilename`, then destroys
  the shell the handler points at.
- **A render-graph image is one unit: a pass that changes per-mip layouts
  must hand every mip back in the layout its declared usage implies.** The
  transparent pass's scene-colour copy blitted its mip chain and left mips
  1.. in SHADER_READ_ONLY while the graph, whose barriers cover all mips,
  still believed TRANSFER_DST; its next transition then lied about the old
  layout (#62, five `VUID-VkImageMemoryBarrier2-oldLayout-01197` per frame).
  Restore the declared layout at the end of the pass and let the graph do
  the hand-off.
- **Slang keeps a dead `if (!A::keep(...)) discard;` after specialising.**
  An interface method returning a constant `true` still left `OpKill` in the
  opaque entry point's SPIR-V (R12.11). Put the discard inside the
  interface implementation (`AlphaMasked::test`) so the opaque
  specialisation has none, and check entry points' call graphs for
  OpKill / OpTerminateInvocation / OpDemoteToHelperInvocation in a test.
- **A material sampler created with `create_sampler(device)` reaches mip 1
  only** (maxLod = mip_levels = 1): mipmapped material textures were never
  minified past level 1 on master. Pass `material_sampler_max_lod`.
- **Coverage-preserving alpha mips must be judged on the stored 8-bit
  alpha.** A threshold picked from float sub-samples sat within half an
  8-bit step of whole stems of equal alpha, and rounding flipped them all
  (+9 % coverage). Evaluate the stored coverage at a few 8-bit steps around
  the analytic threshold and keep the closest.
- **`SV_IsFrontFace` is screen winding, not "outside".** A mirrored instance
  (negative determinant) winds its outside faces clockwise, so a doubleSided
  normal flip keyed on front_face alone lit mirrored foliage from behind
  (PR #70 review). Use `front_face != mirrored`, with `sign(det M)` from
  InstanceData, and test a negatively scaled instance.
- **Post-decode processing of untrusted textures must be costed before it
  allocates.** The first coverage-mip pass reserved its budget only after a
  float copy of level 0 plus a vector chain (> 1 GiB for an 8k image). Size
  the result and the working set up front, claim them from the DecodeBudget,
  read level 0 in place, keep two float levels alive, and write straight into
  the final buffer; prove it with an allocation probe (tests/support).
- **A shadow term that is filtered apart from the depth PCF draws its own
  hard edge** (issue #77). Glass shadows were looked up with a 2x2 gather of
  a half-resolution map, after the PCSS-filtered depth test, so their edge
  stair-stepped; and the angle-dependent Fresnel at the sphere's grazing
  silhouette wrote black texels (the dump showed transmittance 0.0 there),
  a dark ring. Multiply each PCF tap's depth test by that tap's
  transmittance, let translucent depth join the PCSS blocker search, and use
  the hemispherical average Fresnel (1 - F_avg is what a sphere transmits
  over its projected area) because the map cannot model the caustic that
  balances grazing reflection. Debug by dumping the map (`read_rgba16f` on
  `CsmShared::translucent_map`) before guessing.
- **Count volume absorption once per volume, not per face.** A shadow
  caster sees both faces of closed glass; KHR_materials_volume `thickness` is
  the whole medium, so Beer-Lambert belongs on the light's entry face only.
- **Import the shader-side contract instead of copying it.** A third copy of
  the material flag bits and PbrMaterialParams in transparent.slang would
  desync silently; passes import `material`, and a test checks the flag bits
  and every pass's `g_params` reflection offsets against the C++ struct.
- **A line protocol on a loopback port is reachable from every web page**
  (issue #56). Browsers send cross-origin `POST`s to `127.0.0.1` without a
  CORS preflight, and HTTP is lines: the remote endpoint answered the request
  line and headers with parse errors, kept reading, and ran the body as an
  RPC call — unauthenticated, because the token was optional and off by
  default. Loopback is not a trust boundary (other local users, browsers,
  DNS rebinding). → A loopback service drops a connection on the first HTTP
  line and on the first line that isn't its protocol, never defaults to
  unauthenticated (generate a CSPRNG token and publish it in a user-only
  file, as Jupyter does), and has a test replaying a browser-style request.

- **Fuzz every payload variant, not just one.** R17's KTX2 fuzz test first
  mutated only UASTC files; the review asked for ETC1S too, and the first
  ETC1S run crashed inside libktx (it ignores `decode_palettes` failures and
  transcodes with half-built codebooks; fixed in the `ktx` overlay port) and
  ASan then found a wrapped allocation from out-of-order level offsets. →
  Fuzz tests cover each codec / format branch, biased into each structure
  the parser trusts, and get one run under ASan + valgrind before merging.
- **libktx's `ktx` and `ktx_read` archives cannot share a program** (same
  objects, duplicate symbols). engine_asset compiles against the headers and
  each executable links one: the game `KTX::ktx_read`, tests / cooker
  `KTX::ktx`.
- **meshoptimizer 1.x encodes vertex codec v1 by default, which
  `EXT_meshopt_compression` does not allow** (v1 is for the newer
  `KHR_meshopt_compression`). The cooker calls
  `meshopt_encodeVertexBufferLevel(..., version 0)` explicitly (R17).
- **Basis UASTC -> BC5 reads R and A, not R and G.** BC5 is only correct for
  normal maps stored X-in-RGB / Y-in-alpha (libktx `normalMap`); RGB normal
  maps go to BC7, and non-BC5 targets of the X/Y layout get an RA view
  swizzle (R17).
- **libktx initialises the Basis transcoder behind an unguarded static
  flag.** Parallel transcodes are serialised until the first one succeeds
  (`ktx2_transcode.cpp`); the encoder has the same pattern, so the cooker
  encodes one image at a time with libktx's own worker threads.

- **Shadow acne has more than one cause; test it with an image test first.**
  R12.9: D16 over a caster-padded range gave 0.83 of the unshadowed value on
  a sloped lit floor; pancaking (depth clamp, tight range) alone still gave
  0.84. Per-tap receiver-plane depth plus a one-texel slope-scaled bias fixed
  it (≥ 0.97). Wide PCF / PCSS kernels need the receiver plane, not just a
  constant bias.

- **A graphics pipeline with no descriptor sets cannot draw after a pass
  that bound descriptor buffers** (validation VUID-vkCmdDrawIndexed-None-08117,
  R12): the bound buffers stay on the bind point and the pipeline lacks the
  descriptor-buffer bit. Give such a pipeline an empty set layout (the
  shadow caster pipeline does) — pass order in the graph is not fixed.
- **Screen-space marches self-intersect at grazing angles with nearest-texel
  depth** (R12 contact shadows): one pixel can span metres of depth. Sample
  the depth bilinearly (one GatherRed; NDC depth is affine over a plane) so a
  planar receiver is reconstructed exactly, and keep a grazing-floor test.
- **Far-field image tests need footprints of several pixels.** A probe on a
  floor 70 m away under a camera 3 m up covers ~7 m per pixel row; elongate
  occluders along the view axis and test a small window, not one pixel.
- **vcpkg's `acl` port is POSIX access-control lists, not the animation
  codec.** ACL + RTM are header-only and fetched by `cmake/FetchAcl.cmake`,
  pinned to release commits. Check a port's description before adding it.
- **A compressed clip can match every key and still drift between them.**
  glTF rotations interpolate with slerp, ACL (like most runtimes) with
  normalized lerp; on fast clips (the Khronos Fox's Walk / Run) the gap mid-key was
  orders of magnitude over the error budget, and ACL's keyframe stripping only checks the samples it
  removes. G8 resamples at a whole multiple of the key rate chosen by
  measuring the between-sample error, splits the budget half/half, keeps
  stripping off, and keeps a clip raw when compression does not pay.

- **slangc 2025.6.1 segfaults after reporting a compile error** when
  `-reflection-json` is passed (exit by SIGSEGV, diagnostics already
  printed). Treat any non-zero exit *or* signal as a failed compile and keep
  the captured output as the diagnostics (the R2 compiler service does).
- **A compute pipeline whose shader declares a binding its layout lacks can
  crash lavapipe inside vkCreateComputePipelines** (no validation layer in
  the container to catch it first). Hot reload therefore checks reflected
  bindings against the original layout before rebuilding a pipeline.

- **A GPU port that must match a CPU reference: never divide on the GPU.**
  Vulkan's division and sqrt are not correctly rounded and drivers fuse
  multiply-adds; compute quotients / reciprocals once on the CPU, feed both
  sides the same constants, and mirror the operation order (glm's
  `mix` is `x*(1-a)+y*a`). For bit-identical seams derive positions from
  integer lattice indices (int->float conversion and one multiply are
  exact / correctly rounded). R10.2's terrain noise lands within 1 ULP.
- **Async GPU readback without owning the submit:** a transfer->host
  barrier, then `vkCmdSetEvent2`; the host polls `vkGetEventStatus` and
  invalidates the mapped range (TerrainSynthPass). No frame counting.
- **Don't let a parser touch untrusted indices before validation.**
  fastgltf's `Options::GenerateMeshIndices` dereferences accessor indices
  during parsing; the loader now validates first and generates sequential
  indices itself. Same for `fastgltf::validate`: it is stricter than real
  exporter files — validate exactly what the loader dereferences.
- **No exceptions means nlohmann's `get<T>()` / `value()` abort on bad
  input.** Read any external JSON through `core::JsonFields`; dump with
  `error_handler_t::replace` (invalid UTF-8 also throws).
- **GoogleTest macros and commas:** `ASSERT_OK(f<a, b>())` breaks a
  non-variadic macro — the expected-result macros in `tests/support/` are
  variadic and stream extra context.
- **`entt` view `size_hint()` ignores `exclude`** (#660): it is the leading pool's size. Count by iterating when a test needs the filtered number.
- **Snapshot undo declares what an edit touches** (#656). Restore only the entities an edit names, plus the parents whose `Children` change; a whole-scene restore overwrites what the history never saw and rebuilds physics and audio. Cache before-values by a change counter if you like, but always read the after-values: a writer that forgets to mark a change would otherwise go unrecorded.
- **Override-with-default rows drop the override at the default** (#663): when a kit row's value returns to the default, remove the stored override so the reset arrow and the data agree.
- **GoogleTest can't print `entt::null`.** Compare against a typed
  `constexpr entt::entity k_none = entt::null;`.
- **`std::span` deduction:** a template taking `std::span<const T<E>>`
  won't deduce `E` from a fixed-extent span of a C array — add a C-array
  overload.
- **Moving code between files:** extract by exact line ranges (verbatim),
  then compile-check every resulting file and check each function is
  defined exactly once — faster and safer than retyping.
- **Load into a staging object, swap on success.** Loaders that clear live
  state before validating input lose user data on a bad file (scene files).

## Scheduled fresh sessions start without repository access (cycle 1)

The first scheduled cycle (fresh session per run) cloned the public repo
read-only and stopped: pushes were refused ("not in this session's authorized
repository set") and the GitHub API was blocked. Scheduled tasks don't carry
the creating session's repository grant.
**Rule:** bind recurring cycles to the live session (it already has push + PR
access), or attach the repository to the environment before relying on
fresh-session runs. Check the first scheduled run's transcript, never assume.

## Prose was embedded as Rust string literals (A4, caught by the owner)

The A4 worker put the MCP server instructions, every tool description (some
with JSON examples), the component reference and two long prompt bodies into
`server.rs` as escaped string literals and `concat!` macros — 836 lines,
unreadable and uneditable as documentation. The brief said "idiomatic Rust"
but not where text belongs, the orchestrator's review checked behaviour and
tests, not structure, and the owner had to point it out.
**Rule:** text for models or people lives in Markdown (`content/`), embedded
with `include_str!`; code holds only error messages (CLAUDE.md "No prose in
source"). Every worker brief that adds tools, prompts or help text states this,
and merge review includes a structure pass (file sizes, inline prose, lint
level), not just a compile + test pass.

## Merge edits to quat-mcp content broke clippy (cycle 2)

Resolving merges, the orchestrator added component docs to
`tools/quat-mcp/content/components.md` and ran only `cargo test`. The content
files are attached as `#[doc = include_str!]`, so clippy's pedantic
`doc_markdown` lint checks them, and CI's Rust job failed.
**Rule:** any edit under `tools/quat-mcp/` — `content/` included — is
followed by the full trio `cargo fmt --check && cargo clippy --locked
--all-targets -- -D warnings && cargo test --locked` before pushing.
(`doc_markdown` is now allowed on the tool modules: their docs are model
text, not rustdoc — but the trio still applies.)

## A merge was committed before its compile check finished (cycle 2)

To unblock the owner, the S3.3 merge was committed and pushed while its
compile check ran in the background; the check then found merge damage
(`skinning_pass.cpp` lost the include its new `glm::mat4` use needed).
**Rule:** a merge commit is pushed only after its compile check has finished
clean. Run the check in the background if it is slow, and push when it
reports — never before.

## Docs-only pushes kept cancelling CI (cycle 2)

`concurrency: cancel-in-progress` cancels the running build on every push,
and several STATUS/ROADMAP-only pushes in a row meant no build of the merged
code finished for ~40 minutes. **Rule:** batch documentation commits with the
next code push; push docs alone only when no build of new code is running.

## CI kept getting cancelled before finishing (cycle 2)

With `concurrency: cancel-in-progress: true`, every push to the cycle branch
killed the running build; merges, docs and the hook-required pushes came
often enough that no Linux build of the merged code finished for over an
hour. **Rule:** CI runs with `cancel-in-progress: false` — a running build
always completes and GitHub keeps only the newest pending run, so each push
is eventually verified without starvation.

## Config keys added without checking for existing ones (cycle 2)

`timeout-minutes` was added to CI jobs that already had it, producing
duplicate YAML keys; a combined `git revert -q ...; git commit --amend` then
amended the already-pushed commit instead of reverting. **Rule:** grep for a
key before adding it; never chain revert + amend — make one plain new commit
and check `git status -sb` before pushing.

## Issue label update dropped the other labels (factory)

Setting `labels: ["in-review"]` through the GitHub issue update replaced the
whole label set on #16, stripping `factory`/`visual`/severity/area. **Rule:**
a label update sends the complete set — read the issue's labels first and
send them back with the status label swapped (`triaged` → `in-progress` →
`in-review`).

## Docs pushes restart the cycle PR's CI gate (factory)

A STATUS-only commit pushed to the cycle branch while its CI was queued moved
PR #3's merge gate to the new head. **Rule:** while a cycle PR waits on CI,
keep docs edits local and push them together with the next code change or
right after the merge.

## A temporary worktree moved another worktree's branch (factory)

To merge the base into a worker's PR branch, a scratch worktree ran
`git checkout -B feat/issues-4-5`; that branch was still checked out in the
finished worker's worktree, whose files then no longer matched its HEAD.
**Rule:** in scratch worktrees use a unique local branch name and push with
`git push origin HEAD:feat/<id>`; never create or reset a local branch that
another worktree has checked out (`git worktree list` shows them).

## Central registration lists turn every merge into N conflicts (factory)

Merging A8 (#17) made #19, #22, #25, #26 and #34 conflict at once — mostly
in the same lists every feature appends to (CMake source lists,
`component_json.cpp`'s component table, `remote_bridge`, quat-mcp
`server/mod.rs`, `inspector.cpp`). **Rule:** a feature adds its own files
and registers itself in one line; central lists are split per module (S9).
Until S9 lands, merge PRs that touch registration lists one at a time and
re-run CI on each merged head.

## Hand-compiled translation units are not proof of a CMake target (G8)

G8 compiled every new `.cpp` with `check-compile.sh`, but `compress_clips`'s
source was not in the target `engine_scene` links, so `game` failed to link
in CI. **Rule:** before pushing, grep the CMake lists for every new `.cpp`;
compile checks cover syntax, only a real configure + link covers targets.

## Re-merging master into every open PR burned the Actions budget (factory)

After each merge the orchestrator merged `master` into every other open PR,
including ones without conflicts. Each push started a full Linux + Rust
build, plus Windows and macOS once #24's jobs existed, and docs pushes ran
the same build. On 2026-11-27, 107 runs used about 2,700 billed minutes. The
private repo's Actions spending limit was hit at 15:52 UTC, after which
GitHub refused every new job. **Rule:** merge `master` into a PR only when
GitHub reports it unmergeable; `pull_request` CI already builds the PR merged
with the current base. Docs-only changes skip CI (#57). When a check fails
within seconds, read the check run's annotations before the logs: a billing
refusal leaves no log at all (the log download returns 404).

## A local trial merge said "clean" while GitHub said "conflict" (factory)

`git merge-tree` run from the orchestrator's checkout applied that
checkout's `.gitattributes` (`docs/LEARNINGS.md merge=union`). #24's branch
had no such line and GitHub's mergeability check ignores it, so #24 showed
clean locally and conflicting on GitHub. **Rule:** trust GitHub's
`mergeable` flag, or trial-merge in a worktree on the PR's own branch.

## Every PR needs a reviewer session, created when it leaves draft (factory)

#20 sat ready for review with no Reviewer session, so nobody looked at it
until the orchestrator noticed. **Rule:** marking a PR ready and creating
its Reviewer session are one step; the orchestrator's status sweep checks
that every non-draft PR has one.

## A hand-tuned local define compiled what CI could not (E8)

The local editor build passed `-DQUAT_PROJECT_ROOT` to every translation
unit, while CMake defines it only for the `game` target and `engine_tests`.
`inspector_world.cpp` (in `engine_editor`) used the macro, compiled locally
and failed in CI with an undeclared identifier. **Rule:** build with CI's
exact preset and defines, not a hand-tuned local set; per-target
definitions in the scratch build must mirror the CMake targets. Library
code takes the project root at runtime (from `EditorLayer::create`), never
from a compile-time path.

## Review found state bugs a smoke test cannot (E8)

The first E8 review found Reset removing and re-adding components (which
cascaded through the codec's removal rules and deleted an Animator), Remove
bypassing the codec, a recent-files loop passing a reference into the vector
it reordered, and an unvalidated ini file. Each lived in code only reachable
through an ImGui frame. **Rule:** UI actions are plain functions over the
registry or the state struct, called by the widget and by GoogleTest;
anything read from disk goes through a pure, tested parser.

## `merge=union` on LEARNINGS.md blocked every open PR on GitHub (factory)

`.gitattributes` gives `docs/LEARNINGS.md` the `union` merge driver, so
concurrent appends merge cleanly with local git. GitHub's merge ignores
merge drivers. When #106 appended a lesson to master, every open PR that
also appended one (10 of 12) turned "dirty" and could not be merged, while
local trial merges said "clean". Each later merge would have blocked the rest
again, serialising the queue on hour-long CI runs. The earlier lesson ("trust
GitHub's `mergeable` flag") caught the symptom but not the cause. **Rule:**
feature PRs never edit `docs/LEARNINGS.md` or `docs/STATUS.md`; lessons go
in the PR body under "Lessons for LEARNINGS", and the orchestrator carries
them over in its own docs PRs. Check mergeability with GitHub's flag, never a
local trial merge.

## Merging a docs PR mid-queue conflicted eight PRs (factory)

#104 (design doc + ROADMAP items) and #83 (prompts moved to skills) landed
while eight PRs were in CI. All eight conflicted on ROADMAP.md, README.md or
the quat-mcp prompt files, so their CI runs were wasted and each needed
another merge and run. **Rule:** while a merge queue drains, hold PRs that
reshape shared files (ROADMAP sections, README tables, module layouts) until
the queue is empty, or land them first and only then start the others' CI.


## Factory and merge-queue lessons (2026-11-29 / 30)

- **PR CI skips the GPU tier, so GPU validation errors surface only in the merge queue, and a failing entry takes its whole queue group down** (#378, 2026-12-02): GpuPick failed VUID-vkCmdCopyImageToBuffer-srcImage-07975 (an unaligned buffer offset for an RGBA32F copy) and also dropped #387's first attempt. → PRs touching rhi, renderer, shaders or GPU tests run with `--validation` locally and carry `ci:full` before they are queued. In a cloud container, `apt-get install vulkan-validationlayers` first; without it `--validation` fails the GPU tests rather than skipping them.
- **A queue entry that conflicts with an entry ahead of it stalls silently** (#378, 2026-12-02). It shows "added to merge queue", no removal event, and never gets a merge_group run, while later entries build. → Before enqueueing, merge-tree the PR against the queue's tip: `git ls-remote origin "refs/heads/gh-readonly-queue/*"`, the newest entry's head, not just master. Parallel A14 PRs collide in docs/remote-control.md and tools/quat-mcp/README.md every time (the S9 pattern again).
- **Auto-merge survives a push** (2026-12-02, #373). Auto-merge set on a reviewed head stays enabled when the worker pushes a later fix, so the new head joined the queue on green CI before its reviewer had checked the delta. Rule: tell workers with auto-merge set not to push without asking. If a push is needed, the orchestrator disables auto-merge first (`gh api -X DELETE repos/quat3d/quat-3d/pulls/<N>/ccr/auto_merge`, if available) or re-enables it only after the re-review.

- **Never `git restore --staged` a directory mid-merge** (#316). It unstaged files the merge added, and the next commit recorded them as deleted. Commit the merge resolution first, then edit on top; check `git diff <master> HEAD -- <dir>` is empty before pushing.
- **A local test subset is not the suite** (#316). Before pushing, grep the tests for every function whose behaviour changed and run those too.

- **A merge can open a new path around a cross-cutting rule** (#342 × #313). #313's terrain-set staging copied a folder's records directly, bypassing the collector where the licence rule lived; neither PR's diff showed it. After merging master into a PR that enforces a rule (licences, confinement), grep master's new code for every path that copies into the output and check each honours it.
- **Two validators can disagree** (#342). The engine loads `../Textures/x.png` from a glTF, but quat-mcp's import check refused any `..`. Test imports against real pack layouts (models and textures in sibling folders), not only flat fixtures.

- **Push first, then add `ci:full` (2026-12-01, #362).** Adding the label starts a full-tier run on the current head; a push a second later then wastes it. Push the commit, then label. The `changes` job reads the label at run time, so the run on the pushed head runs the full tier.
- **The engine already has hue-preserving tonemappers (2026-12-01, #316/#367).** A "colour looks wrong" look target can be the default per-channel ACES fit skewing bright saturated colours (orange → yellow) rather than the lighting. Invert sRGB + ACES to scene-referred values and compare against a CPU reference before blaming the renderer; AgX and PBR Neutral exist (`TonemapOperator`).
- **Look targets encode master's look, including its bugs (2026-12-01, #316).** A PR that corrects lighting can fail invariants written around the old, wrong frame (e.g. near-white sunset tops). Dry-run `look_targets.py bless` first; for each refused invariant, show from physics or the issue's requirement why the new bound is right, and never derive it from "measured value minus a margin".

### Merging and the queue
- **Merging a broad PR first sends the rest back for master merges.** Merging #171 and #135 at the head of the pile forced re-merges of five PRs, one with a 14-file conflict. → Before merging, run `git merge-tree` of every other ready PR against the would-be master. Land the release-critical PR first and broad renderer PRs (shared gbuffer, shadow or material paths) last.
- **The merge queue is required; a direct merge returns 405.** → Queue with `enable_pr_auto_merge` (MERGE). Queued PRs build stacked and in parallel, so simulate the stack with `merge-tree` before queueing.
- **A queue run killed by `timeout-minutes` reads "cancelled" and silently drops the PR.** #181 was dropped at 2h00m, because Linux had 120 min while Windows and macOS had 180 (#272). → Keep per-job ceilings consistent. After each queue wave, compare the PRs with auto-merge on against master's log (#270 tracks the speed-up).
- **Turning auto-merge off doesn't remove a PR that has already entered the queue.** → Fix ordering problems before enabling auto-merge, not after.
- **A PR can be closed, not merged, by an unexplained action.** #214 closed 2 s after #216 merged. → After each queue merge, list PRs that were recently closed without merging. Workers check their PR is open before pushing.
- **A release tag's target is the release PR's own merge commit,** not whatever master is when tagging; queued PRs land on top within minutes.

### CI
- **"Re-run failed jobs" can't fix a screenshot failure** (2026-12-02, #425/#419): artifacts are named `linux-game-${{ github.run_attempt }}`, so attempt 2's shards look for `linux-game-2`, which only a re-run build job would upload. → Until that is fixed, re-run the whole run (`POST runs/<id>/rerun`) when a build or shard was cancelled; after the fix, artifacts are found across attempts.
- **Check githubstatus.com before diagnosing CI** (2026-12-02): an Actions outage (16:26 UTC, "Incident with Webhooks and Actions") showed up as externally cancelled jobs, pushes with no visible runs, and 15+ runs stuck queued. It was first blamed on the owner's plan change, and runs were dispatched in duplicate. → When jobs cancel without a push or runs stop starting, read `https://www.githubstatus.com/api/v2/incidents/unresolved.json` first; during an outage, dispatch and re-run nothing, then re-run cancelled jobs and re-queue dropped PRs after recovery.
- **The `ci:full` helper went red whenever runners were busy** (#421, #425, 2026-12-02): `ci-full-rerun.sh` waited 5 min for a Changes job still queued for a runner. → A Changes job that hasn't started reads the label itself; only an in-progress one needs handling. Helper jobs must never wait on runner capacity (they also hold a runner while waiting).
- **Diff renders against the master run at the PR's merge base,** not the newest row of `index.tsv` (on 2026-12-02 it was 20+ commits old and every scene read 20–37 off).
- **Ten-plus workers pushing saturates the runners and starves the merge queue** (2026-12-01: queue entries waited 45+ min for a runner, macOS jobs were cancelled with "not acquired by Runner", and nothing merged for ~1.5 h). → Workers push only when they need a CI result (one push per round of fixes), commit WIP locally in between, and re-run only confirmed infra failures, once. Size the worker count to runner capacity, not to the agent budget.
- **GitHub release downloads can fail for hours with HTTP 618** (vcpkg-tool, Slang, plus the apt mirror once; about 8 jobs on 2026-12-01). `Invoke-WebRequest -MaximumRetryCount` never retries a 618, and vendor bootstrap scripts are hidden network steps. → Pinned tools come from a checksummed cache (#340, #348), never a per-run download.
- **cinematic / terrain-forest render in one of two states from run to run** (#319). First blamed on the PR shard layout, then on a one-time master flip; both wrong. PR runs of render-neutral PRs (#291, #282, #323) and master runs each land in either state. → Never explain a render row by the CI layout or a "flip" without diffing two runs of the same code. Until #319 is fixed, table those two rows as "#319 bistable" when the pair (0.046 / 60, 0.021 / 29) matches exactly.
- **A fix to `ci.yml` does not reach PRs whose runs predate it, and re-running those runs does not help** (#299, 2026-12-01). A `pull_request` re-run reuses the original event's merge commit and workflow file, so #282, #285 and #292 kept failing "no results from any screenshot shard" after `c36c8251` fixed the merge step. → After a CI-workflow fix, PRs that need it get one new push (a master merge is the allowed exception to "merge master only on conflict"); don't re-run their old runs.
- **Splitting a CI job multiplies its exposure to setup flakes:** every parallel job repeats the downloads (#296). → Retry every network step in shared setup before splitting, not after the first dropped queue entry.
- **A green run doesn't mean the scenes rendered.** #169's three scenes failed to load and CI passed. → Read `entry.md` for non-ok rows; #125 now fails such runs.
- **The `ci:full` label can't be a `labeled` trigger on ci.yml.** Any label would then re-run required checks as "skipped", which counts as success (#244). → Use a separate re-run workflow (#258).
- **sccache starts cold.** After #244 the first queue runs were as slow as before; the speed-up shows once master's push run has written the cache.
- **A PR that tightens the build** (warnings as errors) is rebased onto the newest master right before merge. Grep every OS's latest logs for warnings first: #167 had landed three MSVC C4189s that #125's `/WX` would have turned into a red master. MSVC C4189 fires on constexpr locals read only inside a `[&]` lambda; hoist them to namespace scope.
- **A docs PR's `pull_request` run skips every check, but the queue runs them all** (#273). `check-versions.py` scans `docs/*.md`, LEARNINGS included, and failed the queue on a lesson that quoted an old `find_package` version. → Never write a literal version in a `find_package(quat3d …)` example outside `docs/releases/`; run `python3 scripts/check-versions.py` before queueing any docs PR.
- **Write `Fixes #N` lines from the start.** A PR merged before its body said `Fixes` leaves its issues open (#125).
- **Windows CI pipes use cp1252.** A script that prints a path must survive non-ASCII; use `-X utf8` or `errors=backslashreplace` (#269). The release smoke test unpacks under a non-ASCII folder on purpose.
- **Repo transfer:** moving to the quat3d org cancelled every in-flight run. Re-runs of old events then compared the stored `head.repo.full_name` with the new `github.repository`. → Compare repository ids, not names.

### Builds, SDK and releases
- **A version bump missed the `find_package(quat3d <major.minor>)` lines and plugin.json** (#216). → Run `scripts/check-versions.py` (#266), plus `ctest -L sdk` and `cargo test`, before the dry run.
- **After a master merge, run the full `ctest` set, not only engine_tests.** `sdk_docs_check` caught #181's new Support headers missing from `docs/sdk.md` on all three OSes. A public header goes in `Quat3dSdkHeaders.cmake` *and* `docs/sdk.md`.
- **`include_guard(GLOBAL)` on a CMake module that only sets directory-scoped variables** left later includes in other directories with nothing (#266: `QUAT3D_RUNTIME_DATA` was empty at top level because `src/pack` included it first). → Guard only modules that define functions or targets.
- **Never open a file from a UTF-8 `std::string` on Windows.** MSVC's ifstream reads it in the ANSI code page, so every Windows package under a non-ASCII folder lost its star field (#266). → Pass `std::filesystem::path` end to end.
- **Two SDK-surface PRs always touch the same doc lists** (`sdk.md`, `scripting.md`, `components.md`), so whichever lands second re-merges (#163 / #148, #256 / #181).
- **check-compile can't see a definition removed from a `.cpp` that other files still use** (#282). An edit to `det_math.cpp` cut off its `extern "C"` wrappers, which MikkTSpace and Clipper2 call, so every executable would have failed to link; only a local full link caught it. → After editing a shared `.cpp`, link `game` and `engine_tests` (or at least `nm` the object for the symbols other targets import) before pushing.
- **`scripts/check-compile.sh` adds `-Isrc` to every file,** so it accepts includes the real target can't resolve (#241). A check-compile pass doesn't prove include paths.

### Rendering correctness
- **A function returning a deferred recorder must not keep its data in a member.** `TerrainPass::shadow_casters` filled one list; the rain-occlusion map called it again before the CSM recorded, so distant terrain lost its sun shadows (#253). It was found only by a render diff on an unrelated PR. → The returned caster owns its data or reads a per-view GPU selection. Test that a second collection leaves the first intact.
- **No overloaded `.w` side channels** in push or frame constants (#178 vs #127). Give every value a named field, and test with non-uniform inputs so a wrong lookup changes the result.
- **Slang `discard` is OpKill.** A discard before texture sampling or `fwidth` leaves the quad's derivatives undefined (#167). → Discard after all sampling, or use demote-to-helper.
- **Season-transition snapshots compare against the previous frame's sample,** not live state the frame has already changed (#209).
- **GPU tests assert ratios to an in-test reference, not absolute luminance.** #150's albedo change moved a lit point from 0.0551 to 0.0195.
- **When a merge moves master outside another PR's capture bands,** re-derive the bands from master's current renders; never widen them to pass.
- **A cooked table derived from a tunable model goes stale silently.** #178 made the atmosphere medium tunable while the dusk table matched only the default medium (#271). → When a constant becomes a setting, list every table cooked from it.
- **A textually clean merge can break a frame-loop invariant** (#149's swapchain recreate vs #123's bounded waits). After merging master into a frame or RHI PR, re-read every wait and submit path the other side touched. For each header whose signature your branch changes, check-compile every TU in the merged tree that includes it.

### Sessions and review
- **Nothing wakes an idle worker when its CI finishes** (2026-12-01: six workers idled as "review ready" with runs pending; one PR sat `dirty` with no CI). → Workers schedule their own `send_later` check before idling on CI; the brief template says so. The orchestrator's check-in reads each idle worker's `status_detail` and nudges.
- **Sessions' stop hook counts commits pushed only to `<branch>-wip` as unpushed** (clouds worker, 2026-12-01), so the "WIP to `-wip` while CI must finish" rule fights the hook and the worker ends up pushing to the PR branch, cancelling its run. → Accept the cancelled run and table the final head. Workers who need an intermediate CI result push it first and keep later commits local only briefly.
- **This account's sessions cannot delete branches** (git push `--delete` disconnects; REST returns 403). → List merged `-wip` and release branches for the owner in STATUS.
- **A hunk-level split needs `-U0`.** Splitting one working tree into per-issue commits by `git diff` hunks merged neighbouring table rows from different issues into one hunk at the default context (#286). → Generate per-issue patches with `git diff -U0`, apply them with `git apply --cached --unidiff-zero`, and compile-check each intermediate commit in a throwaway worktree.
- **`Option<Option<T>>` fails clippy pedantic** (`option_option`, #286). For "null means X, absent means Y" MCP parameters, use an untagged enum with a `()` variant (#291 uses `SelectTarget { Entity(..), Nothing(()) }`), so a missing field is refused rather than read as null.
- **A repository rename strands every session bound to the old name** (quat3d move, 2026-11-30). Workers, reviewers, the Scanner and Visual QA could still read but every GitHub write and push was refused, and the old orchestrator lost API access. → After a move, start code-writing sessions on the new name; old sessions do read-only work and send their text to the orchestrator, which posts it. Keep PR bodies complete so any session can post or resume them.
- **Usage can stop every session at once.** → Workers push compiling WIP at least every ~30 min and keep the PR body's Handoff section current after each push; the orchestrator keeps STATUS.md's open-PR and live-session tables current in a docs PR, so a new account can resume from GitHub alone.
- **Review renders numerically.** Visual review by eye missed a missing terrain shadow across several heads (#183). → Compute mean abs and max per scene against master. Any unintended row over ~2 blocks until its explanation is checked against the pixels it claims to explain.
- **A reused reviewer can finish and then be blocked from posting and from messaging back** (#256 sat 3.5 h). When a review is overdue, check the session's `status_bucket` / `needs_action` and pull the text from its events. Reused reviewers may also decline to post outside their original brief, so post the text as the orchestrator.
- **Never `git checkout -B` in a second worktree a branch the main checkout has open** (again, 2026-11-30; see "A temporary worktree moved another worktree's branch"). The main checkout then shows thousands of staged changes. Restore it with `git checkout -f <branch>`, after checking that the index tree equals a commit already on the remote.
- **Holding a local master merge conflicts with workers' stop hooks,** and backup-branch pushes are refused. → Record the held resolutions in the PR body; with the merge queue, PRs rarely need to pre-merge master.
- **Never `git stash -- <paths>` during an uncommitted merge;** it drops the merge state.

- **A hung queue job holds its group for 3 hours (2026-12-01).** Queue run 46699580553's "Linux no-editor build" usually takes minutes, but it hung until the 3 h job timeout. The clang+libc++ gate then failed ("linux-noeditor: cancelled") and dropped #323 from the queue a 4th time. Rule: a queue job running far past its usual time is a hang; since 2026-12-01 21:36 the orchestrator may cancel superseded runs (owner's permission; see STATUS). Every job gets a `timeout-minutes` near 2× its p95 (#360, in #357), so a hang fails fast instead of holding a runner for 3 h.

### Orchestrator and CI (2026-12-02 / 03)
- **Find the failing step before diagnosing a red job** (#453). macOS logs list the informational Paravirtual GPU failures (#237/#109) even in green jobs. The orchestrator blamed a device-features change; the real failure was a SegFault in engine_tests_cpu. → Find the step that actually failed, and compare with a green macOS log from the same hour.
- **A queue ejection is silent** (#405/#406, 22:53). A failed queue build removes its whole group, and `auto_merge` was already cleared when the PRs entered, so "auto_merge false, not merged" means either queued or dropped. #406 sat out of the queue for an hour. → `scripts/orchestrator/watchdog.py` reads each PR's last merge-queue timeline event and reports `REMOVED`.
- **ALLGREEN grouping holds green entries** (#415). With `grouping_strategy: ALLGREEN`, a green entry waits for every build in its group, so one slow job holds them all.
- **Re-arm the watchdog in the same turn you read it.** The orchestrator dropped it for ~25 min (23:10–23:34), and again after each worker restart. → Every hourly check-in starts with `pgrep -f watchdog.py`. `&` or `disown` in a foreground Bash call gives no completion notification; use `run_in_background`.
- **Shard a suite before it reaches ~70 % of its timeout** (#458). The Windows GPU suite ran 894–1776 s against an 1800 s ctest limit and timed out the #405 group. Three shards fed from one build take 325–517 s each.
- **Cache restores can fail silently** (#465). `actions/cache/restore` turns a 429 rate limit into a warning plus a miss, so the job cold-builds vcpkg for ~47 min. #468 retries expensive restores and warns on a cold build.
- **apt can hang a job until its timeout** (#470). `apt-get update` on the Azure mirror stalled for 75 min twice (#453 shard 2/3; #379's queue run, which got #379 ejected). #468 puts every apt call under `timeout` with Acquire timeouts and a fallback mirror.
- **Outage zombie runs** (#419). A pull_request run created during the 16:26 outage sat queued with zero jobs, and cancel returned 409. → The worker merges master and pushes to get a fresh run.
- **Render drift has a cause on master first.** "Every row moved a few levels" on two PRs was #418's exact cloud-noise bake landing between master runs. → Diff against the newest master run that contains the base, and diff master against master before calling it nondeterminism.
- **A reviewer catches UNORM ties before NVIDIA does** (#400: self-shadow 0.5 → 127.5, as in #393/#414). → Check every value written to an 8-bit UNORM target that a later decision compares with a threshold. Decode by snapping to the code first (`floor(a*255+0.5)`): NVIDIA's `a*255-128` was one ULP off.
- **Worker lessons:**
  - #453: `JsonFields` holds a reference, so never build one from a conditional with a temporary arm. Merged field sets need disjoint JSON keys. A descriptor index read from shared memory after a barrier is workgroup-uniform, so dynamic indexing suffices.
  - #438: clang -O2 constant-folds `a*b+c` as fused even without FMA hardware.
  - #455: set-less compute pipelines still need DESCRIPTOR_BUFFER_BIT (VUID-08117), and only `--validation` caught it.

- **A queue merge logs a removal too** (#452). GitHub records `removed_from_merge_queue` when the queue merges a PR, so the watchdog called #452 ejected. → The watchdog ignores queue events on merged or closed PRs.
- **Never run a second watchdog with its output discarded.** A stray one-minute copy (08:00) advanced the state file and could have swallowed events. → One watchdog, always via `run_in_background`, and a hand check of open PRs if a copy ever runs silently.
- **A test added on master can break another PR at queue time** (#476, 08:15). #379 added a test that built `ScriptRuntime::Options{path, {}, false}`; #476 changed `Options`, and the merged tree failed `-Wmissing-braces` under `-Werror`. Neither PR's own CI could see it. → Build option structs with designated initialisers, and when a PR changes a struct, grep master's tests for brace-initialised uses before queueing.
- **gtest's filter does not run `DISABLED_` tests** (#491, #493). A remote runner that takes only a filter can't reach an opt-in timing test. → Give remote runners an explicit pass-through (`gpu_tests.py --also-run-disabled`).
- **Expected values that depend on filtering are not portable** (#496/#497). The particle tests drew the default soft sprite, whose mip-filtered centre alpha (~0.98) lands one fp16 step either side of the bound on NVIDIA and lavapipe. → Draw exact inputs (a 1×1 opaque sprite) so the expected value is exact, then use one fp16 step as the tolerance.
- **Worker lessons:**
  - #491: a "stale equals fresh" property test needs a scene that fills the volume and isn't periodic in it; compare after every step, and mutate the code to confirm the test fails.
  - #491: compare an incremental cache with a fresh one built for the same placement, not the same camera (scroll hysteresis).
  - #486 review: a second lookup path into the same cache (media vs opaque GI) must apply the same visibility test, or it leaks light the first path fixed.

- **The `auto_merge` field doesn't show queue membership** (2026-12-03). Queued PRs read `auto_merge: null`, which looked like ejections. → Check the issue timeline's last `merge_queue` event (`added_to_merge_queue` / `removed_from_merge_queue`).
- **A PR far behind master can pass its own CI and still fail in the queue on a look target** (editor-inspector moved with #453 + #400). → Before queueing an editor or renderer PR, check how far behind its base is; if master changed the same area since, merge master first and let PR CI run. Groups stacked above a failing entry fail too: re-check and re-queue them.
- **`git ls-tree runs/master/ | tail` sorts by name, not time.** An old master run made #486's gi-room look 89 % changed. → Diff against `runs/master/<current master short sha>` (or the newest one in master's first-parent log that exists), never the alphabetically last run.
- **Cancel a run only after its replacement is on the remote** (#516). A worker cancelled its mutation run because its revert push "had run", but the push had failed on a bad flag. → Verify the new head with `git ls-remote` before cancelling, and cancel only runs that a newer head supersedes.
- **A preservation test's sentinel must be a value the bug can't produce by chance** (#453). The decal "albedo alpha unchanged" test started at 128, which a half-opacity decal also writes, so it couldn't fail; 200 does. → Run every new test against the bug it guards and see it fail.
- **Two PRs can claim the same G-buffer bits without a textual conflict** (#455 vs R28). Parallax put its self-shadow in the material alpha where foliage kept its shading-model ID; foliage read 0.8 % darker after the merge. → When a PR changes a render-target channel's meaning, grep every writer and reader of that target on master and in the open PRs (decals #453 too), and pin the encoding with a GPU test.
- **Test a nondeterminism hypothesis on a fixed variable before fixing it** (#518). vista, vista-valley and scatter-curves came in two variants and the runners span three CPU models, so llvmpipe's CPU-dependent JIT looked like the cause; pinning `LP_NATIVE_VECTOR_WIDTH` didn't settle it, and vista still differed (0.083 mean, max 10) between two runs on the same EPYC 7763. → Record the host CPU with every capture, compare same-host pairs first, and only then change the renderer or widen a band.
- **Worker lessons:**
  - #486: never compare a GPU lookup with its CPU mirror next to a step function of filtered inputs. Exclude a derived margin around the step, assert the excluded share stays small, and keep the mutations failing.
  - #486: put per-element diagnostics into a GPU test kernel before paying for a remote GPU run; one diagnostic run found what a rerun would only have repeated.
  - #516: the first two-process net e2e found a bug loopback unit tests missed: the host aged unauthenticated peers before polling the frame's messages, so a host frame over 5 s (a lavapipe pipeline compile) dropped a client whose hello was already queued. → Run e2e tests on slow devices, and check timeouts after the frame's events are processed. Measured connect times: Windows CI 10–12 s, Linux 0.5–0.7 s (#523).
  - #522: a test must not assert an ordering that rests on wall-clock durations on shared runners; test the sort with constructed inputs.
- **PR CI renders the PR merged with master at the time it ran** (#533, 2026-12-03). An ocean-buoyancy "regression" on #518 was #482's intended change, already on master. → Before calling a render diff nondeterminism or a regression, find the run's actual merge parent (the `+<sha>:refs/remotes/pull/N/merge` line in a screenshot job's checkout log; its first parent is master) and diff against a run on that same master. The newest master run can predate a render-changing merge (#536 against #513's parallax change).
- **parallax-closeup and parallax-courtyard have master variants too** (ba182009 vs 10ca54a1/4680e311/bc6d8cfa, mean 0.08). → Add them to the known-noise rows with vista, vista-valley, scatter-curves and the editor fps text; compare against several master runs before calling a parallax change real.
- **Read step timestamps before naming the step that ate a job timeout** (#516/#531). "The cache restore hung" was really a 48-min sccache-rate-limited build. → Diagnose from the log's step start/end times, not from the last step printed.
- **Check open and queued PRs for overlap before assigning** (#517 vs #531: both added an apt retry). → grep open PR diffs for the files and functions an assignment will touch, and sequence or merge the work.
- **Check an issue's attribution before fixing it** (#504, from #536). "The tracer leaks under thin roofs" came from one probe read-back; driving the same shaders with known geometry showed no leak. → Reproduce with the real shaders and controlled inputs first (slangpy + lavapipe runs the engine's Slang without an engine build).
- **A worker whose brief says "stop after X" refuses new work sent later by message** (#523, 2026-12-03), and one told "don't push" can have later pushes refused by its own session's permission check even after the orchestrator lifts it (#516). → Put every item a worker should do in its initial prompt; hand follow-ups to a fresh worker instead of relaying permission.
- **A new CI job can pass on its own PR and then fail on every PR after it** (#527's macOS quat-mcp job: `closed_port` connects time out on macOS instead of being refused; fixed in #547). → Run a new OS job several times and on a second PR before queueing; keep new jobs out of the required set until they have a clean day.
- **Wall-clock assertions flake on shared runners in every form** (#522 reopened: a 0.5 ms spin measured 6.8 ms on macOS). → Test timing arithmetic through an injected clock; keep at most one coarse wall-clock smoke check.
- **Descriptor slots and sets come from reflection** (#439):
  - Search for literal slots with `(\.|->)write_\w+\([0-9]`; `\.write_` alone missed 9 writes through `DescriptorBuffer*`.
  - Slang's JSON reflection lists every global for every entry point. For what an entry point uses, read the SPIR-V 1.4+ `OpEntryPoint` interface.
  - A shared `ParameterBlock` lands after the importing shader's own globals, so its set differs per shader (#524's forward decals: set 1). Take the set from reflection.
  - Slang emits aliased SPIR-V variables (same name and slot) for a `ByteAddressBuffer` read at several widths; tools that walk descriptors must merge them.
- **KTX-Software in a cloud vcpkg build** (#439, #367): reproducing GitHub's tarball with `git archive` fails the SHA (LFS content). A local `vcpkg_from_git` overlay portfile (FETCH_REF v4.4.2) builds it; afterwards turn `VCPKG_MANIFEST_INSTALL` off in the build cache and restore the portfile.
- **Warn about a setting where the engine already has the measurement, once per value** (#542). A per-frame or camera-keyed log flaps between rooms.
- **An override for comparisons must leave the default path byte-identical, and CI proves it** (#544). Make comparison renders with a dispatch input; the PR's own look checks show nothing moved.
- **Net e2e lessons** (#516, #507):
  - Advance clocks before a frame's events and judge deadlines after them.
  - Open a connection only once the loop that answers it is running.
  - A deadline must cover a slow client's first frames, not just the network.
  - Log the quantity in question early: two speculative fixes cost two CI cycles where one log line settled it. Print an e2e's key timings on a pass too.
- **Worker hygiene** (#516):
  - Verify each step of a multi-step git command before the next: `git revert -q` printed usage, and the following `--amend` rewrote a commit.
  - Send a status message after the action's result, never in parallel with it.
  - After a class layout change, rebuild every includer; stale objects gave garbage values.
  - With no `.clang-format` in the repo, never run clang-format.
- **Tonemap comparison through CI** (#544, #367):
  - When adding a cross-file helper, grep every caller for the header's include before pushing. The missing `app/app_config.hpp` include passed the Linux dispatch builds and broke macOS and the shipping target.
  - KTX-Software v4.4.2's `git archive` tarball does not reproduce the SHA-512 pinned in `ports/ktx/portfile.cmake` in a cloud container (any gzip level, LFS smudge skipped). Use a `vcpkg_from_git` overlay or take renders from CI; never edit the pinned hash.
  - `workflow_dispatch` comparison runs need a concurrency group per input value: with one group per ref, GitHub cancelled the middle of three queued dispatches.
  - Comparison renders come from CI with an env override and a per-run artifact (about 1 h for three parallel full-tier runs), with no local build.
  - A push cancels the in-progress PR run (`cancel-in-progress`); hold a push when a result you need is about to land.
- **Hydrodynamics tests** (#482, #483):
  - Each behavioural clause needs a case that fails under its revert. Mutation runs found six reverts the tests let through (drag limiter on absolute rather than relative velocity, Reynolds number from absolute velocity, cos θ dropped from the slam, slam torque dropped). "Relative to X" switches are pinned cheaply by Galilean pairs, oblique entries and off-centre impacts.
  - Per-tick state that resets on rebuild needs a seeding rule: a fresh slam state compared against "nothing" turned a body spawned afloat in moving water into a slam.
  - Choose the metric that fails clearly under the mutation: correlation barely separated "rides the waves" from "ignores them"; RMS(v−u)/RMS(u) separates them by more than 2×.
  - Clamp each term of a sum at its own floor and test an intermediate value: only the foam sum was clamped, so below its threshold the slam term went negative and silently subtracted foam, and the saturated-only tests missed it.
  - Declare `[format("…")]` on a new compute shader's `RWTexture2D`: slangc compiles it without, and only the engine's pipeline loader rejects it, so in CI the GPU tests were the first check.
  - A GPU-versus-CPU test must exercise the data layout's indirection (nonzero offsets, several entries); with one stamped body it cannot catch a shader that ignores per-body ranges.
  - After setting a body's velocity abruptly, hold the state a few ticks before measuring a steady-state quantity; the jump itself triggers slamming.
- **Capture determinism** (#534, #529):
  - Log whether a fix actually runs on the row it targets before claiming it works: the converge phase ran 0 frames on vista.
  - Gate a capture-wide behaviour change per row and check a full run before generalising; it moves unrelated rows (weather, seasons, fog).
  - Compare a PR's own runs with each other (PR renders are merged with master). Shards now record the runner CPU in `meta.txt`: vista's two stable outputs followed the runner CPU model across attempts.
- **Real-GPU CI** (#406, #554):
  - The first real NVIDIA run of the GPU suite in the merge queue failed 183 tests that lavapipe passes. Bisect on the cheapest discriminator (one test filter, about $0.01 per L4 run) across old CI bundles before reading code. Bundles expire, so record the bundle SHA of every run worth comparing against.
  - A GPU assert that fails must print what it read (min/max, the first failing texel and its value, the clear value). "Expected true" on a read-back gives nothing to diagnose without another paid run (#555).
  - The Modal client reaches Modal through the agent proxy only with `pip install 'modal[api-proxy-support]'`; plain `modal` fails with "Could not connect to the Modal server".
- **Orchestration** (2026-12-03):
  - An approval relayed from another session is not the user's approval in the receiving session. Workers refuse it, and the classifier refuses the orchestrator's attempt to stretch an owner rule (the bless branch). Ask the owner to act in the worker's session, or to state the exception explicitly.
  - GitHub's `mergeable_state` reads `unknown` while it recomputes after master moves. A watchdog that compares states must keep the last known value through `unknown`, or every restart re-reports old conflicts.
- **Orchestration** (2026-12-04 night):
  - A cancelled duplicate of a required check masks an earlier success (#453). The PR's `pull_request` run was cancelled by concurrency after a dispatched run had passed `quat-mcp (Rust fmt, clippy, tests)`; GitHub counts the newest check run of each name, so the PR read `blocked` with every check green. → Re-run just the cancelled job (`POST actions/jobs/<id>/rerun`), not the whole run (that would include the Modal job).
  - Before relaying a follow-up, check which worker owns the PR (#407 went to the #554 worker first, which refused it as outside its brief). → Keep a PR → session map in the orchestrator notes; look the owner up in `list_sessions` rather than guessing from the track name.
  - Hand the reviewer's cheap non-blocking findings back to the worker before queueing (#524: a descriptor buffer allocated every frame, a shader capacity literal duplicated from C++). Fixing them cost one CI cycle; the rest goes to one follow-up issue.
- **Bisecting a GPU regression through CI** (#554):
  - `gpu_tests.py`'s cost guard only accepts bundles from `push`, `pull_request` and `merge_group` runs, not `workflow_dispatch`. Don't bypass it with `--bundle`.
  - A `pull_request` run builds `refs/pull/N/merge`, the head merged into the base. Bisecting against master would pull today's master (and the bug) into every point. → Open a scratch draft PR whose base branch sits at the bisect point (or its parent), and check `<merge>^{tree}` equals the point's tree before spending Modal.
  - Points older than the bundle-upload change need it cherry-picked; check that the tree differs only in those CI files.
  - `workflow_dispatch` runs the `modal-gpu` job (about $0.035) on any branch whose `ci.yml` has it; count it against the worker's cap.
  - Narrow the symptom first: three ~$0.01 runs separated "draw path broken" from "depth cleared to 0" (z = 0 draws, z = 0.5 is rejected, an empty pass reads 0).
- **Worker lessons:**
  - #558: test timing arithmetic with an injected clock that the test advances; never spin and compare wall-clock durations on shared runners.
  - #557: a red-run mutation that leaves a parameter unused fails the `-Werror` build instead of the test. Reference every parameter in the mutation. Before starting a review follow-up, diff its list against master; most of #515's points were already fixed.
  - #453: an async resource that defines a draw's shape (a decal's albedo alpha) must gate the draw until it is resident, not fall back to a neutral value. After merging master, list the API or security migrations it brought and check the branch's new code follows them (#385's `read_confined`). A new top-level asset folder shifts every editor screenshot.
  - #453: a push that resolves a merge conflict may start no `pull_request` CI run. Check `actions/runs?head_sha=` within ~10 min and dispatch `ci.yml` if none appears; never push an empty commit or close and reopen the PR.
- **Orchestration** (2026-12-04 morning):
  - Launch the watchdog with the tool's background mode, never with `&` inside a foreground command. The `&` copy wrote its events to /dev/null and had to be killed.
  - Batch probes per CI cycle. A diagnostic branch costs about 45 minutes of CI per push. When a probe result is about to come in, add the next likely discriminators in the same push, and cancel the superseded run; cancelling superseded runs is allowed.
  - Workers cannot delete branches through the proxy (403). Scratch branches are listed for the owner to delete.
- **Diagnosing a GPU-only failure** (#554):
  - If the code of a run that once passed now fails on the same GPU type, the environment changed (driver, host, harness). Stop bisecting engine history.
  - Build up the failing setup piece by piece from a passing probe: clear value, image usage, barriers, attachment count, then the passes around it. Each step costs one L4 run (about $0.01) and removes one hypothesis.
  - Read the code path before naming a suspect. The culler returns before creating any pass for an empty draw list, which ruled it out for the empty-frame test.
- **A fix that removes an over-bright term exposes old artefacts** (#569): the sunlit pane was near-saturated, which hid a GI step (#572). Auto-exposure moves every pixel when a large bright region darkens, so a 94 % pixel change can come from that alone. Before suspecting a global effect, compare per-region ratios and the pre-fix row profile.
- **Real assets and engine features** (#455 video): Poly Haven GLBs carry no engine extras, so the foliage wind never applied to them. A feature that relies on per-material extras needs a cook-manifest or import path before real content can use it. Render feature videos locally on lavapipe ($0) with CI's game artifact before spending Modal.
- **Worker lessons:**
  - #548: keep heavy one-off tooling (ffmpeg) in an image layer only its feature requests. Encode frames where they are rendered instead of streaming raw frames back.
  - #568: never quote exception messages in anything a CI job publishes. Name the type and site; put detail in a private file. A sanitizer builds its output from slices between matches rather than editing its input, which CodeQL also accepts as a barrier.
  - #571: a bounded lock wait in a signal handler uses `clock_gettime`, not `std::chrono`, and releases only a lock it acquired.
  - #574: a varying struct shared by several fragment variants leaves outputs unconsumed. Declare optional varyings through generics (an empty struct means no varying) and give each combination its own vertex entry point.
  - #575: a cloud container can build a reduced GPU test binary (the module dirs plus tests/support, flags from `scripts/check-compile.sh`'s compile_commands, libktx stubbed, shaders cooked with slangc, lavapipe ICD). lavapipe timestamps leak between zones, so time the whole graph with and without the pass. A GPU-vs-CPU test needs a "reverted channel differs" check so it cannot pass by being insensitive.
  - #566: navmesh.cpp and its test build standalone with Recast, glm and googletest, a fast loop without vcpkg.
  - #569: a new consumer of a shared lookup (the CSM) reuses one Slang function and one binding class, never a second copy of the stand-in resources.
- **Orchestration** (2026-12-04 midday):
  - Diff a PR's renders against the run of its **exact** base. The nearest `runs/master/*` ancestor can predate a merged PR whose run is stored only as `runs/pr-N/<sha>`; #569's diff then showed #524's new glass pane as a #569 change. → Walk the PR's first-parent history and take the first commit with any run directory.
  - A worker blocked on a question may never message. The GI worker waited 2.5 h on a permission refusal (overriding a vcpkg SHA-512 pin, rightly refused). → Each check-in reads `list_sessions(children)` and the last result of every idle worker, not only the inbox.
  - Workers without vcpkg use CI as their build: open a draft PR with the diagnostic as a normal test that prints and asserts, then read the job log.
  - Know which bless path a rule is about: `feat/modal-screenshots-bless` is the L4 reference set only; look changes bless from the PR's own lavapipe run.
- **Untrusted binary formats** (#586): a checksum guards against corruption, not a crafted file. When a format stores derived data (portals from a grid), re-derive it on parse and require equality; that covers range, order, duplicates and extent at once. Put a bake-revision constant in any stale key.
- **Probe classification and unvoxelised geometry** (#572): DDGI-style classification switches off probes with no voxelised surface nearby, so blended or transmissive draws (glass, water, particles) sample only inactive probes and read zero. Fix the classification input, not the lookup.
- **Creation order as a GPU discriminator** (#554): when a GPU-only bug depends on the order images are created, assert on the allocations' placement (memory block, offset, size) on lavapipe for free before spending L4 runs.
- **Orchestration** (2026-12-04 afternoon):
  - A worker waiting for `runs/pr-N/<sha>` to publish gets no notification when it lands; #553's worker sat idle 2 h. → Workers waiting on a publish re-check with `send_later` (~20 min); the orchestrator checks idle workers' last results each check-in.
  - A green PR can still be far behind: #455 was 52 master merges behind its blessed look targets. → Before queueing a look-changing PR, check `git rev-list --count --first-parent <merge-base>..origin/master`; merge master and re-check the targets first.
  - A size cap applied to a sorted list keeps whatever the sort favours: the transparent list is back-to-front, so capping it at 128 keeps the farthest boxes (#598). → When capping, state which end survives and pick it on purpose (usually nearest the camera).
- **Ask the driver before blaming it** (#554): print `vkGetImageMemoryRequirements2` with `VkMemoryDedicatedRequirements` for the failing images. The L4 reported 1 KiB alignment and no dedicated preference, which proved the failing placement legal and moved the fix from "our allocator" to "policy around a driver/sandbox defect". Ship best practice ungated (dedicated attachments); gate pure workarounds on the vendor with the evidence in a comment.
- **Light leaks through thin occluders in probe GI** (#504): filtered visibility moments average hits over a wide lobe; for a plane seen obliquely the mean lands short of the shaded point and Chebyshev accepts the probe. Clamp ray distance relative to probe spacing, cap variance relative to the mean, and apply light-bleeding reduction (Lauritzen, GPU Gems 3 ch. 8) before reaching for a new atlas channel.
- **Async jobs and reproducible captures** (#529): a job polled with `wait_for(0)` lands on whichever frame it finishes, and temporal effects (cloud history, TAA) carry a one-frame shift into the capture. In fixed-timestep runs, consume results on a fixed poll after submission; keep non-blocking polls for normal play.
- **GPU atomics order work nondeterministically** (#599): an atomic slot counter across workgroups makes draw order depend on scheduling. Where output order is visible (blending, captures), derive slots from a rank and a prefix scan instead.
- **Make the validation layer the test oracle** (#595): to prove an argument reaches the driver, pick a format that never supports the feature, and include a control case that shows the layer objects when the argument is dropped.
- **Each dedicated allocation is one `vkAllocateMemory`** (#594): watch `maxMemoryAllocationCount` if attachment counts grow.
- **Shared G-buffer channels collide silently** (#455, #612): R14.2's shading-model ID was moved twice by parallel work that claimed a "free" channel (R28 material alpha, #459 albedo alpha); the second collision showed only as a 0.8 % lighting drop. → Per-surface classification lives in the shading-model target (SV_Target3) as a byte-exact bitfield, decoded through `lib/shading_model.slang`; `mesh_pass.hpp` lists every writer and reader of each target. After every master merge, grep both sides' SV_Target writers, struct-size `static_assert`s and push-constant offsets: textual merges were clean three times while the meaning collided.
- **Mirrors need their contract tests run** (#612): a new shader constant (`MATERIAL_NO_DECALS`) passed every local GPU test and failed `MaterialContract.FlagBitsMatchTheCppEnum` on CI. → When adding a shader constant, add `MaterialContract*`, `*Layout*`, `*Contract*` to the local run.
- **CI renders the PR merged with master at push time** (#455, #569, #587): a row that moves without your code means master moved. Find the run of the PR's exact merge base (a merged PR's own `runs/pr-N/<sha>` when master has none) and compare against that; #587's `horizon` row was #600's, which #587 predated.
- **A look target must catch the feature it shows** (#612): the courtyard's emissive decal rendered like a dull painted one in daylight, and nothing failed. → A look change that demonstrates a feature adds a region bound that fails if the feature stops working (e.g. emissive region luma above the lit floor).
- **Widening a bound to fit a new measurement is a smell** (#597): a new corner check read 1.72 of the path tracer and its bound became 1.9. Accepted only because the test was new and the follow-up (#442) owns bringing it under 1.33; otherwise find out whether the value predates the change first.
- **Reviewers that cannot build guess** (#587): a reviewer called a long `use` line a `cargo fmt` blocker; CI's fmt job was green. → Reviewers say "not run" and defer to CI for style; the orchestrator checks a claimed blocker against CI before relaying it.
- **Worker lessons** (2026-12-04 evening):
  - #455: set-less compute pipelines on the descriptor-buffer backend still need the descriptor-buffer flag (VUID-…-08117). Don't hash cells of positions two transform chains compute (whole-metre positions sit on cell borders). A pixel-level GPU twin test interpolates barycentrically in the covering triangle. Diagnose a look complaint by switching one term off (the olive backlit canopy was crown self-shadowing); closed crown shells need a Beer–Lambert thickness term (σ = G·LAD), cards and grass σ = 0. Local vcpkg: KTX's tarball needs a scratch `vcpkg_from_git` portfile; a release-only overlay triplet halves the dependency build; CMakeLists sets `VCPKG_OVERLAY_PORTS` itself.
  - #586/#587: run new grid/index code under ASan before the first push. A stale check needs every setting it compares stored in the output. Float-derived rebuilds are exact only on the producing build. Request paths go through `core::read_confined`/`write_confined`. A push cancels running jobs and aggregate jobs then read red: check the sub-jobs. Guard wrappers of members compiled out under `QUAT_SHIPPING` too.
  - #606/#617: balance CI shards by measured per-scene seconds (longest-first), not by name or count; `results.tsv` already records them.
  - #608: a test harness's sampled-only depth image (no attachment usage) missed #594's dedicated-memory rule and produced the 24 remaining L4 volume failures; the 64 KiB placement issue follows the depth format, not the usage.
- **Orchestrator lessons** (2026-12-05 night):
  - A render-diff base must contain every merge the candidate's CI merge contained. #613's "yellow→brown" pane was #569's intended CSM change, flagged because the base run predated #569. Check byte-identity with the merged PR's own run before blaming the candidate. A look-check pass is not "no rows changed": a row without a look target can move by 13 and pass.
  - Check the assignment record (STATUS in-flight list, session task summaries, open PRs referencing the issue) before assigning. #611 went to two workers, producing duplicates #626/#627.
  - For a global look change (tonemapper, exposure), show the owner a cross-scene sheet, not only the failing look targets. #553 failed 3 targets but darkens every scene by ~30 levels.
  - An owner approval that doesn't name the PR is not a bless approval; ask which.
  - A flaky crash that ejects queue groups is the top priority, above feature work: #620 stalled every merge for about 4 h.
  - Start the watchdog only with `run_in_background` and a timeout above its `--max-minutes` (the 30 min default killed one). Never with `&` or `/dev/null`: twice more this stretch.
- **Worker lessons** (2026-12-05 night):
  - #620/#621: release builds compile entt's asserts out, so a second `emplace` of a component the entity already has silently corrupts the pool and crashes later, intermittently and only on some platforms. `ENGINE_ENTT_ASSERTS` (#631) keeps them on in CI. Stack symbol names can be identical-code-folding artefacts (the "AudioListener" frame was Transform's pool). A pool-by-pool diagnostic found it where page heap and valgrind didn't.
  - #614: before blaming your PR for a flaky failure, check master's own runs and runs without your change. Correlating only post-queue runs misled.
  - #624: don't rebuild the test binary while the full suite runs (TestWatchdog re-execs it). Remote targets wired in shared runtime code reach the shipping player: wire them behind `QUAT_SHIPPING` guards (`quat_player_shipping_has_no_remote`).
  - #615/#608: key memory-placement rules on what the image is (depth format), not only on usage flags.
  - #622: a CI runner can serve a truncated cooked shader (406 tests failed with an opaque Mesa error at one offset). Validate SPIR-V at cook and load (#630).
  - #626: a cancel that must wait for a worker reports "cancelling" until it returns. Don't let a test race the state.
- **Orchestrator lessons** (2026-12-05 early morning):
  - master run 99cbdfcd differs from 35dc3fee in decals-courtyard/parallax-* (~0.08, max 7) though neither #614 nor #621 touches them — a master run itself can carry this noise. When a PR diff shows only those rows, cross-check against a second post-merge base (another PR's run) before calling it a look change.
  - #631 force-included a header into every TU, so every sccache key changed; the next queue run (#624) rebuilt 1530 TUs cold (~55 min) and the 65-min Linux tests job was cancelled after one test. A PR that changes global compile flags/force-includes cold-starts the cache: expect the first queue runs behind it to time out, read the step timestamps before blaming the PR, re-queue.
  - started the watchdog with & twice more tonight while typing the long command by hand. Wrapped it in the scratchpad wd.sh wrapper so the only call is `bash the scratchpad wd.sh wrapper <quiet PRs>` with run_in_background + timeout 7200000.
- **Worker lessons** (2026-12-05 early morning):
  - #635 (#634): hand the same socket from "down" to "up" instead of re-binding a released port number (another process can take it in between; Windows AddrInUse).
  - #632 (#630): the cook-time check must be the same validator the loader uses; a shallower CMake-script check passed whole-word truncations.
  - #632: a closing keyword in ANY commit message closes the issue on merge (merge queue keeps commits), whatever the PR body says. Use "Part of #N" in every commit when part of an issue is left.
  - #622: a test on the engine's real defaults must scale the settling parameter to the update period (hysteresis 0.5 at update period 4 is 0.5^4 per update).
- **Orchestrator lessons** (2026-12-06, takeover on the new account):
  - A new account's proxy can refuse GitHub archive downloads (codeload, per-session repository scope) while serving `git clone` of public repositories, so vcpkg stops working in every session. GitHub builds archives with `git archive` + `gzip -n`, so they can be rebuilt byte for byte from a clone. → `scripts/vcpkg-git-archive.sh` (#678) as `X_VCPKG_ASSET_SOURCES`. Repositories that put LFS objects in archives (KTX-Software) need them smudged in from `media.githubusercontent.com`, with `GIT_CONFIG_GLOBAL=/dev/null` so git-lfs's global `filter.lfs.process` doesn't override the smudge command.
  - The checkout's local `master` branch was 1231 commits behind, and a look-target read found no `tests/looks`. → Keep the orchestrator checkout detached at `origin/master`, and read master files with `git show origin/master:<path>`.
  - `watchdog.py --quiet-pr` takes one PR number per flag; repeat it. After a session restart, the first run can report events already handled.
  - Two PRs that bless the same scene (season-autumn in #636 and #675) go in sequence: the second merges master after the first lands and re-blesses from a fresh run.
  - Lavapipe look changes are blessed from the PR's own run (`look_targets.py bless --run runs/pr-N/<sha>`, `--new` for a new scene), checked against the run's PNGs with `look_targets.py check --images … --refs-rev origin/ci-screenshots`, and pushed together with a master merge. `feat/modal-screenshots-bless` is only for the L4 set.
  - When sending a worker a failing test, state the requirement, not the fix. #674's "fix the split, not the bound" was wrong: an exact split breaks the no-face-neighbours rule, so ceil(N/period)+1 is the bound by construction.
- **Orchestrator lessons** (2026-12-06 afternoon):
  - The watchdog was started with `&` again and twice overlapped a running copy. → The scratchpad wrapper `wd.sh` holds the whole command, reads the quiet PRs from `wd-quiet.txt`, and refuses to start while another `orchestrator/watchdog.py` runs (exit 3). Call it only via the Bash tool with `run_in_background`.
  - A PR that changes widely included headers builds cold in the queue whenever master moves under it: #612 took 43 min to build (16 for others) and hit the 65-min Linux tests limit twice. → Re-queue right after a drop, while the cancelled run's cache is warm; if it fails a third time, raise the job limit in a CI PR.
  - A worker resolving `tests/looks` conflicts kept the branch's invariants and silently reverted #636's hue bands on master. → After resolving look conflicts, diff every touched target against `origin/master`'s version, not only the branch's, and re-check the merge before blessing.
  - Bless runs predate a master merge pushed in the same commit. → Push the bless together with the merge, then check the new head's look results; re-bless only the rows that drift.
  - `git merge --no-edit` without `-m` produced a merge commit named after the local worktree branch and without the attribution lines; a follow-up commit was titled "Merge …" though it only ticked ROADMAP. Neither can be fixed without a force-push. → Always `git merge -m "Merge remote-tracking branch 'origin/master' into <remote branch>" …` with the trailers, and give a ROADMAP tick its own titled commit.
  - `ci:full` caught a no-editor link failure (#671's editor test compiled without the editor library) that the PR tier never builds. → Add `ci:full` to any PR that adds tests under `tests/editor/` or editor-only code, not only renderer PRs.
- **Orchestrator lessons** (2026-12-06 night, 2026-12-07 morning):
  - PR CI renders the PR merged with current master, not its old base. Diff a PR's run against the newest master run that contains the same master commits (render_diff of #684 against its merge-base run showed every scene ~30 levels off: that was #553's tonemapper, already in the PR's merged CI tree).
  - Screenshot references capture a fixed frame (30). A change to how fast a temporal system converges (IBL cycle length) moves rows even when the converged result is identical. → Before calling a look change "none", compare the settled frame (e.g. 90 frames) as well as the capture frame; #684's 11 rows agreed within 0.08–0.20 once settled.
  - A worker that ends its turn "waiting for the build" is never woken; #673's worker sat idle 2 h. → Workers wait on builds with a background command that re-invokes them, or send_later, never by ending the turn; the orchestrator checks idle workers' last event each check-in.
  - A worker pushed a commit it had already seen fail to compile. → Never push a commit with a known compile error; build locally first (the cloud recipe works since #678).
  - Nested scopes that carry context (ScopedAssetRefs) must inherit the enclosing scope's state when they don't set their own (#687: the packager's database was silently replaced by the process default). Test the composition, not each scope alone.
  - "Every field that names an asset" needs a table-driven test and a grep; the review still found two fields (biome `gltf_path`, `sim_world.map`) the first pass missed. For RTS, map files are assets.
  - `DISABLED_` timing tests count as disabled tests under the owner's rule. Measurement harnesses stay local or go through `profile.capture`.
- **Orchestrator lessons** (2026-12-07):
  - A message sent to a worker in the middle of a turn waits for that turn to end, and a long turn can bury it (#690's fixes sat unread). → Send follow-ups to a busy worker with `priority: "next"`.
  - Recursive document formats on untrusted input need a total work budget, not only a depth limit: #692's prefab resolver passed depth checks while a 100-wide, depth-7 nest of prefabs blew up exponentially. → Memoise per call and charge every load and copied node to one budget; test both a wide-and-deep bomb and a copy-then-remove fan-out.
  - The watchdog once reported 40 long-open issues as "opened" (an empty or short issue page read as a reset baseline). → Check a burst of watchdog events against GitHub before acting on any of them.
  - #311 was closed by hand before its fix (#680) merged. → Leave issues open until the fixing PR merges; put "Fixes #N" in that PR's body so the merge closes them.
  - Freshness hits on docs-only files (ROADMAP, docs/*) still get a master merge and a fresh run until the owner relaxes the rule.
- **Orchestrator lessons** (2026-12-08):
  - An idle worker refused a new task sent by `send_message`: it treats a peer message as information, not an assignment, so it would not branch, push or open a PR on that basis. → Start a new session with the task as its initial prompt; use messages only for follow-ups to that same task.
  - A new worker pushed its first commit 8 minutes in, while its cloud vcpkg build was still running, and CI failed to compile on every OS. → Worker briefs say "set up and finish the local build before the first push"; a draft PR can be opened from an empty or docs-only commit if visibility is needed earlier.
  - `watchdog.py --quiet-pr` silences only a PR's pushes, not its check failures; expect one event per failing job for a quiet PR.
- **Worker lessons** (#694, 2026-12-08):
  - Capture rows that show logs need pinned inputs: the Console shows the live ring with timestamps, so the `log` hook seeds fixed, generic lines and filters the Console to them.
  - Several rows share one fixture scene (`tests/fixtures/editor-capture/panels_scene.json`), and one row per dock state keeps CI cost near 20 s per row.
  - `screenshot_shards.py` only requires committed shards within 10 %; placing new rows by hand on the lightest shards avoids the reshuffle of 39 unrelated row files that `apply` would produce.
  - Hooks that set editor state take plain references (`CaptureTargets`), so their test needs no ImGui context.
