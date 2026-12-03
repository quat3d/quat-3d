# Third-party notices

quat-3d is licensed under the MIT License (see `LICENSE`). It is built on the
third-party software listed below, each under its own licence.

In the release archives, this file is followed by the full licence text of
every component. The release packaging (`scripts/third-party-notices.sh`)
appends the texts from the build. vcpkg installs each port's licence as
`share/<port>/copyright`, FetchContent leaves each source tree in place, and
Cargo keeps each crate's source in its registry. In the repository, this
file is the summary. Two scripts check it in CI:
`scripts/check-third-party-notices.py` checks that every vcpkg dependency,
FetchContent package and bundled font has a row here, and
`scripts/rust-notices.py check` checks that every crate in quat-mcp's
`Cargo.lock` declares an accepted licence.

Licences are SPDX identifiers. The ones for vcpkg ports come from the port
metadata at the manifest's `builtin-baseline`.

## Libraries (vcpkg, `vcpkg.json`)

| ID | Component | Licence | Upstream | In the archives |
|---|---|---|---|---|
| `sdl3` | SDL 3 | Zlib AND MIT AND Apache-2.0 | https://www.libsdl.org | linked |
| `vulkan-memory-allocator` | Vulkan Memory Allocator | MIT | https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator | linked |
| `nlohmann-json` | JSON for Modern C++ | MIT | https://github.com/nlohmann/json | linked |
| `glm` | OpenGL Mathematics | MIT | https://github.com/g-truc/glm | linked |
| `fastgltf` | fastgltf | MIT | https://github.com/spnda/fastgltf | linked |
| `simdjson` | simdjson (fastgltf's JSON parser; glTF `extras`) | Apache-2.0 | https://github.com/simdjson/simdjson | linked |
| `ktx` | KTX-Software (libktx, with the Basis Universal transcoder) | Apache-2.0, with component licences in its `LICENSES/` | https://github.com/KhronosGroup/KTX-Software | linked (the overlay port builds it without the non-open-source ETC decoder) |
| `meshoptimizer` | meshoptimizer | MIT | https://github.com/zeux/meshoptimizer | linked |
| `earcut-hpp` | earcut.hpp | ISC | https://github.com/mapbox/earcut.hpp | linked (header-only) |
| `stb` | stb single-file libraries | MIT OR CC-PDDC | https://github.com/nothings/stb | linked |
| `entt` | EnTT | MIT | https://github.com/skypjack/entt | linked |
| `joltphysics` | Jolt Physics | MIT | https://github.com/jrouwe/JoltPhysics | linked |
| `imgui` | Dear ImGui (docking), plus its SDL3 backend vendored in `src/editor/vendor/` | MIT | https://github.com/ocornut/imgui | linked |
| `imguizmo` | ImGuizmo | MIT | https://github.com/CedricGuillemet/ImGuizmo | linked |
| `imgui-node-editor` | imgui-node-editor | MIT | https://github.com/thedmd/imgui-node-editor | linked |
| `recastnavigation` | Recast & Detour | Zlib | https://github.com/recastnavigation/recastnavigation | linked |
| `gamenetworkingsockets` | GameNetworkingSockets | BSD-3-Clause | https://github.com/ValveSoftware/GameNetworkingSockets | linked |
| `openssl` | OpenSSL | Apache-2.0 | https://www.openssl.org | linked |
| `miniaudio` | miniaudio | Unlicense OR MIT-0 | https://github.com/mackron/miniaudio | linked |
| `lua` | Lua 5.4 | MIT | https://www.lua.org | linked |
| `sol2` | sol2 | MIT | https://github.com/ThePhD/sol2 | linked |
| `gtest` | GoogleTest | BSD-3-Clause | https://github.com/google/googletest | no: tests only |

These ports pull in further libraries, whose licence texts are also appended
in the archives. They include `protobuf` (BSD-3-Clause), `abseil`
(Apache-2.0) and `utf8-range` (MIT) for GameNetworkingSockets, and `zstd`
(BSD-3-Clause OR GPL-2.0-only, used under BSD-3-Clause) for KTX-Software.

## Libraries fetched at configure time (CMake FetchContent)

| ID | Component | Licence | Upstream | In the archives |
|---|---|---|---|---|
| `acl` | Animation Compression Library v2.1.0 | MIT | https://github.com/nfrechette/acl | linked (header-only) |
| `rtm` | Realtime Math v2.2.0 | MIT | https://github.com/nfrechette/rtm | linked (header-only) |

## Code ported into quat-3d

| ID | Component | Licence | Upstream | In the archives |
|---|---|---|---|---|
| `xegtao` | XeGTAO: `assets/shaders/gtao.slang` and `gtao_denoise.slang` are Slang ports of it | MIT | https://github.com/GameTechDev/XeGTAO | shader sources and compiled SPIR-V |
| `mikktspace` | MikkTSpace, vendored in `src/geometry/vendor/mikktspace/` (altered: deterministic `cos` / `acos`, marked in the source) | Zlib | https://github.com/mmikk/MikkTSpace | linked |
| `ufbx` | ufbx 0.23.1, vendored in `src/cook/vendor/ufbx/` (unaltered; compiled as C++), the FBX reader of `quat-cook --fbx` | MIT (or Unlicense, at the user's choice) | https://github.com/ufbx/ufbx | linked into `quat-cook` |
| `clipper2` | Clipper2 2.0.1, vendored in `src/geometry/vendor/clipper2/` (altered: deterministic `acos` / `sin` / `cos` / `atan2` in `clipper.offset.cpp`, marked in the source) | BSL-1.0 | https://github.com/AngusJohnson/Clipper2 | linked |

## Fonts and icons (`assets/fonts/`)

| ID | Component | Licence | Upstream | In the archives |
|---|---|---|---|---|
| `inter` | Inter | OFL-1.1 | https://github.com/rsms/inter | `assets/fonts/inter/` |
| `jetbrains-mono` | JetBrains Mono | OFL-1.1 | https://github.com/JetBrains/JetBrainsMono | `assets/fonts/jetbrains-mono/` |
| `lucide` | Lucide icons | ISC | https://lucide.dev | `assets/fonts/lucide/` |

## Terrain texture sets (`assets/terrain/sets/`)

The built-in terrain layer sets (`assets/terrain/layers.json`) are CC0
textures from Poly Haven. `scripts/fetch-polyhaven.py` cooks them with
`quat-cook --terrain-layer` into `assets/terrain/sets/<set>/`. Each set ships
with a `LICENSE.md` that names its source asset and authors. The engine's
archives and SDK carry every set, and a game package built by `quat-pack`
carries the sets its scenes use. Textures a game imports itself (project
texture sets, #295) ship with their own `LICENSE.md` and `provenance.json`.

| ID | Component | Licence | Upstream | In the archives |
|---|---|---|---|---|
| `polyhaven-terrain-sets` | Poly Haven textures `leafy_grass`, `dirt`, `rocks_ground_02`, `rock_face_03`, `forrest_ground_01`, `sand_01`, `snow_02` | CC0-1.0 | https://polyhaven.com | `assets/terrain/sets/<set>/` (cooked KTX2 + `LICENSE.md`) |

## Platform runtimes shipped with the game

| ID | Component | Licence | Upstream | In the archives |
|---|---|---|---|---|
| `libcxx` | LLVM libc++ / libc++abi / libunwind | Apache-2.0 WITH LLVM-exception | https://libcxx.llvm.org | Linux: `lib/` |
| `msvc-runtime` | Microsoft Visual C++ runtime DLLs | Microsoft Visual Studio redistributable terms | https://learn.microsoft.com/cpp/windows/redistributing-visual-cpp-files | Windows: next to `game.exe` |
| `moltenvk` | MoltenVK | Apache-2.0 | https://github.com/KhronosGroup/MoltenVK | macOS: `quat-3d.app/Contents/Frameworks/` |
| `vulkan-loader` | Khronos Vulkan loader | Apache-2.0 | https://github.com/KhronosGroup/Vulkan-Loader | macOS: `quat-3d.app/Contents/Frameworks/` |

On Linux and Windows, the Vulkan loader and driver come from the system.

## quat-mcp (Rust)

`quat-mcp`, the MCP server that ships with the game, is MIT-licensed like
the rest of quat-3d. The archive's copy of this file lists every Rust crate
compiled into it, with its version and licence, followed by the crate's own
licence files. The list is generated from `Cargo.lock` with `cargo metadata`
(`scripts/rust-notices.py`). Most crates are MIT and/or Apache-2.0. A few
are MPL-2.0: `option-ext`, and `cssparser`, `dtoa-short` and `selectors`,
which `asset_import`'s HTML parser (`scraper`) uses. They are used
unmodified, and their source is on crates.io. `selectors` ships no licence
file of its own, so the archive carries the MPL-2.0 reference text from
spdx.org (`packaging/licenses/spdx/MPL-2.0.txt`) for it.

## Not in the archives

- **Look-target CI packages** (`scripts/requirements-looks.txt`, ROADMAP S10)
  are installed into a CI-only virtual environment and never shipped:
  flip-evaluator (NVIDIA FLIP, BSD-3-Clause; its wheel bundles tinyexr,
  BSD-3-Clause, and stb_image, MIT), NumPy, SciPy and scikit-image
  (BSD-3-Clause), Pillow (MIT-CMU), networkx, imageio, tifffile and
  lazy-loader (BSD-2/3-Clause) and packaging (Apache-2.0 / BSD-2-Clause).
- **Poly Haven models** that `asset_fetch` downloads are CC0. Each is saved
  with a `LICENSE.md` in the gitignored `assets/meshes/polyhaven/<id>/`.
- **Terrain layer texture sources**: the full-resolution Poly Haven maps
  that the terrain texture sets above are cooked from. `scripts/fetch-polyhaven.py`
  downloads them into the gitignored `assets/textures/polyhaven/<id>/`.
