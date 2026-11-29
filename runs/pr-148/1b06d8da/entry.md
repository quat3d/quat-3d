## pr-148 @ `1b06d8da` — 2026-11-29 14:46 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46266356752) · ref `feat/r23-2-dynamic-meshes` · commit [`1b06d8da`](https://github.com/quat3d/quat-3d/commit/1b06d8dadc0f4f8e55dd8eb122ab84d6cd81a5a0)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-148/1b06d8da/showcase-editor.png"><img src="runs/pr-148/1b06d8da/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-148/1b06d8da/editor-inspector.png"><img src="runs/pr-148/1b06d8da/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-148/1b06d8da/showcase.png"><img src="runs/pr-148/1b06d8da/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (59 s) | <a href="runs/pr-148/1b06d8da/terrain.png"><img src="runs/pr-148/1b06d8da/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (41 s) | <a href="runs/pr-148/1b06d8da/physics.png"><img src="runs/pr-148/1b06d8da/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (179 s) | <a href="runs/pr-148/1b06d8da/cinematic.png"><img src="runs/pr-148/1b06d8da/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (15 s) | <a href="runs/pr-148/1b06d8da/sunrise.png"><img src="runs/pr-148/1b06d8da/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-148/1b06d8da/noon.png"><img src="runs/pr-148/1b06d8da/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-148/1b06d8da/sunset.png"><img src="runs/pr-148/1b06d8da/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-148/1b06d8da/twilight.png"><img src="runs/pr-148/1b06d8da/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (27 s) | <a href="runs/pr-148/1b06d8da/night.png"><img src="runs/pr-148/1b06d8da/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-148/1b06d8da/editor-time-of-day.png"><img src="runs/pr-148/1b06d8da/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-148/1b06d8da/showcase-hdri.png"><img src="runs/pr-148/1b06d8da/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-148/1b06d8da/mountain-forest.png"><img src="runs/pr-148/1b06d8da/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (11 s) | <a href="runs/pr-148/1b06d8da/procedural-village.png"><img src="runs/pr-148/1b06d8da/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (29 s) | <a href="runs/pr-148/1b06d8da/terrain-edits.png"><img src="runs/pr-148/1b06d8da/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (25 s) | <a href="runs/pr-148/1b06d8da/season-spring.png"><img src="runs/pr-148/1b06d8da/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (24 s) | <a href="runs/pr-148/1b06d8da/season-summer.png"><img src="runs/pr-148/1b06d8da/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (24 s) | <a href="runs/pr-148/1b06d8da/season-autumn.png"><img src="runs/pr-148/1b06d8da/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (26 s) | <a href="runs/pr-148/1b06d8da/season-winter.png"><img src="runs/pr-148/1b06d8da/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (28 s) | <a href="runs/pr-148/1b06d8da/scatter-curves.png"><img src="runs/pr-148/1b06d8da/scatter-curves.png" width="320" alt="scatter-curves"></a> |

