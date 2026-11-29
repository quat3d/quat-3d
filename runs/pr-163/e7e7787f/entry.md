## pr-163 @ `e7e7787f` — 2026-11-29 08:54 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46240206953) · ref `feat/r9-5-curve-placement` · commit [`e7e7787f`](https://github.com/tomerab1/quat-3d/commit/e7e7787ff77a89806951d2bcc0704edcf81e3d80)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-163/e7e7787f/showcase-editor.png"><img src="runs/pr-163/e7e7787f/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-163/e7e7787f/editor-inspector.png"><img src="runs/pr-163/e7e7787f/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-163/e7e7787f/showcase.png"><img src="runs/pr-163/e7e7787f/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-163/e7e7787f/terrain.png"><img src="runs/pr-163/e7e7787f/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-163/e7e7787f/physics.png"><img src="runs/pr-163/e7e7787f/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/pr-163/e7e7787f/cinematic.png"><img src="runs/pr-163/e7e7787f/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-163/e7e7787f/sunrise.png"><img src="runs/pr-163/e7e7787f/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-163/e7e7787f/noon.png"><img src="runs/pr-163/e7e7787f/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-163/e7e7787f/sunset.png"><img src="runs/pr-163/e7e7787f/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (12 s) | <a href="runs/pr-163/e7e7787f/twilight.png"><img src="runs/pr-163/e7e7787f/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-163/e7e7787f/night.png"><img src="runs/pr-163/e7e7787f/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-163/e7e7787f/editor-time-of-day.png"><img src="runs/pr-163/e7e7787f/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-163/e7e7787f/showcase-hdri.png"><img src="runs/pr-163/e7e7787f/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-163/e7e7787f/mountain-forest.png"><img src="runs/pr-163/e7e7787f/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (28 s) | <a href="runs/pr-163/e7e7787f/terrain-edits.png"><img src="runs/pr-163/e7e7787f/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-163/e7e7787f/season-spring.png"><img src="runs/pr-163/e7e7787f/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (21 s) | <a href="runs/pr-163/e7e7787f/season-summer.png"><img src="runs/pr-163/e7e7787f/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (22 s) | <a href="runs/pr-163/e7e7787f/season-autumn.png"><img src="runs/pr-163/e7e7787f/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (23 s) | <a href="runs/pr-163/e7e7787f/season-winter.png"><img src="runs/pr-163/e7e7787f/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (26 s) | <a href="runs/pr-163/e7e7787f/scatter-curves.png"><img src="runs/pr-163/e7e7787f/scatter-curves.png" width="320" alt="scatter-curves"></a> |

