#!/usr/bin/env python3
"""Scratch (#455 wind-trees): builds an asset root for one wind variant.

    wind_variants.py ROOT --flutter F --branch B [--phase-scale K]

ROOT gets assets/ (symlinks, polyhaven GLBs copied and patched with the
quat_foliage twig extras at the given amplitudes) and cooked/ (a copy, with
every shader recompiled when --phase-scale is given: lib/foliage_wind.slang's
per-vertex leaf phase is multiplied by K, so one needle card moves nearly
rigidly). Run the game with QUAT_ASSET_ROOT=ROOT.
"""
import argparse, concurrent.futures as cf, json, os, pathlib, shutil, struct, subprocess

REPO = pathlib.Path(__file__).resolve().parents[2]
SLANGC = os.environ.get("QUAT_SLANGC", "slangc")


def patch_glb(src, dst, foliage):
    b = pathlib.Path(src).read_bytes()
    jlen = struct.unpack("<I", b[12:16])[0]
    j = json.loads(b[20:20 + jlen]); rest = b[20 + jlen:]
    for m in j["materials"]:
        if "twig" in m.get("name", ""):
            m["extras"] = {"quat_foliage": foliage}
    js = json.dumps(j, separators=(",", ":")).encode(); js += b" " * (-len(js) % 4)
    pathlib.Path(dst).write_bytes(b"glTF" + struct.pack("<II", 2, 20 + len(js) + len(rest))
                                  + struct.pack("<I4s", len(js), b"JSON") + js + rest)


def link_tree(src, dst):
    """Hard-link copy (the engine refuses symlinks leaving the project root)."""
    def link(a, b):
        try: os.link(a, b)
        except OSError: shutil.copy2(a, b)
    if src.is_dir(): shutil.copytree(src, dst, copy_function=link)
    else: link(src, dst)


def compile_shaders(root):
    sh = root / "assets" / "shaders"
    out = root / "cooked" / "shaders"
    lib = sh / "lib"
    def run(cmd):
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode: raise SystemExit(f"{' '.join(map(str, cmd))}\n{r.stderr}")
    with cf.ThreadPoolExecutor(4) as ex:
        list(ex.map(lambda s: run([SLANGC, "-I", lib, s, "-o", out / (s.stem + ".slang-module")]),
                    sorted(lib.glob("*.slang"))))
        spirv = ["-target", "spirv", "-emit-spirv-directly", "-fvk-use-entrypoint-name"]
        list(ex.map(lambda s: run([SLANGC, "-I", lib, s, *spirv, "-o", out / (s.stem + ".spv"),
                                   "-reflection-json", out / (s.stem + ".json")]),
                    sorted(sh.glob("*.slang"))))
        drv = out / "material_pass_gbuffer.slang-module"
        list(ex.map(lambda s: run([SLANGC, "-I", lib, "-I", out, s, drv, *spirv,
                                   "-o", out / "materials" / (s.stem + ".gbuffer.spv"),
                                   "-reflection-json", out / "materials" / (s.stem + ".gbuffer.json")]),
                    sorted((sh / "materials").glob("*.slang"))))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("root"); ap.add_argument("--flutter", type=float, required=True)
    ap.add_argument("--branch", type=float, required=True)
    ap.add_argument("--phase-scale", type=float)
    a = ap.parse_args()
    root = pathlib.Path(a.root).resolve()
    shutil.rmtree(root, ignore_errors=True)
    (root / "assets" / "meshes").mkdir(parents=True)
    for e in (REPO / "assets").iterdir():
        if e.name not in ("meshes", "shaders"): link_tree(e, root / "assets" / e.name)
    for e in (REPO / "assets" / "meshes").iterdir():
        if e.name != "polyhaven": link_tree(e, root / "assets" / "meshes" / e.name)
    foliage = {"transmission": 0.65, "scatter": 0.6, "wrap": 0.4, "flutter": a.flutter,
               "flutter_hz": 1.6, "wind": {"bend": 0.03, "branch": a.branch, "sway": 0.4,
                                          "frequency_hz": 0.35}}
    for glb in (REPO / "assets/meshes/polyhaven").glob("*/*.glb"):
        d = root / "assets/meshes/polyhaven" / glb.parent.name; d.mkdir(parents=True, exist_ok=True)
        patch_glb(glb, d / glb.name, foliage)
    shutil.copytree(REPO / "cooked", root / "cooked")  # real copy: slangc writes in place
    shutil.copytree(REPO / "assets/shaders", root / "assets/shaders")
    if a.phase_scale is not None:
        f = root / "assets/shaders/lib/foliage_wind.slang"
        s = f.read_text()
        old = "phase + dot(rel, FW_LEAF_PHASE);"
        assert old in s
        f.write_text(s.replace(old, f"phase + dot(rel, FW_LEAF_PHASE) * {a.phase_scale};"))
        compile_shaders(root)


main()
