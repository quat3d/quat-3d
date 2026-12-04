#!/usr/bin/env python3
"""Look targets (ROADMAP S10, #321): checks every CI capture against
tests/looks/<scene>.json and blesses new targets from a published run.

  look_targets.py check --images DIR [--results RESULTS.TSV] [--report MD]
                        [--tsv TSV] [--summary TSV] [--refs DIR | --refs-rev REV]
                        [--scenes S...]
  look_targets.py bless --run runs/<key>/<sha> [--images DIR | --rev REV]
                        [--scenes S...] [--new]
  look_targets.py refs                      reference paths CI fetches
  look_targets.py store --tree DIR --run-dir runs/<key>/<sha> [--images DIR]

check measures each scene's PNG (CI's published capture) against its target:
global bands, regions, relations and the FLIP budget against the blessed
reference. With --results it rewrites the ci-screenshots.sh results table:
an "ok" row whose look fails becomes "bad look: <check>", which the capture
checks then fail; it exits 0 when it could check (failures live in the
table) and 2 on an error. Without --results it exits 1 on any failure.
References are read from --refs (a directory laid out like the
ci-screenshots branch) or --refs-rev (a git revision of it), as
looks/<scene>-<sha16>.png (the publish job's store) or the run's own
<run>/<scene>.png, and must match the target's sha256.

bless rewrites each scene's target from a published run: every band's
`value` and every region colour become the run's measurements and the
reference points at the run; `min` / `max` invariants, tolerances, regions
and relations stay as written, and a run that breaks an invariant is refused.
--new seeds a target for a scene that has none. See tests/looks/README.md
and docs/DEVELOPMENT.md ("Look targets").

store (publish job) copies each blessed reference that ci-screenshots does
not hold yet into its looks/ folder, which run retention never prunes.

Exit 0 = passed, 1 = a look failed, 2 = bad arguments, targets or images.
"""

import argparse
import hashlib
import io
import json
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import look_target_schema as schema  # noqa: E402
import renderer_id  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_TARGETS = ROOT / "tests" / "looks"
# Targets are per renderer (review of #407, C4): a reference and its bands
# hold for the renderer they were blessed from. lavapipe's live in the
# target directory itself, every other renderer's in <targets>/<renderer>/
# (renderer_id.py: nvidia-l4, ...). A run is checked only against its own
# renderer's targets, named by its renderer.txt, never by a setting.


def renderer_dir(targets, renderer):
    """The target directory of `renderer` (None or "" means lavapipe)."""
    if renderer in (None, "", renderer_id.LAVAPIPE):
        return Path(targets)
    if not renderer_id.ID_RE.match(renderer) or renderer in (renderer_id.UNKNOWN,
                                                              renderer_id.MIXED):
        raise ValueError(f"no look targets for renderer {renderer!r}")
    return Path(targets) / renderer


def renderer_dirs(targets):
    """Every renderer's target directory: lavapipe's, then each subdirectory."""
    base = Path(targets)
    subs = sorted(p for p in base.iterdir() if p.is_dir() and renderer_id.ID_RE.match(p.name)) \
        if base.is_dir() else []
    return [base, *subs]

# Seeded bands (bless --new): tolerance around the measured value, per
# metric, as (relative share, absolute floor). Run-to-run noise on lavapipe
# (two master runs, and PR vs master shard layouts, #319) moves no global
# statistic by more than 0.1 level or 0.001 share, so these are set by what a
# visible drift is, not by noise: 5 % mean luma is the seasons' #211 guard.
SEED_TOL = {
    "mean_luma": (0.05, 1.5),
    "median_luma": (0.05, 1.5),
    "p5_luma": (0.05, 4.0),
    "p95_luma": (0.05, 4.0),
    "clipped": (0.25, 0.01),
    "crushed": (0.25, 0.01),
    "contrast": (0.10, 0.01),
    "chroma": (0.10, 1.5),
    "noise": (0.25, 0.5),
}
# FLIP budget of a seeded reference: noise is <= 0.005 mean / 0.03 p99
# (#319's layout gap included), while every look change merged so far moved
# the mean >= 0.09 (clouds v2) and a deliberate haze tweak 0.017.
SEED_FLIP = {"flip_mean": 0.03, "flip_p99": 0.25}


def _round(x):
    return round(x, 4) if abs(x) < 10 else round(x, 2)


def _round_tol(x):
    """A tolerance to three significant digits."""
    return float(f"{x:.3g}")


def _sha256(data):
    return hashlib.sha256(data).hexdigest()


