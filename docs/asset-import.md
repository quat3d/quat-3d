# Importing assets: FBX and bought packs

`asset_import` (quat-mcp, #293) brings models, textures, HDRIs and sounds into
a project. [`tools/quat-mcp/README.md`](../tools/quat-mcp/README.md) ("Importing assets")
lists the sources and their keys. This page covers two additions from #338:

- **FBX models.** Packs are converted to the engine's glTF on import.
- **Commercial licences.** You can declare the licence of a pack you bought, so
  the game can use it while its files are never redistributed.

The realistic packs the RTS track wants (Fab, CGTrader, Superhive,
ArtStation) mostly ship as FBX under store licences, so both additions are
needed together.

## FBX import

The engine loads only glTF. Every FBX file is converted into a `.glb` beside
it by `quat-cook --fbx`, the engine's converter. It is built on
[ufbx](https://github.com/ufbx/ufbx), vendored in `src/cook/vendor/ufbx`, MIT.
The GLB then goes through the same checks as any imported glTF: the runtime's
validating parser inside `quat-cook`, and quat-mcp's glTF bounds check. That
keeps a single runtime model path, and the converter is tested in C++
(`tests/cook/fbx_*_test.cpp`).

Run it directly to convert or inspect a file:

```sh
quat-cook --fbx Soldier.fbx Soldier.glb [--report report.json] [--texture-root <dir>]
quat-cook --fbx-inspect Soldier.fbx      # prints the report, writes nothing
```

The report (JSON) lists the file's meshes, skins, clips and materials. It also
gives every change or approximation as a one-line note. `asset_import` returns
these per file in its preview and in its import report.

### What is converted

| FBX | glTF |
|---|---|
| Units and axes | Metres, right-handed +Y up. Centimetre and Z-up files (3ds Max, Unreal exports) are scaled and rotated by ufbx, and the report notes it. Geometric transforms and pivots are folded into the geometry. Non-standard scale inheritance is compensated. |
| Meshes | Triangulated (concave polygons included) and split into one primitive per material. Identical corners are welded. Normals are generated when the file has none. Every UV set becomes `TEXCOORD_n`, up to 8, with V flipped to glTF's top-left origin. The engine reads `TEXCOORD_0`. Tangents are kept when the file has them; otherwise the engine computes them. |
| Skins | One glTF skin per skin deformer. Inverse bind matrices are the clusters' geometry-to-bone (bind) matrices. More than 4 influences per vertex are cut to the strongest 4 and renormalised (reported). Vertices with no weight are bound to the first bone (reported). |
| Animation stacks | One glTF animation each. Clips are baked by ufbx into linear translation / quaternion rotation / scale keys in each node's local space: Euler curves, pivots, pre/post rotations and layers are all evaluated. Keys are resampled at 30 Hz where needed and reduced where a linear fit reproduces them. Animation-only files (a skeleton and clips, no mesh) convert. |
| Cameras, lights, blend shapes | Not converted (reported). |

### Materials

ufbx reads each shading model into one set of PBR maps. The converter turns
those into glTF metallic-roughness:

| Model | Conversion |
|---|---|
| Stingray PBS (Maya ShaderFX), 3ds Max Physical, 3ds Max PBR metal/rough, 3ds Max glTF, Arnold / OSL Standard Surface, OpenPBR | Direct: base colour (× weight), metalness, roughness, normal, emission, ambient occlusion, opacity, transmission. Roughness given as glossiness is inverted. Clear coat, sheen and subsurface are dropped (reported). |
| 3ds Max PBR spec/gloss | Glossiness becomes inverted roughness, metallic is set to 0, and the specular colour is dropped (approximated, reported). |
| Phong | Diffuse becomes base colour and metallic is 0. The specular exponent *n* becomes roughness through the Blinn-Phong / Beckmann correspondence α = √(2 / (n + 2)), with roughness = √α (Walter et al. 2007). Specular colour, shininess and reflection maps are dropped (approximated, reported). |
| Lambert, unknown | Diffuse becomes base colour, with roughness 1 and metallic 0 (approximated, reported). |

glTF packs some channels together, so the converter builds new PNGs:

- Separate metalness and roughness maps become one metallic-roughness texture (G = roughness, B = metalness, at the larger map's size).
- An opacity map that is not the base colour's own alpha is packed into the base colour's alpha.

Transparent materials are alpha-blended. For cut-out foliage, cook with
`--blend-to-mask`; the report suggests it.

### Textures

- **Embedded** textures are stored in the GLB.
- **External** textures are looked up first by the path the FBX gives relative
  to itself, then by file name anywhere under the texture root. The root is the
  import's folder, or the FBX file's folder for `quat-cook`. Absolute paths
  from the artist's machine are never followed, and nothing outside the root is
  read: a file is used only when its fully resolved path (symbolic links
  followed) is inside the resolved root, so a link below the root cannot lead
  out of it.
- **PNG / JPEG** are referenced by relative URI, so a texture shared by many
  models is stored once.
- **TGA, BMP and PSD** are decoded and stored in the GLB as PNG.
- **Other formats** (DDS, TIFF, EXR) are dropped and reported, with the advice
  to convert them to PNG.

### Untrusted files

An FBX file is untrusted input.

- **Size:** the file is capped at 1 GiB before it is read.
- **Format:** it must carry a binary or ASCII FBX header. The format is forced to FBX: an OBJ or DXF never reaches another parser.
- **Parser limits:** ufbx runs under one memory budget per file (2 GiB by default, split between its allocators, for loading and again for baking clips; `--max-memory <MiB>` changes it) and an allocation limit, with a node depth limit of 256 and external file loading off. Textures are capped in bytes and pixels.
- **Loader limits:** the result must fit the loader's caps on vertices, indices and animation keys.
- **Refusals:** errors name the cause. Examples: "the file is truncated", "not an FBX file", "deeper than 256 levels", "over the memory limit", or "has no meshes ... and no animations: nothing to convert". They also name the parser check that failed.
- **No partial output:** nothing is written unless the whole conversion succeeds and the GLB validates.
- **Fuzzing:** the tests truncate and corrupt files and check that the converter never crashes.

### In `asset_import`

- **Archives.** FBX files and their TGA / BMP / PSD textures now land. Previously FBX-only packs were refused.
- **Duplicates.** An FBX that is a copy of a glTF model in the same pack is not converted, and is listed under `other_models`. It is a copy when its path matches the glTF's once format folders are set aside: Kenney's `Models/FBX format/tree.fbx` and `Models/GLTF format/tree.glb` are one model, while `Props/Knight.fbx` and `Characters/Knight.glb` are two.
- **Preview.** A local file is read at preview: its FBX files are listed, and the first 8 of up to 128 MiB (256 MiB in all) are inspected under a 512 MiB parser budget (meshes, skins, clips, materials, notes). Larger files are only listed. Downloads are only examined at import.
- **Conversion** runs up to 3 files at a time, so a pack of large files cannot exhaust the machine's memory.
- **Import.** Each converted GLB is listed in `models`, with a per-file summary under `fbx`.
- **Converter.** The FBX source stays beside its GLB. quat-mcp finds `quat-cook` on `PATH`, next to itself (the engine SDK's `bin/`), or through `--quat-cook` / `QUAT_MCP_QUAT_COOK`. Without it, an import that needs conversion is refused and says so.

## Commercial licences

A pack the owner bought under a store licence can be used in their games. The
Fab Standard License explicitly allows any engine, and store "royalty free"
licences work the same way. What the owner may not do is share the files. Open
licences are still parsed as before. A store licence given as plain text
(`"Fab Standard License"`) is refused, with the way to declare it instead:

```json
{"path": "~/Downloads/ModernArmy.zip",
 "license": {"kind": "commercial", "name": "Fab Standard License", "proof": "order FAB-2026-0042"},
 "preview": true}
```

- **Only the owner declares it.** The declaration applies only to a local file, which is the pack the owner downloaded from the store. Store downloads need a login that quat-mcp never has. A model passes it only when the user said they bought the pack. The confirmation question, which the user answers, names the licence and the proof. It says the licence is declared by the buyer and not verified, and that the files are not redistributable.
- **Records.** `provenance.json` records `license: "LicenseRef-Commercial"`, `license_name`, `license_proof` and `redistributable: false`. `LICENSE.md` explains what that means. No line is written to `assets/CREDITS.md`; if the store licence asks for credit, add it yourself.
- **Never committed.** The import's folder gets a `.gitignore` (`*`), and the repository ignores every `*.fbx`. Each file's SHA-256 and size are appended to `assets/.restricted-hashes`, a small registry that *is* committed (hashes are not the files). `scripts/check-commercial-assets.py` (CTest `commercial_assets_guard`) fails when a tracked file:
  - lies in such an import's folder (where its `provenance.json` is present, as on the importer's machine);
  - matches a registry line, which also works in a fresh clone or CI, where the folder never exists, so `git add -f` of the files alone is caught;
  - is an FBX source.

  Outside a git work tree it checks every file, so it can be run on an unpacked SDK sample. Game and sample repositories should run it in their CI. A file committed together with a hand-edited registry that drops its line is not caught: the registry is a safeguard against mistakes, not against intent.
- **Packaging.** `quat-pack` never ships the folder's source files (FBX, the pack's TGA / PSD textures, `provenance.json`, `LICENSE.md`, readmes), even through a `content` root; it logs one warning per import. Its models ship only as `quat-cook`'s output (KTX2 textures, meshopt meshes); without `quat-cook`, packaging fails and names the model. Textures and audio the game uses directly (a PNG on a UI element, a WAV a script plays) ship byte for byte in that runtime format inside the package, which store licences allow for assets incorporated in a game. See [game-packaging.md](game-packaging.md).
