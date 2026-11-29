## pr-145 @ `e5e1a61d` — 2026-11-29 14:48 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46260792750) · ref `feat/r13-3-clouds-v2` · commit [`e5e1a61d`](https://github.com/quat3d/quat-3d/commit/e5e1a61d5e6ffd625c2aef4623259f2cc4b0f221)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/pr-145/e5e1a61d/showcase-editor.png"><img src="runs/pr-145/e5e1a61d/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (14 s) | <a href="runs/pr-145/e5e1a61d/editor-inspector.png"><img src="runs/pr-145/e5e1a61d/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (20 s) | <a href="runs/pr-145/e5e1a61d/showcase.png"><img src="runs/pr-145/e5e1a61d/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (65 s) | <a href="runs/pr-145/e5e1a61d/terrain.png"><img src="runs/pr-145/e5e1a61d/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (60 s) | <a href="runs/pr-145/e5e1a61d/physics.png"><img src="runs/pr-145/e5e1a61d/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (166 s) | <a href="runs/pr-145/e5e1a61d/cinematic.png"><img src="runs/pr-145/e5e1a61d/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (20 s) | <a href="runs/pr-145/e5e1a61d/sunrise.png"><img src="runs/pr-145/e5e1a61d/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (20 s) | <a href="runs/pr-145/e5e1a61d/noon.png"><img src="runs/pr-145/e5e1a61d/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (21 s) | <a href="runs/pr-145/e5e1a61d/sunset.png"><img src="runs/pr-145/e5e1a61d/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (19 s) | <a href="runs/pr-145/e5e1a61d/twilight.png"><img src="runs/pr-145/e5e1a61d/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (27 s) | <a href="runs/pr-145/e5e1a61d/night.png"><img src="runs/pr-145/e5e1a61d/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (15 s) | <a href="runs/pr-145/e5e1a61d/editor-time-of-day.png"><img src="runs/pr-145/e5e1a61d/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (20 s) | <a href="runs/pr-145/e5e1a61d/showcase-hdri.png"><img src="runs/pr-145/e5e1a61d/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (33 s) | <a href="runs/pr-145/e5e1a61d/mountain-forest.png"><img src="runs/pr-145/e5e1a61d/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `clouds-clear` — Clouds v2: clear sky, fair-weather cumuli under cirrus | ok (26 s) | <a href="runs/pr-145/e5e1a61d/clouds-clear.png"><img src="runs/pr-145/e5e1a61d/clouds-clear.png" width="320" alt="clouds-clear"></a> |
| `clouds-cumulus` — Clouds v2: a cumulus field | ok (31 s) | <a href="runs/pr-145/e5e1a61d/clouds-cumulus.png"><img src="runs/pr-145/e5e1a61d/clouds-cumulus.png" width="320" alt="clouds-cumulus"></a> |
| `clouds-overcast` — Clouds v2: overcast stratocumulus deck | ok (40 s) | <a href="runs/pr-145/e5e1a61d/clouds-overcast.png"><img src="runs/pr-145/e5e1a61d/clouds-overcast.png" width="320" alt="clouds-overcast"></a> |
| `clouds-sunset` — Clouds v2: cumulus at sunset (world clock) | ok (33 s) | <a href="runs/pr-145/e5e1a61d/clouds-sunset.png"><img src="runs/pr-145/e5e1a61d/clouds-sunset.png" width="320" alt="clouds-sunset"></a> |
| `clouds-inside-layer` — Clouds v2: inside the top of an overcast stratocumulus deck (camera at 2.3 km) | ok (59 s) | <a href="runs/pr-145/e5e1a61d/clouds-inside-layer.png"><img src="runs/pr-145/e5e1a61d/clouds-inside-layer.png" width="320" alt="clouds-inside-layer"></a> |
| `foggy-valley` — Volumetric fog: a foggy valley in the mountain scene at sunrise | ok (31 s) | <a href="runs/pr-145/e5e1a61d/foggy-valley.png"><img src="runs/pr-145/e5e1a61d/foggy-valley.png" width="320" alt="foggy-valley"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (39 s) | <a href="runs/pr-145/e5e1a61d/terrain-edits.png"><img src="runs/pr-145/e5e1a61d/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (31 s) | <a href="runs/pr-145/e5e1a61d/season-spring.png"><img src="runs/pr-145/e5e1a61d/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (22 s) | <a href="runs/pr-145/e5e1a61d/season-summer.png"><img src="runs/pr-145/e5e1a61d/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (30 s) | <a href="runs/pr-145/e5e1a61d/season-autumn.png"><img src="runs/pr-145/e5e1a61d/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (33 s) | <a href="runs/pr-145/e5e1a61d/season-winter.png"><img src="runs/pr-145/e5e1a61d/season-winter.png" width="320" alt="season-winter"></a> |