def _git_show(rev, path):
    try:
        out = subprocess.run(["git", "-C", str(ROOT), "show", f"{rev}:{path}"],
                             capture_output=True, check=False)
    except OSError:
        return None
    return out.stdout if out.returncode == 0 else None


def read_reference(target, refs_dir=None, refs_rev=None):
    """(bytes, None) of the target's reference PNG, or (None, reason)."""
    ref = target.reference
    paths = [schema.store_path(target.scene, ref.sha256), f"{ref.run}/{target.scene}.png"]
    for path in paths:
        data = None
        if refs_dir is not None:
            p = Path(refs_dir) / path
            data = p.read_bytes() if p.is_file() else None
        elif refs_rev is not None:
            data = _git_show(refs_rev, path)
        if data is None:
            continue
        if _sha256(data) != ref.sha256:
            return None, f"reference {path} does not match the target's sha256"
        return data, None
    where = refs_dir or refs_rev or "nowhere (no --refs / --refs-rev)"
    return None, f"reference not found in {where} ({' or '.join(paths)})"


def read_results(path):
    rows = []
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\n")
            if line:
                rows.append(line.split("\t"))
    return rows


def target_path(targets, scene):
    return Path(targets) / f"{scene}.json"


def check_scene(scene, png, targets, refs_dir, refs_rev):
    """('pass'|'fail'|'none', checks, error) for one capture."""
    import look_metrics as lm
    path = target_path(targets, scene)
    if not path.is_file():
        return "none", [], None
    try:
        target, _ = schema.load(path)
    except schema.TargetError as e:
        return "fail", [], f"bad target: {e}"
    try:
        rgb = lm.load_png(png)
    except (OSError, ValueError) as e:
        return "fail", [], f"unreadable capture: {e}"
    reference = None
    if target.reference is not None:
        data, reason = read_reference(target, refs_dir, refs_rev)
        if data is None:
            return "fail", [], reason
        reference = lm.load_png(io.BytesIO(data))
        if reference.shape != rgb.shape:
            return "fail", [], (f"capture is {rgb.shape[1]}x{rgb.shape[0]}, reference "
                                f"{reference.shape[1]}x{reference.shape[0]}")
    checks = lm.evaluate(target, lm.Frame(rgb, reference))
    return ("pass" if all(c.ok for c in checks) else "fail"), checks, None


def run_check(args):
    import look_metrics as lm
    images = Path(args.images)
    renderer = args.renderer
    if renderer is None and (images / "renderer.txt").is_file():
        renderer = (images / "renderer.txt").read_text(encoding="utf-8").strip()
    try:
        targets = renderer_dir(args.targets, renderer)
    except ValueError as e:
        targets = None
        refused = f"{e}: the run's renderer could not be determined (renderer.txt)"
    rows = read_results(args.results) if args.results else None
    if rows is not None:
        scenes = [r[0] for r in rows if len(r) >= 2]
        status = {r[0]: r[1] for r in rows if len(r) >= 2}
    else:
        scenes = sorted(p.stem for p in images.glob("*.png"))
        status = {}
    if args.scenes:
        scenes = [s for s in scenes if s in args.scenes]
    outcomes = {}
    for scene in scenes:
        png = images / f"{scene}.png"
        if status.get(scene, "ok") != "ok":
            outcomes[scene] = ("skipped", [], f"not checked: {status[scene]}")
            continue
        if targets is None:
            outcomes[scene] = ("fail", [], refused)
            continue
        if not png.is_file():
            if (targets / f"{scene}.json").is_file():
                outcomes[scene] = ("skipped", [], "no image")
            continue
        outcomes[scene] = check_scene(scene, png, targets, args.refs, args.refs_rev)
    stale = sorted(p.stem for p in targets.glob("*.json")
                   if rows is not None and p.stem not in status) if targets is not None else []
    failed = [s for s, (r, _, _) in outcomes.items() if r == "fail"]
    for scene in failed:
        print(f"look_targets: {scene}: {first_failure(outcomes[scene])}", file=sys.stderr)
    for scene, (result, _, _) in outcomes.items():
        if result == "none":
            where = targets.relative_to(ROOT) if targets.is_relative_to(ROOT) else targets
            print(f"look_targets: {scene}: no look target ({where}/{scene}.json); "
                  "bless one from this run", file=sys.stderr)
    for scene in stale:
        print(f"look_targets: {scene}: target for a scene this run has no row for", file=sys.stderr)
    if args.report:
        Path(args.report).write_text(render_report(outcomes, stale, lm, renderer),
                                     encoding="utf-8")
    if args.summary:
        with open(args.summary, "w", encoding="utf-8") as f:
            for scene, (result, checks, _) in outcomes.items():
                flip = next((c.value for c in checks if c.name == "reference.flip_mean"), None)
                f.write(f"{scene}\t{result}\t{sum(c.ok for c in checks)}/{len(checks)}\t"
                        f"{'-' if flip is None else f'{flip:.4f}'}\n")
    if args.tsv:
        with open(args.tsv, "w", encoding="utf-8") as f:
            for scene, (_, checks, _) in outcomes.items():
                for c in checks:
                    f.write(f"{scene}\t{c.name}\t{c.value:.6g}\t{c.lo:.6g}\t{c.hi:.6g}\t"
                            f"{'ok' if c.ok else 'FAIL'}\n")
    if rows is not None:
        with open(args.results, "w", encoding="utf-8") as f:
            for r in rows:
                if len(r) >= 2 and r[0] in failed:
                    r = [r[0], "bad look: " + first_failure(outcomes[r[0]])] + r[2:]
                f.write("\t".join(r) + "\n")
        return 0
    return 1 if failed else 0


