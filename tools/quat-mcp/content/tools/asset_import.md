Import a model, texture set, HDRI or sound into the project from an asset site, a direct https link, or a local file. It works in two calls.

1. **Preview.** Pass the asset with `preview: true`. Nothing is downloaded or written, and the user is not asked anything. It returns `{plan, source, title, page_url, authors, license, license_url?, license_name?, license_proof?, redistributable, license_origin, attribution, dest, downloads, bytes?, fbx?, notes, exists, overwrite, expires_in}`. Tell the user the licence, authors, size and destination. For a local file with FBX models, `fbx` is `{files, listed, duplicates, inspected: [{file, meshes, triangles, skins, clips, materials, notes}], converter, notes?}`. Tell the user what the first files hold and the conversion notes.
2. **Import.** Call again with only `{"plan": <plan>}`. The user is asked to confirm, and the question names the licence and size. The files are then downloaded, unpacked, validated and moved into `dest` in one step. Returns `{source, title, dest, models, textures, audio, files, bytes, license, license_name?, redistributable, authors, fbx_converted?, fbx?, credits?, skipped?, other_models?, notes?}`. Spawn a model with `asset_spawn_model {"path": <one of models>}`.

Plans are single-use and expire after 15 minutes.

**What to pass in step 1.** One of:
- `url`: an asset page. Supported pages:
  - polyhaven.com/a/<id>
  - ambientcg.com/view?id=<id>
  - kenney.nl/assets/<name>
  - quaternius.com/packs/<pack>.html
  - poly.pizza/m/<id>
  - sketchfab.com/3d-models/<name>-<uid>
  - opengameart.org/content/<name>
- `url`: a direct https link to a `.glb`, `.gltf`, `.fbx`, `.zip`, `.png`, `.jpg`, `.ktx2`, `.hdr`, `.exr`, `.ogg` or `.wav`.
- `source` + `id`: the source's own id, as `asset_search` returns it.
- `path`: a local zip or file inside the project or the user's Downloads folder. itch.io packs (KayKit) must be downloaded in the browser first; then pass `path` and `source: "kaykit"`. Packs bought from a store (Fab, CGTrader, ...) are downloaded in the browser too, then passed as `path`.

**Licences.** Only licences that let a game ship the asset are imported: CC0-1.0, CC-BY-3.0/4.0, CC-BY-SA-3.0/4.0 and OGA-BY-3.0.
- Non-commercial, no-derivatives, personal-use, editorial, standard and unknown licences are refused.
- Direct URLs and local files need `license`. Pass it only when the user told you what it is; never guess. A local zip with `source` "kaykit", "kenney" or "quaternius" defaults to that creator's usual CC0, recorded as declared: nothing reads it from the file, so only use it when the user says the file is that creator's pack.
- An attribution licence adds a credit line to `assets/CREDITS.md`, which ships with the game.
- **A pack the user bought.** Store licences such as the Fab Standard License or a "royalty free" licence are refused as text. Declare them for a local file with `license: {"kind": "commercial", "name": "Fab Standard License", "proof": "<order id>"}`, and only when the user tells you they bought the pack under that licence. The user confirms the declaration in the question. Such an import is not redistributable: its folder gets a `.gitignore` and must never be committed (its files' hashes go into the committed `assets/.restricted-hashes`, which the repository check matches), no credit line is written, and in a packaged game its models and their textures ship cooked, loose images and audio the game uses directly ship in their runtime format, and source files never ship. Say so to the user.
- Every import writes `LICENSE.md` and `provenance.json` next to its files: source, authors, licence, and each file's SHA-256.

**Safety.** Every file is checked before anything lands, and a failure leaves nothing behind.
- glTF/GLB must be well formed, with every buffer, view and accessor in bounds, and may only reference files of the import.
- Images must decode and stay at most 16384 px per side.
- Archives may not contain absolute paths, `..`, symlinks, or more than the size and file caps.
- Only model, texture, audio and text files are kept.
- **FBX** files are converted to a `.glb` beside each one by the engine's `quat-cook`. The conversion covers metres and +Y up, skins with the 4 strongest influences, animation stacks as clips, and PBR materials, with Phong / Lambert approximated. Spawn the `.glb`. FBX copies of glTF models in the same pack are skipped. If `quat-cook` is not found, the import is refused and says how to fix it.
- OBJ files are listed in `other_models`; convert them to glTF to use them.

**Options.**
- `variant`: "1k" / "2k" / "4k" for Poly Haven and ambientCG, or an exact ambientCG download such as "2K-PNG"; "gltf" for Sketchfab's glTF zip instead of the GLB.
- `dest`: a folder under `assets/` (default `assets/imported/<source>/<id>`).
- `overwrite: true`: replace an earlier `asset_import` at `dest`. Any other existing folder is never replaced.

**Keys.** Poly Pizza and Sketchfab downloads need the user's key or token, set where quat-mcp starts (`QUAT_MCP_POLYPIZZA_KEY`, `QUAT_MCP_SKETCHFAB_TOKEN`). They are never tool arguments; the error says when one is missing.
