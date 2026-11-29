## pr-183 @ `2b3cf3d7` — 2026-11-29 15:12 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46259594396) · ref `feat/r26-2-terrain-cdlod` · commit [`2b3cf3d7`](https://github.com/quat3d/quat-3d/commit/2b3cf3d746d3ff13c6e282e877caf31b4b0684ee)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/pr-183/2b3cf3d7/showcase-editor.png"><img src="runs/pr-183/2b3cf3d7/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (13 s) | <a href="runs/pr-183/2b3cf3d7/editor-inspector.png"><img src="runs/pr-183/2b3cf3d7/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-183/2b3cf3d7/showcase.png"><img src="runs/pr-183/2b3cf3d7/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (76 s) | <a href="runs/pr-183/2b3cf3d7/terrain.png"><img src="runs/pr-183/2b3cf3d7/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (52 s) | <a href="runs/pr-183/2b3cf3d7/physics.png"><img src="runs/pr-183/2b3cf3d7/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (235 s) | <a href="runs/pr-183/2b3cf3d7/cinematic.png"><img src="runs/pr-183/2b3cf3d7/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-183/2b3cf3d7/sunrise.png"><img src="runs/pr-183/2b3cf3d7/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/pr-183/2b3cf3d7/noon.png"><img src="runs/pr-183/2b3cf3d7/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/pr-183/2b3cf3d7/sunset.png"><img src="runs/pr-183/2b3cf3d7/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (17 s) | <a href="runs/pr-183/2b3cf3d7/twilight.png"><img src="runs/pr-183/2b3cf3d7/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (35 s) | <a href="runs/pr-183/2b3cf3d7/night.png"><img src="runs/pr-183/2b3cf3d7/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (13 s) | <a href="runs/pr-183/2b3cf3d7/editor-time-of-day.png"><img src="runs/pr-183/2b3cf3d7/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (25 s) | <a href="runs/pr-183/2b3cf3d7/showcase-hdri.png"><img src="runs/pr-183/2b3cf3d7/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (38 s) | <a href="runs/pr-183/2b3cf3d7/mountain-forest.png"><img src="runs/pr-183/2b3cf3d7/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `horizon` — Streamed terrain with the CDLOD far field to the geometric horizon on a curved planet, from 1.7 km up (R27.2) | ok (84 s) | <a href="runs/pr-183/2b3cf3d7/horizon.png"><img src="runs/pr-183/2b3cf3d7/horizon.png" width="320" alt="horizon"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (36 s) | <a href="runs/pr-183/2b3cf3d7/terrain-edits.png"><img src="runs/pr-183/2b3cf3d7/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (33 s) | <a href="runs/pr-183/2b3cf3d7/season-spring.png"><img src="runs/pr-183/2b3cf3d7/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (31 s) | <a href="runs/pr-183/2b3cf3d7/season-summer.png"><img src="runs/pr-183/2b3cf3d7/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (31 s) | <a href="runs/pr-183/2b3cf3d7/season-autumn.png"><img src="runs/pr-183/2b3cf3d7/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (33 s) | <a href="runs/pr-183/2b3cf3d7/season-winter.png"><img src="runs/pr-183/2b3cf3d7/season-winter.png" width="320" alt="season-winter"></a> |