def first_failure(outcome):
    _, checks, error = outcome
    if error:
        return error
    bad = [c for c in checks if not c.ok]
    more = f" (+{len(bad) - 1} more)" if len(bad) > 1 else ""
    return bad[0].describe() + more


def render_report(outcomes, stale, lm, renderer=None):
    where = ("tests/looks/<scene>.json" if renderer in (None, "", renderer_id.LAVAPIPE)
             else f"tests/looks/{renderer}/<scene>.json")
    out = ["### Look targets", "",
           f"Renderer `{renderer or renderer_id.LAVAPIPE}`: each capture against `{where}` "
           "(`scripts/look_targets.py`; bless: docs/DEVELOPMENT.md, \"Look targets\").", "",
           "| Scene | Look | Checks | FLIP mean | Failed |", "|---|---|---|---|---|"]
    details = []
    for scene, (result, checks, error) in outcomes.items():
        mark = {"pass": "pass", "fail": "**FAIL**", "none": "no target",
                "skipped": "not checked"}[result]
        passed = sum(c.ok for c in checks)
        flip = next((c.value for c in checks if c.name == "reference.flip_mean"), None)
        flip_txt = lm._fmt(flip) if flip is not None else "-"
        failed = error or "; ".join(c.describe() for c in checks if not c.ok) or "-"
        out.append(f"| `{scene}` | {mark} | {passed}/{len(checks)} | {flip_txt} | "
                   f"{failed.replace('|', '/')} |")
        if checks:
            details += [f"<details><summary><code>{scene}</code>: {passed}/{len(checks)}"
                        "</summary>", "", "| Check | Measured | Band | |", "|---|---|---|---|"]
            details += [f"| `{c.name}` | {lm._fmt(c.value)} | {lm._fmt_band(c.lo, c.hi)} | "
                        f"{'ok' if c.ok else '**FAIL**'} |" for c in checks]
            details += ["", "</details>", ""]
    for scene in stale:
        out.append(f"| `{scene}` | stale target | - | - | no row in this run |")
    return "\n".join(out + [""] + details) + "\n"


# ---- bless -----------------------------------------------------------------

def seed_doc(scene, frame, lm):
    """A new target: every seeded global band around the measured value, and
    the default FLIP budget."""
    glob = {}
    for name, (rel, floor) in SEED_TOL.items():
        v = lm.metric(frame, name)
        tol = max(rel * abs(v), floor)
        glob[name] = {"value": _round(v), "tol": _round_tol(tol)}
    return {"scene": scene,
            "reference": {"run": "", "sha256": "",
                          **{k: {"max": v} for k, v in SEED_FLIP.items()}},
            "global": glob}


def bless_doc(doc, frame, lm, run, sha):
    """Rewrites the measured parts of a target document in place."""
    def update(bands, rect):
        for name, band in bands.items():
            if isinstance(band, dict) and "value" in band and name not in schema.FLIP_METRICS:
                band["value"] = _round(lm.metric(frame, name, rect))
    if "reference" in doc:
        doc["reference"]["run"] = run
        doc["reference"]["sha256"] = sha
    update({k: v for k, v in doc.get("global", {}).items()}, None)
    for region in doc.get("regions", {}).values():
        rect = tuple(region["rect"])
        update({k: v for k, v in region.items() if k not in ("rect", "note", "colour", "hue")}, rect)
        if "colour" in region:
            region["colour"]["lab"] = [round(float(x), 2) for x in lm.mean_lab(frame, rect)]
    return doc


