"""Diff two ci-screenshots runs: python3 render_diff.py <repo> <runA path> <runB path>.
Prints per-scene mean abs, max and % pixels > 2 (8-bit RGB)."""
import io, subprocess, sys
import numpy as np
from PIL import Image
repo, a, b = sys.argv[1:4]
def ls(p):
    out = subprocess.run(["git", "-C", repo, "ls-tree", "--name-only", f"origin/ci-screenshots:{p}"], capture_output=True, text=True).stdout
    return {n for n in out.split() if n.endswith(".png")}
def img(p):
    raw = subprocess.run(["git", "-C", repo, "show", f"origin/ci-screenshots:{p}"], capture_output=True).stdout
    return np.asarray(Image.open(io.BytesIO(raw)).convert("RGB"), dtype=np.int16)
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
