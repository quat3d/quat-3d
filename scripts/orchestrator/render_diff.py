"""Diff two ci-screenshots runs: python3 render_diff.py <repo> <runA path> <runB path> [--allow-incomplete].
Prints per-scene mean abs, max and % pixels > 2 (8-bit RGB). Refuses (exit 2) a run
holding incomplete.txt (a cancelled build or shard, #440): diff against the newest
complete run instead, or pass --allow-incomplete to diff the scenes it has."""
import io, subprocess, sys
import numpy as np
from PIL import Image
allow = "--allow-incomplete" in sys.argv
repo, a, b = [x.rstrip("/") for x in sys.argv[1:] if x != "--allow-incomplete"][:3]
def ls(p):
    out = subprocess.run(["git", "-C", repo, "ls-tree", "--name-only", f"origin/ci-screenshots:{p}"], capture_output=True, text=True).stdout
    return {n for n in out.split() if n.endswith(".png")}
def img(p):
    raw = subprocess.run(["git", "-C", repo, "show", f"origin/ci-screenshots:{p}"], capture_output=True).stdout
    return np.asarray(Image.open(io.BytesIO(raw)).convert("RGB"), dtype=np.int16)
def incomplete(p):
    # Fail closed: a run path that doesn't resolve is an error, not "complete".
    if subprocess.run(["git", "-C", repo, "cat-file", "-e", f"origin/ci-screenshots:{p}"], capture_output=True).returncode != 0:
        sys.exit(f"render_diff: no such run on origin/ci-screenshots: {p}")
    r = subprocess.run(["git", "-C", repo, "show", f"origin/ci-screenshots:{p}/incomplete.txt"], capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else None
for run in (a, b):
    why = incomplete(run)
    if why is not None:
        print(f"render_diff: {run} is incomplete ({why})", file=sys.stderr)
        if not allow:
            sys.exit(2)
A, B = ls(a), ls(b)
print(f"| scene | mean abs | max | px>2 |\n|---|---|---|---|")
for n in sorted(A | B):
    s = n[:-4]
    if n not in A or n not in B:
        print(f"| {s} | {'new' if n in B else 'missing in new'} | | |"); continue
    x, y = img(f"{a}/{n}"), img(f"{b}/{n}")
    if x.shape != y.shape:
        print(f"| {s} | size {x.shape} vs {y.shape} | | |"); continue
    d = np.abs(x - y); m = d.max()
    print(f"| {s} | {d.mean():.3f} | {m} | {100*(d.max(axis=2)>2).mean():.2f}% |")