def run_bless(args):
    import look_metrics as lm
    if not schema.RUN_RE.match(args.run):
        print(f"look_targets: --run {args.run!r} is not runs/<key>/<8-hex sha>", file=sys.stderr)
        return 2
    scenes = args.scenes
    if not scenes:
        if args.images:
            scenes = sorted(p.stem for p in Path(args.images).glob("*.png"))
        else:
            out = subprocess.run(["git", "-C", str(ROOT), "ls-tree", "--name-only",
                                  f"{args.rev}:{args.run}"], capture_output=True, text=True)
            scenes = sorted(Path(n).stem for n in out.stdout.split() if n.endswith(".png"))
    if not scenes:
        print(f"look_targets: no captures in {args.run}", file=sys.stderr)
        return 2
    # A target is blessed only from its own renderer's run: the run records
    # it (renderer.txt, ci-screenshots.sh). Runs from before that record
    # were all lavapipe's.
    if args.images:
        rec = Path(args.images) / "renderer.txt"
        recorded = rec.read_text(encoding="utf-8").strip() if rec.is_file() else None
    else:
        raw = _git_show(args.rev, f"{args.run}/renderer.txt")
        recorded = raw.decode("utf-8", "replace").strip() if raw is not None else None
    if (recorded or renderer_id.LAVAPIPE) != args.renderer:
        print(f"look_targets: {args.run} was rendered by {recorded or 'an unrecorded renderer'} "
              f"(renderer.txt), not {args.renderer}: bless it with --renderer {recorded}"
              if recorded else
              f"look_targets: {args.run} records no renderer (renderer.txt): only lavapipe "
              f"targets can be blessed from it, not {args.renderer}", file=sys.stderr)
        return 2
    try:
        targets = renderer_dir(args.targets, args.renderer)
    except ValueError as e:
        print(f"look_targets: {e}", file=sys.stderr)
        return 2
    status = 0
    for scene in scenes:
        if args.images:
            p = Path(args.images) / f"{scene}.png"
            data = p.read_bytes() if p.is_file() else None
        else:
            data = _git_show(args.rev, f"{args.run}/{scene}.png")
        if data is None:
            print(f"look_targets: {scene}: no capture in {args.run}", file=sys.stderr)
            status = 2
            continue
        rgb = lm.load_png(io.BytesIO(data))
        frame = lm.Frame(rgb, rgb)
        path = target_path(targets, scene)
        # Another renderer's first target starts from lavapipe's: its regions,
        # relations, FLIP budgets and hand-set invariants (min / max) carry
        # over, and the bless below rewrites every measured value.
        base = target_path(args.targets, scene)
        try:
            doc = schema.load(path)[1] if path.is_file() else (
                schema.load(base)[1] if targets != Path(args.targets) and base.is_file()
                else None)
        except schema.TargetError as e:
            print(f"look_targets: {e}", file=sys.stderr)
            status = 2
            continue
        if doc is None:
            if not args.new:
                print(f"look_targets: {scene}: no target; pass --new to seed one", file=sys.stderr)
                status = 2
                continue
            doc = seed_doc(scene, frame, lm)
        bless_doc(doc, frame, lm, args.run, _sha256(data))
        target = schema.parse_target(scene, doc)
        bad = [c for c in lm.evaluate(target, frame) if not c.ok]
        if bad:
            print(f"look_targets: {scene}: {args.run} breaks the target's invariants: "
                  + "; ".join(c.describe() for c in bad), file=sys.stderr)
            status = 2
            continue
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(dumps(doc) + "\n", encoding="utf-8")
        print(f"blessed {scene} from {args.run}")
    return status


def dumps(value, indent=0):
    """JSON with one band, rect or colour per line (reviewable diffs)."""
    flat = json.dumps(value, ensure_ascii=False)
    if not isinstance(value, (dict, list)) or (len(flat) + indent <= 96 and not _deep(value)):
        return flat
    pad, inner = " " * indent, " " * (indent + 2)
    if isinstance(value, list):
        items = [inner + dumps(v, indent + 2) for v in value]
        return "[\n" + ",\n".join(items) + "\n" + pad + "]"
    items = [f"{inner}{json.dumps(k)}: {dumps(v, indent + 2)}" for k, v in value.items()]
    return "{\n" + ",\n".join(items) + "\n" + pad + "}"


def _deep(value):
    """True for a container holding a container that itself holds one: kept
    multi-line however short."""
    children = value.values() if isinstance(value, dict) else value
    return any(isinstance(c, (dict, list)) and any(isinstance(g, (dict, list)) for g in
               (c.values() if isinstance(c, dict) else c)) for c in children)


