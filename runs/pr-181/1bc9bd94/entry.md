## pr-181 @ `1bc9bd94` — 2026-11-29 10:10 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46242506600) · ref `feat/r26-1-terrain-synthesis` · commit [`1bc9bd94`](https://github.com/tomerab1/quat-3d/commit/1bc9bd94f13ccbf06c18bb11e70a01ad93c62ede)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/pr-181/1bc9bd94/showcase-editor.png"><img src="runs/pr-181/1bc9bd94/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (13 s) | <a href="runs/pr-181/1bc9bd94/editor-inspector.png"><img src="runs/pr-181/1bc9bd94/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-181/1bc9bd94/showcase.png"><img src="runs/pr-181/1bc9bd94/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (76 s) | <a href="runs/pr-181/1bc9bd94/terrain.png"><img src="runs/pr-181/1bc9bd94/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (52 s) | <a href="runs/pr-181/1bc9bd94/physics.png"><img src="runs/pr-181/1bc9bd94/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (234 s) | <a href="runs/pr-181/1bc9bd94/cinematic.png"><img src="runs/pr-181/1bc9bd94/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-181/1bc9bd94/sunrise.png"><img src="runs/pr-181/1bc9bd94/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/pr-181/1bc9bd94/noon.png"><img src="runs/pr-181/1bc9bd94/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/pr-181/1bc9bd94/sunset.png"><img src="runs/pr-181/1bc9bd94/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (16 s) | <a href="runs/pr-181/1bc9bd94/twilight.png"><img src="runs/pr-181/1bc9bd94/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (34 s) | <a href="runs/pr-181/1bc9bd94/night.png"><img src="runs/pr-181/1bc9bd94/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (13 s) | <a href="runs/pr-181/1bc9bd94/editor-time-of-day.png"><img src="runs/pr-181/1bc9bd94/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-181/1bc9bd94/showcase-hdri.png"><img src="runs/pr-181/1bc9bd94/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (36 s) | <a href="runs/pr-181/1bc9bd94/mountain-forest.png"><img src="runs/pr-181/1bc9bd94/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (35 s) | <a href="runs/pr-181/1bc9bd94/terrain-edits.png"><img src="runs/pr-181/1bc9bd94/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (32 s) | <a href="runs/pr-181/1bc9bd94/season-spring.png"><img src="runs/pr-181/1bc9bd94/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (30 s) | <a href="runs/pr-181/1bc9bd94/season-summer.png"><img src="runs/pr-181/1bc9bd94/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (31 s) | <a href="runs/pr-181/1bc9bd94/season-autumn.png"><img src="runs/pr-181/1bc9bd94/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (33 s) | <a href="runs/pr-181/1bc9bd94/season-winter.png"><img src="runs/pr-181/1bc9bd94/season-winter.png" width="320" alt="season-winter"></a> |
| `vista` — Vista terrain (R27): aerial, ~1500 m above a valley, looking at an eroded range | ok (259 s) | <a href="runs/pr-181/1bc9bd94/vista.png"><img src="runs/pr-181/1bc9bd94/vista.png" width="320" alt="vista"></a> |
| `vista-valley` — Vista terrain (R27): from the valley floor toward the range | ok (244 s) | <a href="runs/pr-181/1bc9bd94/vista-valley.png"><img src="runs/pr-181/1bc9bd94/vista-valley.png" width="320" alt="vista-valley"></a> |

