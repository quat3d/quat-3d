## pr-150 @ `846bb94d` — 2026-11-29 09:48 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46242666012) · ref `feat/terrain-materials` · commit [`846bb94d`](https://github.com/tomerab1/quat-3d/commit/846bb94ded8651f23785b8f7deace232b1080b0e)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-150/846bb94d/showcase-editor.png"><img src="runs/pr-150/846bb94d/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-150/846bb94d/editor-inspector.png"><img src="runs/pr-150/846bb94d/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-150/846bb94d/showcase.png"><img src="runs/pr-150/846bb94d/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (130 s) | <a href="runs/pr-150/846bb94d/terrain.png"><img src="runs/pr-150/846bb94d/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-150/846bb94d/physics.png"><img src="runs/pr-150/846bb94d/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (166 s) | <a href="runs/pr-150/846bb94d/cinematic.png"><img src="runs/pr-150/846bb94d/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-150/846bb94d/sunrise.png"><img src="runs/pr-150/846bb94d/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-150/846bb94d/noon.png"><img src="runs/pr-150/846bb94d/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-150/846bb94d/sunset.png"><img src="runs/pr-150/846bb94d/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-150/846bb94d/twilight.png"><img src="runs/pr-150/846bb94d/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (63 s) | <a href="runs/pr-150/846bb94d/night.png"><img src="runs/pr-150/846bb94d/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-150/846bb94d/editor-time-of-day.png"><img src="runs/pr-150/846bb94d/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-150/846bb94d/showcase-hdri.png"><img src="runs/pr-150/846bb94d/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (65 s) | <a href="runs/pr-150/846bb94d/mountain-forest.png"><img src="runs/pr-150/846bb94d/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-materials` — Terrain materials (R26.1): meadow hill, rock ridges, dirt in gullies, GPU grass | ok (86 s) | <a href="runs/pr-150/846bb94d/terrain-materials.png"><img src="runs/pr-150/846bb94d/terrain-materials.png" width="320" alt="terrain-materials"></a> |
| `terrain-forest` — Fir forest on forest-floor terrain (R26.1 + hashed alpha foliage R26.3) | ok (186 s) | <a href="runs/pr-150/846bb94d/terrain-forest.png"><img src="runs/pr-150/846bb94d/terrain-forest.png" width="320" alt="terrain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (95 s) | <a href="runs/pr-150/846bb94d/terrain-edits.png"><img src="runs/pr-150/846bb94d/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (47 s) | <a href="runs/pr-150/846bb94d/season-spring.png"><img src="runs/pr-150/846bb94d/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (45 s) | <a href="runs/pr-150/846bb94d/season-summer.png"><img src="runs/pr-150/846bb94d/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (46 s) | <a href="runs/pr-150/846bb94d/season-autumn.png"><img src="runs/pr-150/846bb94d/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (48 s) | <a href="runs/pr-150/846bb94d/season-winter.png"><img src="runs/pr-150/846bb94d/season-winter.png" width="320" alt="season-winter"></a> |