# ---- refs / store ----------------------------------------------------------

def load_all(targets):
    out = []
    for path in sorted(Path(targets).glob("*.json")):
        try:
            out.append(schema.load(path)[0])
        except schema.TargetError as e:
            print(f"look_targets: {e}", file=sys.stderr)
    return out


def run_refs(args):
    try:
        dirs = renderer_dirs(args.targets) if args.renderer is None else \
            [renderer_dir(args.targets, args.renderer)]
    except ValueError as e:  # `check` fails every scene for it
        print(f"look_targets: {e}: no references to fetch", file=sys.stderr)
        return 0
    for t in (t for d in dirs for t in load_all(d)):
        if t.reference is not None:
            print(f"{schema.store_path(t.scene, t.reference.sha256)}\t{t.reference.run}/{t.scene}.png")
    return 0


def run_store(args):
    tree = Path(args.tree)
    for t in (t for d in renderer_dirs(args.targets) for t in load_all(d)):
        if t.reference is None:
            continue
        dest = tree / schema.store_path(t.scene, t.reference.sha256)
        if dest.is_file():
            continue
        candidates = [tree / t.reference.run / f"{t.scene}.png"]
        if args.images and t.reference.run == args.run_dir:
            candidates.insert(0, Path(args.images) / f"{t.scene}.png")
        for c in candidates:
            if c.is_file() and _sha256(c.read_bytes()) == t.reference.sha256:
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(c.read_bytes())
                print(f"stored the {t.scene} reference as {schema.store_path(t.scene, t.reference.sha256)}")
                break
        else:
            print(f"look_targets: {t.scene}: reference {t.reference.run}/{t.scene}.png not found "
                  "or changed; not stored", file=sys.stderr)
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--targets", default=str(DEFAULT_TARGETS), help="target directory")
    sub = parser.add_subparsers(dest="command", required=True)
    c = sub.add_parser("check", help="check captures against their targets")
    c.add_argument("--images", required=True, help="directory of <scene>.png captures")
    c.add_argument("--results", help="ci-screenshots.sh results.tsv to rewrite")
    c.add_argument("--report", help="write a Markdown report here")
    c.add_argument("--tsv", help="write every measurement here (scene, check, value, lo, hi, ok)")
    c.add_argument("--summary", help="write one line per scene (scene, result, passed/total, FLIP)")
    refs = c.add_mutually_exclusive_group()
    refs.add_argument("--refs", help="directory laid out like the ci-screenshots branch")
    refs.add_argument("--refs-rev", help="git revision of the ci-screenshots branch")
    c.add_argument("--scenes", nargs="*", help="only these scenes")
    c.add_argument("--renderer", help="the run's renderer (default: --images/renderer.txt, "
                   "else lavapipe): its targets are checked")
    b = sub.add_parser("bless", help="rewrite targets from a published run")
    b.add_argument("--run", required=True, help="runs/<pr-N or branch>/<8-hex sha>")
    src = b.add_mutually_exclusive_group()
    src.add_argument("--images", help="the run's PNGs, already extracted")
    src.add_argument("--rev", default="origin/ci-screenshots", help="git revision holding the run")
    b.add_argument("--scenes", nargs="*", help="only these scenes")
    b.add_argument("--new", action="store_true", help="seed targets for scenes without one")
    b.add_argument("--renderer", default=renderer_id.LAVAPIPE,
                   help="whose targets to write (default lavapipe); must be the run's own "
                   "(its renderer.txt)")
    r = sub.add_parser("refs", help="print the reference paths CI fetches")
    r.add_argument("--renderer", help="only this renderer's (default: every renderer's)")
    s = sub.add_parser("store", help="copy blessed references into a ci-screenshots tree")
    s.add_argument("--tree", required=True, help="ci-screenshots worktree")
    s.add_argument("--run-dir", required=True, help="this run's runs/<key>/<sha>")
    s.add_argument("--images", help="this run's PNGs")
    args = parser.parse_args(argv)
    bad = [n for n in (getattr(args, "scenes", None) or []) if not schema.NAME_RE.match(n)]
    if bad:
        print(f"look_targets: --scenes: {bad[0]!r} is not a scene name", file=sys.stderr)
        return 2
    if not Path(args.targets).is_dir() and args.command != "bless":
        print(f"look_targets: no target directory {args.targets}", file=sys.stderr)
        return 2
    try:
        return {"check": run_check, "bless": run_bless, "refs": run_refs,
                "store": run_store}[args.command](args)
    except OSError as e:
        print(f"look_targets: {e}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
