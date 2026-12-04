# Look targets

One file per CI screenshot scene (`scripts/ci-screenshots.sh`), named after
the scene: what its capture must look like (ROADMAP S10, #321). CI checks
every capture against its target with `scripts/ci-look-targets.sh`; how to
bless a deliberate change is in [docs/DEVELOPMENT.md, "Look targets"](../../docs/DEVELOPMENT.md#look-targets).
Target files are validated strictly (`scripts/look_target_schema.py`): an
unknown field, a wrong type or an impossible band fails with the scene, the
field and the reason.

These files are **lavapipe's** targets. Another renderer's live in a
subdirectory named after it (`nvidia-l4/<scene>.json`, `scripts/renderer_id.py`),
in the same format; a run is checked only against its own renderer's
(`renderer.txt`; docs/DEVELOPMENT.md, "Look targets").

All measurements are on the 8-bit sRGB PNG CI publishes (the frame halved
when it is 1280 px or wider), the same image a reference is blessed from.

## Format

```json
{
  "scene": "cinematic",
  "note": "what the scene is meant to look like",
  "reference": {
    "run": "runs/master/daa7bfbe",
    "sha256": "<sha256 of runs/master/daa7bfbe/cinematic.png>",
    "flip_mean": {"max": 0.015},
    "flip_p99": {"max": 0.12}
  },
  "global": {
    "mean_luma": {"value": 115.87, "tol": 3.48, "min": 100, "note": "#142"}
  },
  "regions": {
    "foreground": {
      "rect": [0.0, 0.7, 1.0, 1.0],
      "mean_luma": {"value": 50.2, "tol": 2.01},
      "colour": {"lab": [20.91, -8.52, 15.63], "max_delta_e": 3.0},
      "hue": {"min": 100, "max": 140}
    }
  },
  "relations": [
    {"a": "sun", "b": "foreground", "metric": "mean_luma", "op": ">=", "by": 100}
  ]
}
```

- A **band** accepts `[value - tol, value + tol]` intersected with
  `[min, max]`; any part may be left out (but `value` comes with `tol`).
  `bless` rewrites `value`; `min` / `max` are invariants it never touches.
- A **rect** is `[x0, y0, x1, y1]` in fractions of the frame, top-left origin.
- **colour** is the region's mean CIELAB colour (D65); the check is its
  CIEDE2000 distance (Sharma et al. 2005). `bless` rewrites `lab`.
  ΔE₀₀ ≈ 1 is a just-noticeable difference; 2–3 is visible side by side.
- **hue** is the CIELAB hue angle h_ab of the mean colour, in degrees;
  `min > max` wraps through 0. Only meaningful for chroma above ~5.
- A **relation** compares one metric between two regions: `a - b` (or
  `a / b` with `"ratio": true`) `>=` or `<=` `by`.
- The **reference** is a published capture on the `ci-screenshots` branch,
  read from `looks/<scene>-<sha16>.png` there (stored by the publish job,
  never pruned) or from the run itself, and must match `sha256`. FLIP is
  NVIDIA's reference implementation (Andersson et al. 2020), LDR, 67
  pixels per degree; `flip_mean` and `flip_p99` may also bound a region.

## Metrics

| Metric | Where | Meaning |
|---|---|---|
| `mean_luma`, `median_luma`, `p5_luma`, `p95_luma` | global, region | Rec. 709 luma of the 8-bit values (0–255), as `scripts/check_capture.py` |
| `clipped` / `crushed` | global, region | share of pixels with every channel ≥ 250 / ≤ 4 |
| `contrast` | global, region | RMS contrast: standard deviation of luma / 255 |
| `chroma` | global, region | mean CIELAB C\*ab (saturation) |
| `noise` | global, region | standard deviation of luma minus its 3×3 mean (fine texture and grain) |
| `speckle` | global, region | share of pixels more than 10 levels below their 5×5 median (#310's dark specks) |
| `horizon_step` | global | `check_capture.py --max-horizon-step`: a band over the far horizon (#222) |
| `red_minus_green` | region, relation | mean R − mean G (colour bleed, generalises #285's `--red-excess`) |
| `near_white` | region | snow-white share (`check_capture.py --near-white`, #156) |
| `glow_peak`, `glow_halo`, `glare` | region | an emitter in the rect (`check_capture.py --glow-box`, #211 / #214) |
| `lab_l`, `lab_a`, `lab_b` | relation | the region's mean CIELAB components |
| `flip_mean`, `flip_p99` | reference, region | mean and 99th percentile of the FLIP error map against the reference |

## How the bands were set

**Noise first.** Two master runs (`c7903b68`, `daa7bfbe`) and a PR run of a
render-neutral PR (#291 `5dcb5e5d`, one shard: #319's layout gap) were
measured against each other. Every global statistic moved by less than 0.1
luma level or 0.001 share; FLIP stayed ≤ 0.005 mean and ≤ 0.03 p99 (the
#319 gap: `cinematic` 0.0042 / 0.019, `terrain-forest` 0.0028 / 0.012; the
editor rows' frame counter 0.0001). For contrast, every look change merged
so far moved FLIP far more: clouds v2 (#145) 0.03–0.44 mean per scene, the
R27 vista terrain 0.22–0.36, a deliberate haze tweak 0.017. So the bands are
set by what a visible drift is, and the noise fits many times inside them.

**Seeded scenes** (`bless --new`, `scripts/look_targets.py` `SEED_TOL`):
mean and median luma ±5 % (at least 1.5 levels; the 5 % is #211's daylight
guard), p5 / p95 ±5 % (at least 4 levels), clipped / crushed ±(0.01 + 25 %),
contrast ±10 %, chroma ±10 % (at least 1.5), noise ±25 %, and a FLIP budget
of 0.03 mean / 0.25 p99.

**Key scenes, tightened by hand** (`cinematic`, the five clouds rows,
`snowfall`, the four seasons, the four vistas): global tolerances at 60 % of
the seeded ones, a FLIP budget of 0.015 mean / 0.12 p99 (three times the
largest noise, below the smallest deliberate change), and named regions:
mean luma ±4 % (at least 2 levels), chroma ±10 % (at least 1.5), mean colour
within ΔE₀₀ 3 (4 for clouds, haze and mixed regions whose mean is less
stable), hue ranges about ±15° around master. Relations hold the look's
point at roughly 60–70 % of master's margin, so they fail on a lost
property, not on a shade:

| Scene | What must hold | Master |
|---|---|---|
| `cinematic` | back-lit: the sun through the trunks ≥ 100 levels over the shaded foreground (treeline ≥ 80); the sun glow warmer than the open sky by ≥ 4 b\*; foreground hue green (100–140°); frame mean ≥ 100 (#142 / #211) | 153, 138, 7.7, 119°, 115.9 |
| `clouds-clear` | the sky brightens toward the horizon by ≥ 50 levels; zenith hue blue | 81 |
| `clouds-cumulus` | clouds ≥ 25 levels over the zenith and ≥ 8 C\* less saturated | 44, 13.5 |
| `clouds-overcast` | the deck ≥ 25 L\* lighter than the blue gaps | 39 |
| `clouds-sunset` | lit tops ≥ 15 b\* warmer than the sky, hue 20–60°; the land ≥ 60 levels under the sky | 25, 40°, 91 |
| `clouds-inside-layer` | the deck neutral, the sky above ≥ 10 C\* bluer; the deck ≥ 20 levels brighter | 15.8, 41 |
| `snowfall` | the snow ≥ 40 L\* lighter than the bare porch floor (no snow under the roof); snow near-neutral (C\* ≤ 12) | 57, 2.8 |
| `season-*` | mean luma within #211's ±5 % of master 1b5927d9; ground hue green in spring (110–145°) and summer (100–135°), straw in autumn (75–115°, R − G ≥ −3: summer −10.8, autumn +3.7); winter ground snow-bright (mean luma ≥ 100) and near-neutral; peaks ≥ 60 levels over spring / summer grass | |
| `vista`, `vista-valley` | aerial perspective: far ridges ≥ 15 (vista) / 30 (valley) b\* bluer than the near slopes | −25.6, −59 |
| `vista-haze-noon` | the far haze ≥ 15 b\* bluer and ≥ 20 levels lighter than the near ground; no horizon band (step ≤ 40, #222) | −24.6, 39, 19 |
| `vista-haze-sunset` | warm haze toward the sun (hue 45–85°); the sunward sky ≥ 70 levels over the shadowed ground; step ≤ 40 | 65°, 109, 29 |

**Migrated capture flags** (formerly per-scene cases in
`ci-screenshots.sh`; the thresholds are calibrated in
`tests/scripts/check_capture_test.py`, which checks they still match):
`night` ground (bottom 40 %) mean luma ≥ 2 (#166); `twilight` ground ≤ 120,
clipped ≤ 2 %, the lamp box's glow peak ≥ 245, halo ≥ 1.10, glare ≤ 40 %
(#211 / #214); `cinematic` mean ≥ 100; `mountain-forest` and the seasons'
±5 % mean bands (#211); the vista-haze rows' horizon step ≤ 40 (#222). The
`mountain-forest` snow caps (#156) are also a target region; its
`--near-white` flag (the `checks` of `scripts/screenshots/mountain-forest.json`)
stays until #285 / #292's flags move here too.

**Specks (#310)**: `terrain-materials`, `vista-valley` and
`vista-haze-sunset` have a `cloud_specks` region: the near cloud's shaded
side, cloud pixels only (the peaks' edges would read as specks). A speck is
a pixel more than 3 levels below its 5×5 median. The 2× downscale of the
published PNG halves a speck's depth, so the drop is calibrated there:
`terrain-materials` reads 0.015 at master `daa7bfbe` and 0.0000 at
`1be5dab8`, before clouds v2 brought the specks (at 10 levels both read
~0.0003). `tests/scripts/look_targets_test.py` keeps crops of both renders
and checks the separation. While #310 is open the bands sit just above
today's value (0.0175, 0.0087, 0.0194), so more specks fail; set them to
0.002 when it is fixed. A region `flip_p99` of 0.05 guards the same pixels
against the reference (master vs a despeckled copy: 0.059).

**Decals** (`decals-courtyard`, ROADMAP R24.1): seeded from `runs/pr-453/51058341`
with the default global bands, plus a region per decal and the bare surface
next to it. Relations hold each decal at roughly 60–70 % of its margin there:
the moss ≥ 10 C\* more saturated than the bare wall (15.6) with a green hue
(110–145°, 128°); the grate, oil stain and crack ≥ 30 / 18 / 12 levels under
the floor (48, 30, 20); the arrow's head and shaft ≥ 60 / 55 levels over it
(94, 81; draw order itself is the GPU test `GpuDecals.StackInSortOrder`). The
crate's lower side lies inside the oil stain's box: the angle fade keeps it
≥ 20 levels over the oil (31) and its chroma ≥ 25 (35.9).

**Ocean** (`ocean-afternoon`, `ocean-coast`, `ocean-sunset`, from #282):
seeded from master `17056b44` with the default bands. Tightening them with
regions belongs with the ocean's next look work.

Measured on the PNG, a few legacy numbers read differently from the
full-resolution PPM they were set on: twilight's glare share is 17.5 % (26 %
on the PPM), its peak 254.9 and halo 1.26 — all still inside the old limits.
