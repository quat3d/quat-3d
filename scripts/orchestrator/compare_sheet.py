"""Side-by-side comparison sheet of ci-screenshots runs (orchestrator helper).

    python3 compare_sheet.py <repo> <out.png> <runA,runB,...> <labelA,labelB,...> <scene1,scene2,...>

Runs are paths on the ci-screenshots branch, e.g. runs/master/<sha> and runs/modal-l4/<sha>.
Needs Pillow; reads images with `git show origin/ci-screenshots:<path>` (fetch that branch first).
Refuses (exit 2) a run holding incomplete.txt (#440) unless --allow-incomplete is given.
"""
import io, subprocess, sys
from PIL import Image, ImageDraw, ImageFont
allow = "--allow-incomplete" in sys.argv
argv = [x for x in sys.argv if x != "--allow-incomplete"]
repo, out = argv[1], argv[2]
runs = [r.rstrip("/") for r in argv[3].split(",")]; labels = argv[4].split(","); scenes = argv[5].split(",")
for r in runs:
    if subprocess.run(["git","-C",repo,"cat-file","-e",f"origin/ci-screenshots:{r}"],capture_output=True).returncode != 0:
        sys.exit(f"compare_sheet: no such run on origin/ci-screenshots: {r}")
    chk = subprocess.run(["git","-C",repo,"show",f"origin/ci-screenshots:{r}/incomplete.txt"],capture_output=True,text=True)
    if chk.returncode == 0:
        print(f"compare_sheet: {r} is incomplete ({chk.stdout.strip()})", file=sys.stderr)
        if not allow: sys.exit(2)
W = 560
def img(p):
    raw = subprocess.run(["git","-C",repo,"show",f"origin/ci-screenshots:{p}"],capture_output=True).stdout
    im = Image.open(io.BytesIO(raw)).convert("RGB"); h = int(im.height*W/im.width)
    return im.resize((W,h), Image.LANCZOS)
rows = [[img(f"{r}/{s}.png") for r in runs] for s in scenes]
H = rows[0][0].height; pad = 28
sheet = Image.new("RGB", (W*len(runs), pad + len(scenes)*(H+pad)), (20,20,20))
d = ImageDraw.Draw(sheet)
try: f = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 18)
except Exception: f = ImageFont.load_default()
for j,l in enumerate(labels): d.text((j*W+8,4), l, fill=(255,255,255), font=f)
for i,(s,row) in enumerate(zip(scenes,rows)):
    y = pad + i*(H+pad)
    d.text((8,y+4), s, fill=(255,220,120), font=f)
    for j,im in enumerate(row): sheet.paste(im, (j*W, y+pad-4 if False else y+pad- pad + pad))
sheet.save(out)
