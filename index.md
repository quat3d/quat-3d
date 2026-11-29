# CI screenshots

Rendered by the `linux` job of `.github/workflows/ci.yml` (lavapipe under
Xvfb, `scripts/ci-screenshots.sh`) for pushes and same-repository pull
requests, and committed here by `scripts/ci-publish-screenshots.sh`.
Newest first. Images live under `runs/<pr-N or branch>/<commit>/`.

## pr-256 @ `3035d125` — 2026-11-29 23:27 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46316420573) · ref `feat/p8-worldclock-season-headers` · commit [`3035d125`](https://github.com/quat3d/quat-3d/commit/3035d1258604db4cce85bde66801f3e5b602b22f)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (16 s) | <a href="runs/pr-256/3035d125/showcase-editor.png"><img src="runs/pr-256/3035d125/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (14 s) | <a href="runs/pr-256/3035d125/editor-inspector.png"><img src="runs/pr-256/3035d125/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (20 s) | <a href="runs/pr-256/3035d125/showcase.png"><img src="runs/pr-256/3035d125/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (195 s) | <a href="runs/pr-256/3035d125/terrain.png"><img src="runs/pr-256/3035d125/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (59 s) | <a href="runs/pr-256/3035d125/physics.png"><img src="runs/pr-256/3035d125/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (283 s) | <a href="runs/pr-256/3035d125/cinematic.png"><img src="runs/pr-256/3035d125/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (20 s) | <a href="runs/pr-256/3035d125/sunrise.png"><img src="runs/pr-256/3035d125/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (20 s) | <a href="runs/pr-256/3035d125/noon.png"><img src="runs/pr-256/3035d125/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (20 s) | <a href="runs/pr-256/3035d125/sunset.png"><img src="runs/pr-256/3035d125/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (19 s) | <a href="runs/pr-256/3035d125/twilight.png"><img src="runs/pr-256/3035d125/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (89 s) | <a href="runs/pr-256/3035d125/night.png"><img src="runs/pr-256/3035d125/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (13 s) | <a href="runs/pr-256/3035d125/editor-time-of-day.png"><img src="runs/pr-256/3035d125/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (27 s) | <a href="runs/pr-256/3035d125/showcase-hdri.png"><img src="runs/pr-256/3035d125/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (90 s) | <a href="runs/pr-256/3035d125/mountain-forest.png"><img src="runs/pr-256/3035d125/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-materials` — Terrain materials (R26.1): meadow valley floor, scree and rock flanks, snow above the snowline, dirt in wet gullies, side-lit to show the normal detail; GPU grass | ok (153 s) | <a href="runs/pr-256/3035d125/terrain-materials.png"><img src="runs/pr-256/3035d125/terrain-materials.png" width="320" alt="terrain-materials"></a> |
| `terrain-forest` — Fir forest on forest-floor terrain (R26.1 + hashed alpha foliage R26.3) | ok (284 s) | <a href="runs/pr-256/3035d125/terrain-forest.png"><img src="runs/pr-256/3035d125/terrain-forest.png" width="320" alt="terrain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (26 s) | <a href="runs/pr-256/3035d125/rain-third-person.png"><img src="runs/pr-256/3035d125/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (27 s) | <a href="runs/pr-256/3035d125/snowfall.png"><img src="runs/pr-256/3035d125/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (26 s) | <a href="runs/pr-256/3035d125/storm-lightning.png"><img src="runs/pr-256/3035d125/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (16 s) | <a href="runs/pr-256/3035d125/procedural-village.png"><img src="runs/pr-256/3035d125/procedural-village.png" width="320" alt="procedural-village"></a> |
| `horizon` — Streamed terrain with the CDLOD far field to the geometric horizon on a curved planet, from 1.7 km up (R27.2) | ok (187 s) | <a href="runs/pr-256/3035d125/horizon.png"><img src="runs/pr-256/3035d125/horizon.png" width="320" alt="horizon"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (173 s) | <a href="runs/pr-256/3035d125/terrain-edits.png"><img src="runs/pr-256/3035d125/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (67 s) | <a href="runs/pr-256/3035d125/season-spring.png"><img src="runs/pr-256/3035d125/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (63 s) | <a href="runs/pr-256/3035d125/season-summer.png"><img src="runs/pr-256/3035d125/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (67 s) | <a href="runs/pr-256/3035d125/season-autumn.png"><img src="runs/pr-256/3035d125/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (68 s) | <a href="runs/pr-256/3035d125/season-winter.png"><img src="runs/pr-256/3035d125/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (41 s) | <a href="runs/pr-256/3035d125/scatter-curves.png"><img src="runs/pr-256/3035d125/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## master @ `1b5927d9` — 2026-11-29 23:14 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46316313880) · ref `master` · commit [`1b5927d9`](https://github.com/quat3d/quat-3d/commit/1b5927d90c42c41a3ae5e480d1181a1ce84b4812)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (13 s) | <a href="runs/master/1b5927d9/showcase-editor.png"><img src="runs/master/1b5927d9/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (11 s) | <a href="runs/master/1b5927d9/editor-inspector.png"><img src="runs/master/1b5927d9/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (15 s) | <a href="runs/master/1b5927d9/showcase.png"><img src="runs/master/1b5927d9/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (131 s) | <a href="runs/master/1b5927d9/terrain.png"><img src="runs/master/1b5927d9/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (43 s) | <a href="runs/master/1b5927d9/physics.png"><img src="runs/master/1b5927d9/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (183 s) | <a href="runs/master/1b5927d9/cinematic.png"><img src="runs/master/1b5927d9/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (15 s) | <a href="runs/master/1b5927d9/sunrise.png"><img src="runs/master/1b5927d9/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/master/1b5927d9/noon.png"><img src="runs/master/1b5927d9/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (15 s) | <a href="runs/master/1b5927d9/sunset.png"><img src="runs/master/1b5927d9/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (14 s) | <a href="runs/master/1b5927d9/twilight.png"><img src="runs/master/1b5927d9/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (57 s) | <a href="runs/master/1b5927d9/night.png"><img src="runs/master/1b5927d9/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (11 s) | <a href="runs/master/1b5927d9/editor-time-of-day.png"><img src="runs/master/1b5927d9/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (20 s) | <a href="runs/master/1b5927d9/showcase-hdri.png"><img src="runs/master/1b5927d9/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (59 s) | <a href="runs/master/1b5927d9/mountain-forest.png"><img src="runs/master/1b5927d9/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-materials` — Terrain materials (R26.1): meadow valley floor, scree and rock flanks, snow above the snowline, dirt in wet gullies, side-lit to show the normal detail; GPU grass | ok (99 s) | <a href="runs/master/1b5927d9/terrain-materials.png"><img src="runs/master/1b5927d9/terrain-materials.png" width="320" alt="terrain-materials"></a> |
| `terrain-forest` — Fir forest on forest-floor terrain (R26.1 + hashed alpha foliage R26.3) | ok (196 s) | <a href="runs/master/1b5927d9/terrain-forest.png"><img src="runs/master/1b5927d9/terrain-forest.png" width="320" alt="terrain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (19 s) | <a href="runs/master/1b5927d9/rain-third-person.png"><img src="runs/master/1b5927d9/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (19 s) | <a href="runs/master/1b5927d9/snowfall.png"><img src="runs/master/1b5927d9/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (19 s) | <a href="runs/master/1b5927d9/storm-lightning.png"><img src="runs/master/1b5927d9/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (11 s) | <a href="runs/master/1b5927d9/procedural-village.png"><img src="runs/master/1b5927d9/procedural-village.png" width="320" alt="procedural-village"></a> |
| `horizon` — Streamed terrain with the CDLOD far field to the geometric horizon on a curved planet, from 1.7 km up (R27.2) | ok (123 s) | <a href="runs/master/1b5927d9/horizon.png"><img src="runs/master/1b5927d9/horizon.png" width="320" alt="horizon"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (111 s) | <a href="runs/master/1b5927d9/terrain-edits.png"><img src="runs/master/1b5927d9/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (44 s) | <a href="runs/master/1b5927d9/season-spring.png"><img src="runs/master/1b5927d9/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (43 s) | <a href="runs/master/1b5927d9/season-summer.png"><img src="runs/master/1b5927d9/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (45 s) | <a href="runs/master/1b5927d9/season-autumn.png"><img src="runs/master/1b5927d9/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (46 s) | <a href="runs/master/1b5927d9/season-winter.png"><img src="runs/master/1b5927d9/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (29 s) | <a href="runs/master/1b5927d9/scatter-curves.png"><img src="runs/master/1b5927d9/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-240 @ `23b6b230` — 2026-11-29 23:12 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46316561828) · ref `dependabot/github_actions/github-actions-c4772ddb69` · commit [`23b6b230`](https://github.com/quat3d/quat-3d/commit/23b6b2303d0bbe4e8d85ad7b411198add55c0200)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-240/23b6b230/showcase-editor.png"><img src="runs/pr-240/23b6b230/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (11 s) | <a href="runs/pr-240/23b6b230/editor-inspector.png"><img src="runs/pr-240/23b6b230/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-240/23b6b230/showcase.png"><img src="runs/pr-240/23b6b230/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (131 s) | <a href="runs/pr-240/23b6b230/terrain.png"><img src="runs/pr-240/23b6b230/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (42 s) | <a href="runs/pr-240/23b6b230/physics.png"><img src="runs/pr-240/23b6b230/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (183 s) | <a href="runs/pr-240/23b6b230/cinematic.png"><img src="runs/pr-240/23b6b230/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (15 s) | <a href="runs/pr-240/23b6b230/sunrise.png"><img src="runs/pr-240/23b6b230/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-240/23b6b230/noon.png"><img src="runs/pr-240/23b6b230/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (15 s) | <a href="runs/pr-240/23b6b230/sunset.png"><img src="runs/pr-240/23b6b230/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (14 s) | <a href="runs/pr-240/23b6b230/twilight.png"><img src="runs/pr-240/23b6b230/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (57 s) | <a href="runs/pr-240/23b6b230/night.png"><img src="runs/pr-240/23b6b230/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (11 s) | <a href="runs/pr-240/23b6b230/editor-time-of-day.png"><img src="runs/pr-240/23b6b230/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (20 s) | <a href="runs/pr-240/23b6b230/showcase-hdri.png"><img src="runs/pr-240/23b6b230/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (58 s) | <a href="runs/pr-240/23b6b230/mountain-forest.png"><img src="runs/pr-240/23b6b230/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-materials` — Terrain materials (R26.1): meadow valley floor, scree and rock flanks, snow above the snowline, dirt in wet gullies, side-lit to show the normal detail; GPU grass | ok (99 s) | <a href="runs/pr-240/23b6b230/terrain-materials.png"><img src="runs/pr-240/23b6b230/terrain-materials.png" width="320" alt="terrain-materials"></a> |
| `terrain-forest` — Fir forest on forest-floor terrain (R26.1 + hashed alpha foliage R26.3) | ok (196 s) | <a href="runs/pr-240/23b6b230/terrain-forest.png"><img src="runs/pr-240/23b6b230/terrain-forest.png" width="320" alt="terrain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (19 s) | <a href="runs/pr-240/23b6b230/rain-third-person.png"><img src="runs/pr-240/23b6b230/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (19 s) | <a href="runs/pr-240/23b6b230/snowfall.png"><img src="runs/pr-240/23b6b230/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (18 s) | <a href="runs/pr-240/23b6b230/storm-lightning.png"><img src="runs/pr-240/23b6b230/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (12 s) | <a href="runs/pr-240/23b6b230/procedural-village.png"><img src="runs/pr-240/23b6b230/procedural-village.png" width="320" alt="procedural-village"></a> |
| `horizon` — Streamed terrain with the CDLOD far field to the geometric horizon on a curved planet, from 1.7 km up (R27.2) | ok (124 s) | <a href="runs/pr-240/23b6b230/horizon.png"><img src="runs/pr-240/23b6b230/horizon.png" width="320" alt="horizon"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (112 s) | <a href="runs/pr-240/23b6b230/terrain-edits.png"><img src="runs/pr-240/23b6b230/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (47 s) | <a href="runs/pr-240/23b6b230/season-spring.png"><img src="runs/pr-240/23b6b230/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (44 s) | <a href="runs/pr-240/23b6b230/season-summer.png"><img src="runs/pr-240/23b6b230/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (44 s) | <a href="runs/pr-240/23b6b230/season-autumn.png"><img src="runs/pr-240/23b6b230/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (45 s) | <a href="runs/pr-240/23b6b230/season-winter.png"><img src="runs/pr-240/23b6b230/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (29 s) | <a href="runs/pr-240/23b6b230/scatter-curves.png"><img src="runs/pr-240/23b6b230/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-214 @ `aae2023e` — 2026-11-29 22:59 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46317157004) · ref `feat/r22-2-1-exposure-key` · commit [`aae2023e`](https://github.com/quat3d/quat-3d/commit/aae2023e786c71700d75efb3406f89c7f7958578)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-214/aae2023e/showcase-editor.png"><img src="runs/pr-214/aae2023e/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-214/aae2023e/editor-inspector.png"><img src="runs/pr-214/aae2023e/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (12 s) | <a href="runs/pr-214/aae2023e/showcase.png"><img src="runs/pr-214/aae2023e/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (99 s) | <a href="runs/pr-214/aae2023e/terrain.png"><img src="runs/pr-214/aae2023e/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (34 s) | <a href="runs/pr-214/aae2023e/physics.png"><img src="runs/pr-214/aae2023e/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (136 s) | <a href="runs/pr-214/aae2023e/cinematic.png"><img src="runs/pr-214/aae2023e/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (12 s) | <a href="runs/pr-214/aae2023e/sunrise.png"><img src="runs/pr-214/aae2023e/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (11 s) | <a href="runs/pr-214/aae2023e/noon.png"><img src="runs/pr-214/aae2023e/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (11 s) | <a href="runs/pr-214/aae2023e/sunset.png"><img src="runs/pr-214/aae2023e/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (11 s) | <a href="runs/pr-214/aae2023e/twilight.png"><img src="runs/pr-214/aae2023e/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (44 s) | <a href="runs/pr-214/aae2023e/night.png"><img src="runs/pr-214/aae2023e/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-214/aae2023e/editor-time-of-day.png"><img src="runs/pr-214/aae2023e/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (16 s) | <a href="runs/pr-214/aae2023e/showcase-hdri.png"><img src="runs/pr-214/aae2023e/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (45 s) | <a href="runs/pr-214/aae2023e/mountain-forest.png"><img src="runs/pr-214/aae2023e/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-materials` — Terrain materials (R26.1): meadow valley floor, scree and rock flanks, snow above the snowline, dirt in wet gullies, side-lit to show the normal detail; GPU grass | ok (72 s) | <a href="runs/pr-214/aae2023e/terrain-materials.png"><img src="runs/pr-214/aae2023e/terrain-materials.png" width="320" alt="terrain-materials"></a> |
| `terrain-forest` — Fir forest on forest-floor terrain (R26.1 + hashed alpha foliage R26.3) | ok (147 s) | <a href="runs/pr-214/aae2023e/terrain-forest.png"><img src="runs/pr-214/aae2023e/terrain-forest.png" width="320" alt="terrain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (15 s) | <a href="runs/pr-214/aae2023e/rain-third-person.png"><img src="runs/pr-214/aae2023e/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (16 s) | <a href="runs/pr-214/aae2023e/snowfall.png"><img src="runs/pr-214/aae2023e/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (15 s) | <a href="runs/pr-214/aae2023e/storm-lightning.png"><img src="runs/pr-214/aae2023e/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (10 s) | <a href="runs/pr-214/aae2023e/procedural-village.png"><img src="runs/pr-214/aae2023e/procedural-village.png" width="320" alt="procedural-village"></a> |
| `horizon` — Streamed terrain with the CDLOD far field to the geometric horizon on a curved planet, from 1.7 km up (R27.2) | ok (95 s) | <a href="runs/pr-214/aae2023e/horizon.png"><img src="runs/pr-214/aae2023e/horizon.png" width="320" alt="horizon"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (82 s) | <a href="runs/pr-214/aae2023e/terrain-edits.png"><img src="runs/pr-214/aae2023e/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (34 s) | <a href="runs/pr-214/aae2023e/season-spring.png"><img src="runs/pr-214/aae2023e/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (33 s) | <a href="runs/pr-214/aae2023e/season-summer.png"><img src="runs/pr-214/aae2023e/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (34 s) | <a href="runs/pr-214/aae2023e/season-autumn.png"><img src="runs/pr-214/aae2023e/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (36 s) | <a href="runs/pr-214/aae2023e/season-winter.png"><img src="runs/pr-214/aae2023e/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (23 s) | <a href="runs/pr-214/aae2023e/scatter-curves.png"><img src="runs/pr-214/aae2023e/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-214 @ `e0e67dac` — 2026-11-29 22:16 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46314488331) · ref `feat/r22-2-1-exposure-key` · commit [`e0e67dac`](https://github.com/quat3d/quat-3d/commit/e0e67dacaceb285a3cfe7664a78e3ea89a55e003)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-214/e0e67dac/showcase-editor.png"><img src="runs/pr-214/e0e67dac/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-214/e0e67dac/editor-inspector.png"><img src="runs/pr-214/e0e67dac/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (15 s) | <a href="runs/pr-214/e0e67dac/showcase.png"><img src="runs/pr-214/e0e67dac/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (56 s) | <a href="runs/pr-214/e0e67dac/terrain.png"><img src="runs/pr-214/e0e67dac/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (44 s) | <a href="runs/pr-214/e0e67dac/physics.png"><img src="runs/pr-214/e0e67dac/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (164 s) | <a href="runs/pr-214/e0e67dac/cinematic.png"><img src="runs/pr-214/e0e67dac/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (15 s) | <a href="runs/pr-214/e0e67dac/sunrise.png"><img src="runs/pr-214/e0e67dac/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-214/e0e67dac/noon.png"><img src="runs/pr-214/e0e67dac/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-214/e0e67dac/sunset.png"><img src="runs/pr-214/e0e67dac/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (14 s) | <a href="runs/pr-214/e0e67dac/twilight.png"><img src="runs/pr-214/e0e67dac/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (26 s) | <a href="runs/pr-214/e0e67dac/night.png"><img src="runs/pr-214/e0e67dac/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-214/e0e67dac/editor-time-of-day.png"><img src="runs/pr-214/e0e67dac/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-214/e0e67dac/showcase-hdri.png"><img src="runs/pr-214/e0e67dac/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-214/e0e67dac/mountain-forest.png"><img src="runs/pr-214/e0e67dac/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (19 s) | <a href="runs/pr-214/e0e67dac/rain-third-person.png"><img src="runs/pr-214/e0e67dac/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (19 s) | <a href="runs/pr-214/e0e67dac/snowfall.png"><img src="runs/pr-214/e0e67dac/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (19 s) | <a href="runs/pr-214/e0e67dac/storm-lightning.png"><img src="runs/pr-214/e0e67dac/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (12 s) | <a href="runs/pr-214/e0e67dac/procedural-village.png"><img src="runs/pr-214/e0e67dac/procedural-village.png" width="320" alt="procedural-village"></a> |
| `horizon` — Streamed terrain with the CDLOD far field to the geometric horizon on a curved planet, from 1.7 km up (R27.2) | ok (58 s) | <a href="runs/pr-214/e0e67dac/horizon.png"><img src="runs/pr-214/e0e67dac/horizon.png" width="320" alt="horizon"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (30 s) | <a href="runs/pr-214/e0e67dac/terrain-edits.png"><img src="runs/pr-214/e0e67dac/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-214/e0e67dac/season-spring.png"><img src="runs/pr-214/e0e67dac/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (21 s) | <a href="runs/pr-214/e0e67dac/season-summer.png"><img src="runs/pr-214/e0e67dac/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | bad capture: mean luma 127.4 < 129: underexposed (23 s) | — |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (25 s) | <a href="runs/pr-214/e0e67dac/season-winter.png"><img src="runs/pr-214/e0e67dac/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (27 s) | <a href="runs/pr-214/e0e67dac/scatter-curves.png"><img src="runs/pr-214/e0e67dac/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## master @ `5d177347` — 2026-11-29 22:03 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46312600434) · ref `master` · commit [`5d177347`](https://github.com/quat3d/quat-3d/commit/5d1773473709f5c5eca16626fcfd2c858cb9b8f7)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/master/5d177347/showcase-editor.png"><img src="runs/master/5d177347/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/master/5d177347/editor-inspector.png"><img src="runs/master/5d177347/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/master/5d177347/showcase.png"><img src="runs/master/5d177347/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (56 s) | <a href="runs/master/5d177347/terrain.png"><img src="runs/master/5d177347/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (44 s) | <a href="runs/master/5d177347/physics.png"><img src="runs/master/5d177347/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (165 s) | <a href="runs/master/5d177347/cinematic.png"><img src="runs/master/5d177347/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (15 s) | <a href="runs/master/5d177347/sunrise.png"><img src="runs/master/5d177347/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/master/5d177347/noon.png"><img src="runs/master/5d177347/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (15 s) | <a href="runs/master/5d177347/sunset.png"><img src="runs/master/5d177347/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (14 s) | <a href="runs/master/5d177347/twilight.png"><img src="runs/master/5d177347/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (26 s) | <a href="runs/master/5d177347/night.png"><img src="runs/master/5d177347/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/master/5d177347/editor-time-of-day.png"><img src="runs/master/5d177347/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/master/5d177347/showcase-hdri.png"><img src="runs/master/5d177347/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/master/5d177347/mountain-forest.png"><img src="runs/master/5d177347/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (19 s) | <a href="runs/master/5d177347/rain-third-person.png"><img src="runs/master/5d177347/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (19 s) | <a href="runs/master/5d177347/snowfall.png"><img src="runs/master/5d177347/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (19 s) | <a href="runs/master/5d177347/storm-lightning.png"><img src="runs/master/5d177347/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (11 s) | <a href="runs/master/5d177347/procedural-village.png"><img src="runs/master/5d177347/procedural-village.png" width="320" alt="procedural-village"></a> |
| `horizon` — Streamed terrain with the CDLOD far field to the geometric horizon on a curved planet, from 1.7 km up (R27.2) | ok (59 s) | <a href="runs/master/5d177347/horizon.png"><img src="runs/master/5d177347/horizon.png" width="320" alt="horizon"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (30 s) | <a href="runs/master/5d177347/terrain-edits.png"><img src="runs/master/5d177347/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (25 s) | <a href="runs/master/5d177347/season-spring.png"><img src="runs/master/5d177347/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (21 s) | <a href="runs/master/5d177347/season-summer.png"><img src="runs/master/5d177347/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (23 s) | <a href="runs/master/5d177347/season-autumn.png"><img src="runs/master/5d177347/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (24 s) | <a href="runs/master/5d177347/season-winter.png"><img src="runs/master/5d177347/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (27 s) | <a href="runs/master/5d177347/scatter-curves.png"><img src="runs/master/5d177347/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## master @ `994c0c9f` — 2026-11-29 21:35 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46309904527) · ref `master` · commit [`994c0c9f`](https://github.com/quat3d/quat-3d/commit/994c0c9fb497dcfab91c803662af9442a9f8f303)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/master/994c0c9f/showcase-editor.png"><img src="runs/master/994c0c9f/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/master/994c0c9f/editor-inspector.png"><img src="runs/master/994c0c9f/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (15 s) | <a href="runs/master/994c0c9f/showcase.png"><img src="runs/master/994c0c9f/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (56 s) | <a href="runs/master/994c0c9f/terrain.png"><img src="runs/master/994c0c9f/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (43 s) | <a href="runs/master/994c0c9f/physics.png"><img src="runs/master/994c0c9f/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/master/994c0c9f/cinematic.png"><img src="runs/master/994c0c9f/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (15 s) | <a href="runs/master/994c0c9f/sunrise.png"><img src="runs/master/994c0c9f/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/master/994c0c9f/noon.png"><img src="runs/master/994c0c9f/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/master/994c0c9f/sunset.png"><img src="runs/master/994c0c9f/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/master/994c0c9f/twilight.png"><img src="runs/master/994c0c9f/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (26 s) | <a href="runs/master/994c0c9f/night.png"><img src="runs/master/994c0c9f/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/master/994c0c9f/editor-time-of-day.png"><img src="runs/master/994c0c9f/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/master/994c0c9f/showcase-hdri.png"><img src="runs/master/994c0c9f/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/master/994c0c9f/mountain-forest.png"><img src="runs/master/994c0c9f/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (19 s) | <a href="runs/master/994c0c9f/rain-third-person.png"><img src="runs/master/994c0c9f/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (19 s) | <a href="runs/master/994c0c9f/snowfall.png"><img src="runs/master/994c0c9f/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (18 s) | <a href="runs/master/994c0c9f/storm-lightning.png"><img src="runs/master/994c0c9f/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (11 s) | <a href="runs/master/994c0c9f/procedural-village.png"><img src="runs/master/994c0c9f/procedural-village.png" width="320" alt="procedural-village"></a> |
| `horizon` — Streamed terrain with the CDLOD far field to the geometric horizon on a curved planet, from 1.7 km up (R27.2) | ok (59 s) | <a href="runs/master/994c0c9f/horizon.png"><img src="runs/master/994c0c9f/horizon.png" width="320" alt="horizon"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (30 s) | <a href="runs/master/994c0c9f/terrain-edits.png"><img src="runs/master/994c0c9f/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (24 s) | <a href="runs/master/994c0c9f/season-spring.png"><img src="runs/master/994c0c9f/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (22 s) | <a href="runs/master/994c0c9f/season-summer.png"><img src="runs/master/994c0c9f/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (23 s) | <a href="runs/master/994c0c9f/season-autumn.png"><img src="runs/master/994c0c9f/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (25 s) | <a href="runs/master/994c0c9f/season-winter.png"><img src="runs/master/994c0c9f/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (27 s) | <a href="runs/master/994c0c9f/scatter-curves.png"><img src="runs/master/994c0c9f/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-145 @ `42ad1e0b` — 2026-11-29 21:09 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46306706628) · ref `feat/r13-3-clouds-v2` · commit [`42ad1e0b`](https://github.com/quat3d/quat-3d/commit/42ad1e0b80b6667b29cbd2069a9cd1f15ebde974)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (19 s) | <a href="runs/pr-145/42ad1e0b/showcase-editor.png"><img src="runs/pr-145/42ad1e0b/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (15 s) | <a href="runs/pr-145/42ad1e0b/editor-inspector.png"><img src="runs/pr-145/42ad1e0b/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (21 s) | <a href="runs/pr-145/42ad1e0b/showcase.png"><img src="runs/pr-145/42ad1e0b/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (68 s) | <a href="runs/pr-145/42ad1e0b/terrain.png"><img src="runs/pr-145/42ad1e0b/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (60 s) | <a href="runs/pr-145/42ad1e0b/physics.png"><img src="runs/pr-145/42ad1e0b/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (166 s) | <a href="runs/pr-145/42ad1e0b/cinematic.png"><img src="runs/pr-145/42ad1e0b/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (21 s) | <a href="runs/pr-145/42ad1e0b/sunrise.png"><img src="runs/pr-145/42ad1e0b/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (20 s) | <a href="runs/pr-145/42ad1e0b/noon.png"><img src="runs/pr-145/42ad1e0b/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (21 s) | <a href="runs/pr-145/42ad1e0b/sunset.png"><img src="runs/pr-145/42ad1e0b/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (20 s) | <a href="runs/pr-145/42ad1e0b/twilight.png"><img src="runs/pr-145/42ad1e0b/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (28 s) | <a href="runs/pr-145/42ad1e0b/night.png"><img src="runs/pr-145/42ad1e0b/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (15 s) | <a href="runs/pr-145/42ad1e0b/editor-time-of-day.png"><img src="runs/pr-145/42ad1e0b/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-145/42ad1e0b/showcase-hdri.png"><img src="runs/pr-145/42ad1e0b/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (33 s) | <a href="runs/pr-145/42ad1e0b/mountain-forest.png"><img src="runs/pr-145/42ad1e0b/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `clouds-clear` — Clouds v2: clear sky, fair-weather cumuli under cirrus | ok (27 s) | <a href="runs/pr-145/42ad1e0b/clouds-clear.png"><img src="runs/pr-145/42ad1e0b/clouds-clear.png" width="320" alt="clouds-clear"></a> |
| `clouds-cumulus` — Clouds v2: a cumulus field | ok (32 s) | <a href="runs/pr-145/42ad1e0b/clouds-cumulus.png"><img src="runs/pr-145/42ad1e0b/clouds-cumulus.png" width="320" alt="clouds-cumulus"></a> |
| `clouds-overcast` — Clouds v2: overcast stratocumulus deck | ok (40 s) | <a href="runs/pr-145/42ad1e0b/clouds-overcast.png"><img src="runs/pr-145/42ad1e0b/clouds-overcast.png" width="320" alt="clouds-overcast"></a> |
| `clouds-sunset` — Clouds v2: cumulus at sunset (world clock) | ok (33 s) | <a href="runs/pr-145/42ad1e0b/clouds-sunset.png"><img src="runs/pr-145/42ad1e0b/clouds-sunset.png" width="320" alt="clouds-sunset"></a> |
| `clouds-inside-layer` — Clouds v2: inside the top of an overcast stratocumulus deck (camera at 2.3 km) | ok (58 s) | <a href="runs/pr-145/42ad1e0b/clouds-inside-layer.png"><img src="runs/pr-145/42ad1e0b/clouds-inside-layer.png" width="320" alt="clouds-inside-layer"></a> |
| `foggy-valley` — Volumetric fog: a foggy valley in the mountain scene at sunrise | ok (31 s) | <a href="runs/pr-145/42ad1e0b/foggy-valley.png"><img src="runs/pr-145/42ad1e0b/foggy-valley.png" width="320" alt="foggy-valley"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (24 s) | <a href="runs/pr-145/42ad1e0b/rain-third-person.png"><img src="runs/pr-145/42ad1e0b/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (23 s) | <a href="runs/pr-145/42ad1e0b/snowfall.png"><img src="runs/pr-145/42ad1e0b/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (23 s) | <a href="runs/pr-145/42ad1e0b/storm-lightning.png"><img src="runs/pr-145/42ad1e0b/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (18 s) | <a href="runs/pr-145/42ad1e0b/procedural-village.png"><img src="runs/pr-145/42ad1e0b/procedural-village.png" width="320" alt="procedural-village"></a> |
| `horizon` — Streamed terrain with the CDLOD far field to the geometric horizon on a curved planet, from 1.7 km up (R27.2) | ok (67 s) | <a href="runs/pr-145/42ad1e0b/horizon.png"><img src="runs/pr-145/42ad1e0b/horizon.png" width="320" alt="horizon"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (40 s) | <a href="runs/pr-145/42ad1e0b/terrain-edits.png"><img src="runs/pr-145/42ad1e0b/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (30 s) | <a href="runs/pr-145/42ad1e0b/season-spring.png"><img src="runs/pr-145/42ad1e0b/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (22 s) | <a href="runs/pr-145/42ad1e0b/season-summer.png"><img src="runs/pr-145/42ad1e0b/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (30 s) | <a href="runs/pr-145/42ad1e0b/season-autumn.png"><img src="runs/pr-145/42ad1e0b/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (33 s) | <a href="runs/pr-145/42ad1e0b/season-winter.png"><img src="runs/pr-145/42ad1e0b/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (29 s) | <a href="runs/pr-145/42ad1e0b/scatter-curves.png"><img src="runs/pr-145/42ad1e0b/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-150 @ `ea28cb15` — 2026-11-29 21:08 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46306296500) · ref `feat/terrain-materials` · commit [`ea28cb15`](https://github.com/quat3d/quat-3d/commit/ea28cb15ba6f289a25bbfa891e8a43f3ffe71569)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-150/ea28cb15/showcase-editor.png"><img src="runs/pr-150/ea28cb15/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/pr-150/ea28cb15/editor-inspector.png"><img src="runs/pr-150/ea28cb15/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (12 s) | <a href="runs/pr-150/ea28cb15/showcase.png"><img src="runs/pr-150/ea28cb15/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (96 s) | <a href="runs/pr-150/ea28cb15/terrain.png"><img src="runs/pr-150/ea28cb15/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (32 s) | <a href="runs/pr-150/ea28cb15/physics.png"><img src="runs/pr-150/ea28cb15/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (131 s) | <a href="runs/pr-150/ea28cb15/cinematic.png"><img src="runs/pr-150/ea28cb15/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-150/ea28cb15/sunrise.png"><img src="runs/pr-150/ea28cb15/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (11 s) | <a href="runs/pr-150/ea28cb15/noon.png"><img src="runs/pr-150/ea28cb15/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (11 s) | <a href="runs/pr-150/ea28cb15/sunset.png"><img src="runs/pr-150/ea28cb15/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (11 s) | <a href="runs/pr-150/ea28cb15/twilight.png"><img src="runs/pr-150/ea28cb15/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (42 s) | <a href="runs/pr-150/ea28cb15/night.png"><img src="runs/pr-150/ea28cb15/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (8 s) | <a href="runs/pr-150/ea28cb15/editor-time-of-day.png"><img src="runs/pr-150/ea28cb15/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (15 s) | <a href="runs/pr-150/ea28cb15/showcase-hdri.png"><img src="runs/pr-150/ea28cb15/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (43 s) | <a href="runs/pr-150/ea28cb15/mountain-forest.png"><img src="runs/pr-150/ea28cb15/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-materials` — Terrain materials (R26.1): meadow valley floor, scree and rock flanks, snow above the snowline, dirt in wet gullies, side-lit to show the normal detail; GPU grass | ok (72 s) | <a href="runs/pr-150/ea28cb15/terrain-materials.png"><img src="runs/pr-150/ea28cb15/terrain-materials.png" width="320" alt="terrain-materials"></a> |
| `terrain-forest` — Fir forest on forest-floor terrain (R26.1 + hashed alpha foliage R26.3) | ok (144 s) | <a href="runs/pr-150/ea28cb15/terrain-forest.png"><img src="runs/pr-150/ea28cb15/terrain-forest.png" width="320" alt="terrain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (15 s) | <a href="runs/pr-150/ea28cb15/rain-third-person.png"><img src="runs/pr-150/ea28cb15/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (15 s) | <a href="runs/pr-150/ea28cb15/snowfall.png"><img src="runs/pr-150/ea28cb15/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (15 s) | <a href="runs/pr-150/ea28cb15/storm-lightning.png"><img src="runs/pr-150/ea28cb15/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (9 s) | <a href="runs/pr-150/ea28cb15/procedural-village.png"><img src="runs/pr-150/ea28cb15/procedural-village.png" width="320" alt="procedural-village"></a> |
| `horizon` — Streamed terrain with the CDLOD far field to the geometric horizon on a curved planet, from 1.7 km up (R27.2) | ok (92 s) | <a href="runs/pr-150/ea28cb15/horizon.png"><img src="runs/pr-150/ea28cb15/horizon.png" width="320" alt="horizon"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (82 s) | <a href="runs/pr-150/ea28cb15/terrain-edits.png"><img src="runs/pr-150/ea28cb15/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (33 s) | <a href="runs/pr-150/ea28cb15/season-spring.png"><img src="runs/pr-150/ea28cb15/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (33 s) | <a href="runs/pr-150/ea28cb15/season-summer.png"><img src="runs/pr-150/ea28cb15/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (33 s) | <a href="runs/pr-150/ea28cb15/season-autumn.png"><img src="runs/pr-150/ea28cb15/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (34 s) | <a href="runs/pr-150/ea28cb15/season-winter.png"><img src="runs/pr-150/ea28cb15/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (22 s) | <a href="runs/pr-150/ea28cb15/scatter-curves.png"><img src="runs/pr-150/ea28cb15/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-245 @ `ae661ea1` — 2026-11-29 20:56 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46306604889) · ref `feat/pipeline-cache-76` · commit [`ae661ea1`](https://github.com/quat3d/quat-3d/commit/ae661ea1f2f8a38c832fe50870e17bae2052b261)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-245/ae661ea1/showcase-editor.png"><img src="runs/pr-245/ae661ea1/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-245/ae661ea1/editor-inspector.png"><img src="runs/pr-245/ae661ea1/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-245/ae661ea1/showcase.png"><img src="runs/pr-245/ae661ea1/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (59 s) | <a href="runs/pr-245/ae661ea1/terrain.png"><img src="runs/pr-245/ae661ea1/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (42 s) | <a href="runs/pr-245/ae661ea1/physics.png"><img src="runs/pr-245/ae661ea1/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (180 s) | <a href="runs/pr-245/ae661ea1/cinematic.png"><img src="runs/pr-245/ae661ea1/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (15 s) | <a href="runs/pr-245/ae661ea1/sunrise.png"><img src="runs/pr-245/ae661ea1/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-245/ae661ea1/noon.png"><img src="runs/pr-245/ae661ea1/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (15 s) | <a href="runs/pr-245/ae661ea1/sunset.png"><img src="runs/pr-245/ae661ea1/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-245/ae661ea1/twilight.png"><img src="runs/pr-245/ae661ea1/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (28 s) | <a href="runs/pr-245/ae661ea1/night.png"><img src="runs/pr-245/ae661ea1/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-245/ae661ea1/editor-time-of-day.png"><img src="runs/pr-245/ae661ea1/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (20 s) | <a href="runs/pr-245/ae661ea1/showcase-hdri.png"><img src="runs/pr-245/ae661ea1/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-245/ae661ea1/mountain-forest.png"><img src="runs/pr-245/ae661ea1/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (18 s) | <a href="runs/pr-245/ae661ea1/rain-third-person.png"><img src="runs/pr-245/ae661ea1/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (18 s) | <a href="runs/pr-245/ae661ea1/snowfall.png"><img src="runs/pr-245/ae661ea1/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (18 s) | <a href="runs/pr-245/ae661ea1/storm-lightning.png"><img src="runs/pr-245/ae661ea1/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (11 s) | <a href="runs/pr-245/ae661ea1/procedural-village.png"><img src="runs/pr-245/ae661ea1/procedural-village.png" width="320" alt="procedural-village"></a> |
| `horizon` — Streamed terrain with the CDLOD far field to the geometric horizon on a curved planet, from 1.7 km up (R27.2) | ok (66 s) | <a href="runs/pr-245/ae661ea1/horizon.png"><img src="runs/pr-245/ae661ea1/horizon.png" width="320" alt="horizon"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (31 s) | <a href="runs/pr-245/ae661ea1/terrain-edits.png"><img src="runs/pr-245/ae661ea1/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (26 s) | <a href="runs/pr-245/ae661ea1/season-spring.png"><img src="runs/pr-245/ae661ea1/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (24 s) | <a href="runs/pr-245/ae661ea1/season-summer.png"><img src="runs/pr-245/ae661ea1/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (25 s) | <a href="runs/pr-245/ae661ea1/season-autumn.png"><img src="runs/pr-245/ae661ea1/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (26 s) | <a href="runs/pr-245/ae661ea1/season-winter.png"><img src="runs/pr-245/ae661ea1/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (28 s) | <a href="runs/pr-245/ae661ea1/scatter-curves.png"><img src="runs/pr-245/ae661ea1/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## master @ `8b0074f7` — 2026-11-29 20:55 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46305247974) · ref `master` · commit [`8b0074f7`](https://github.com/quat3d/quat-3d/commit/8b0074f712ac751510da6e67e40a9f9950454a30)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/master/8b0074f7/showcase-editor.png"><img src="runs/master/8b0074f7/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/master/8b0074f7/editor-inspector.png"><img src="runs/master/8b0074f7/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/master/8b0074f7/showcase.png"><img src="runs/master/8b0074f7/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (56 s) | <a href="runs/master/8b0074f7/terrain.png"><img src="runs/master/8b0074f7/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (44 s) | <a href="runs/master/8b0074f7/physics.png"><img src="runs/master/8b0074f7/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (164 s) | <a href="runs/master/8b0074f7/cinematic.png"><img src="runs/master/8b0074f7/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (15 s) | <a href="runs/master/8b0074f7/sunrise.png"><img src="runs/master/8b0074f7/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/master/8b0074f7/noon.png"><img src="runs/master/8b0074f7/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (15 s) | <a href="runs/master/8b0074f7/sunset.png"><img src="runs/master/8b0074f7/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/master/8b0074f7/twilight.png"><img src="runs/master/8b0074f7/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/master/8b0074f7/night.png"><img src="runs/master/8b0074f7/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/master/8b0074f7/editor-time-of-day.png"><img src="runs/master/8b0074f7/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/master/8b0074f7/showcase-hdri.png"><img src="runs/master/8b0074f7/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/master/8b0074f7/mountain-forest.png"><img src="runs/master/8b0074f7/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (19 s) | <a href="runs/master/8b0074f7/rain-third-person.png"><img src="runs/master/8b0074f7/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (20 s) | <a href="runs/master/8b0074f7/snowfall.png"><img src="runs/master/8b0074f7/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (19 s) | <a href="runs/master/8b0074f7/storm-lightning.png"><img src="runs/master/8b0074f7/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (12 s) | <a href="runs/master/8b0074f7/procedural-village.png"><img src="runs/master/8b0074f7/procedural-village.png" width="320" alt="procedural-village"></a> |
| `horizon` — Streamed terrain with the CDLOD far field to the geometric horizon on a curved planet, from 1.7 km up (R27.2) | ok (59 s) | <a href="runs/master/8b0074f7/horizon.png"><img src="runs/master/8b0074f7/horizon.png" width="320" alt="horizon"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (30 s) | <a href="runs/master/8b0074f7/terrain-edits.png"><img src="runs/master/8b0074f7/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (24 s) | <a href="runs/master/8b0074f7/season-spring.png"><img src="runs/master/8b0074f7/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (21 s) | <a href="runs/master/8b0074f7/season-summer.png"><img src="runs/master/8b0074f7/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (23 s) | <a href="runs/master/8b0074f7/season-autumn.png"><img src="runs/master/8b0074f7/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (25 s) | <a href="runs/master/8b0074f7/season-winter.png"><img src="runs/master/8b0074f7/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (27 s) | <a href="runs/master/8b0074f7/scatter-curves.png"><img src="runs/master/8b0074f7/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-245 @ `70564d53` — 2026-11-29 20:18 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46301596207) · ref `feat/pipeline-cache-76` · commit [`70564d53`](https://github.com/quat3d/quat-3d/commit/70564d53cb3b10ca07a73c2c659cd22c3f138322)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-245/70564d53/showcase-editor.png"><img src="runs/pr-245/70564d53/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (13 s) | <a href="runs/pr-245/70564d53/editor-inspector.png"><img src="runs/pr-245/70564d53/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-245/70564d53/showcase.png"><img src="runs/pr-245/70564d53/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (75 s) | <a href="runs/pr-245/70564d53/terrain.png"><img src="runs/pr-245/70564d53/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (52 s) | <a href="runs/pr-245/70564d53/physics.png"><img src="runs/pr-245/70564d53/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (235 s) | <a href="runs/pr-245/70564d53/cinematic.png"><img src="runs/pr-245/70564d53/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (19 s) | <a href="runs/pr-245/70564d53/sunrise.png"><img src="runs/pr-245/70564d53/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/pr-245/70564d53/noon.png"><img src="runs/pr-245/70564d53/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (19 s) | <a href="runs/pr-245/70564d53/sunset.png"><img src="runs/pr-245/70564d53/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (17 s) | <a href="runs/pr-245/70564d53/twilight.png"><img src="runs/pr-245/70564d53/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (35 s) | <a href="runs/pr-245/70564d53/night.png"><img src="runs/pr-245/70564d53/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (13 s) | <a href="runs/pr-245/70564d53/editor-time-of-day.png"><img src="runs/pr-245/70564d53/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-245/70564d53/showcase-hdri.png"><img src="runs/pr-245/70564d53/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (36 s) | <a href="runs/pr-245/70564d53/mountain-forest.png"><img src="runs/pr-245/70564d53/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (23 s) | <a href="runs/pr-245/70564d53/rain-third-person.png"><img src="runs/pr-245/70564d53/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (24 s) | <a href="runs/pr-245/70564d53/snowfall.png"><img src="runs/pr-245/70564d53/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (23 s) | <a href="runs/pr-245/70564d53/storm-lightning.png"><img src="runs/pr-245/70564d53/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (14 s) | <a href="runs/pr-245/70564d53/procedural-village.png"><img src="runs/pr-245/70564d53/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (36 s) | <a href="runs/pr-245/70564d53/terrain-edits.png"><img src="runs/pr-245/70564d53/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (31 s) | <a href="runs/pr-245/70564d53/season-spring.png"><img src="runs/pr-245/70564d53/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (28 s) | <a href="runs/pr-245/70564d53/season-summer.png"><img src="runs/pr-245/70564d53/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (30 s) | <a href="runs/pr-245/70564d53/season-autumn.png"><img src="runs/pr-245/70564d53/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (31 s) | <a href="runs/pr-245/70564d53/season-winter.png"><img src="runs/pr-245/70564d53/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (38 s) | <a href="runs/pr-245/70564d53/scatter-curves.png"><img src="runs/pr-245/70564d53/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-250 @ `9659383b` — 2026-11-29 20:18 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46301446166) · ref `feat/s9-7-2-snapshot-hooks` · commit [`9659383b`](https://github.com/quat3d/quat-3d/commit/9659383bbd2c8fe6c49dc361f1d51b005467cb1d)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (16 s) | <a href="runs/pr-250/9659383b/showcase-editor.png"><img src="runs/pr-250/9659383b/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (13 s) | <a href="runs/pr-250/9659383b/editor-inspector.png"><img src="runs/pr-250/9659383b/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-250/9659383b/showcase.png"><img src="runs/pr-250/9659383b/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (76 s) | <a href="runs/pr-250/9659383b/terrain.png"><img src="runs/pr-250/9659383b/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (52 s) | <a href="runs/pr-250/9659383b/physics.png"><img src="runs/pr-250/9659383b/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (235 s) | <a href="runs/pr-250/9659383b/cinematic.png"><img src="runs/pr-250/9659383b/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (19 s) | <a href="runs/pr-250/9659383b/sunrise.png"><img src="runs/pr-250/9659383b/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/pr-250/9659383b/noon.png"><img src="runs/pr-250/9659383b/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/pr-250/9659383b/sunset.png"><img src="runs/pr-250/9659383b/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (16 s) | <a href="runs/pr-250/9659383b/twilight.png"><img src="runs/pr-250/9659383b/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (35 s) | <a href="runs/pr-250/9659383b/night.png"><img src="runs/pr-250/9659383b/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-250/9659383b/editor-time-of-day.png"><img src="runs/pr-250/9659383b/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (26 s) | <a href="runs/pr-250/9659383b/showcase-hdri.png"><img src="runs/pr-250/9659383b/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (37 s) | <a href="runs/pr-250/9659383b/mountain-forest.png"><img src="runs/pr-250/9659383b/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (24 s) | <a href="runs/pr-250/9659383b/rain-third-person.png"><img src="runs/pr-250/9659383b/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (23 s) | <a href="runs/pr-250/9659383b/snowfall.png"><img src="runs/pr-250/9659383b/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (23 s) | <a href="runs/pr-250/9659383b/storm-lightning.png"><img src="runs/pr-250/9659383b/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (14 s) | <a href="runs/pr-250/9659383b/procedural-village.png"><img src="runs/pr-250/9659383b/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (36 s) | <a href="runs/pr-250/9659383b/terrain-edits.png"><img src="runs/pr-250/9659383b/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (31 s) | <a href="runs/pr-250/9659383b/season-spring.png"><img src="runs/pr-250/9659383b/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (29 s) | <a href="runs/pr-250/9659383b/season-summer.png"><img src="runs/pr-250/9659383b/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (32 s) | <a href="runs/pr-250/9659383b/season-autumn.png"><img src="runs/pr-250/9659383b/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (32 s) | <a href="runs/pr-250/9659383b/season-winter.png"><img src="runs/pr-250/9659383b/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (36 s) | <a href="runs/pr-250/9659383b/scatter-curves.png"><img src="runs/pr-250/9659383b/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## master @ `c3208be1` — 2026-11-29 20:15 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46300534941) · ref `master` · commit [`c3208be1`](https://github.com/quat3d/quat-3d/commit/c3208be106dcaf1c4def6769a7967cacbe140d2a)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/master/c3208be1/showcase-editor.png"><img src="runs/master/c3208be1/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/master/c3208be1/editor-inspector.png"><img src="runs/master/c3208be1/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/master/c3208be1/showcase.png"><img src="runs/master/c3208be1/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (60 s) | <a href="runs/master/c3208be1/terrain.png"><img src="runs/master/c3208be1/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (42 s) | <a href="runs/master/c3208be1/physics.png"><img src="runs/master/c3208be1/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (180 s) | <a href="runs/master/c3208be1/cinematic.png"><img src="runs/master/c3208be1/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (15 s) | <a href="runs/master/c3208be1/sunrise.png"><img src="runs/master/c3208be1/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/master/c3208be1/noon.png"><img src="runs/master/c3208be1/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/master/c3208be1/sunset.png"><img src="runs/master/c3208be1/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/master/c3208be1/twilight.png"><img src="runs/master/c3208be1/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (29 s) | <a href="runs/master/c3208be1/night.png"><img src="runs/master/c3208be1/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (11 s) | <a href="runs/master/c3208be1/editor-time-of-day.png"><img src="runs/master/c3208be1/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (20 s) | <a href="runs/master/c3208be1/showcase-hdri.png"><img src="runs/master/c3208be1/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (30 s) | <a href="runs/master/c3208be1/mountain-forest.png"><img src="runs/master/c3208be1/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (19 s) | <a href="runs/master/c3208be1/rain-third-person.png"><img src="runs/master/c3208be1/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (19 s) | <a href="runs/master/c3208be1/snowfall.png"><img src="runs/master/c3208be1/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (19 s) | <a href="runs/master/c3208be1/storm-lightning.png"><img src="runs/master/c3208be1/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (12 s) | <a href="runs/master/c3208be1/procedural-village.png"><img src="runs/master/c3208be1/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (30 s) | <a href="runs/master/c3208be1/terrain-edits.png"><img src="runs/master/c3208be1/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (25 s) | <a href="runs/master/c3208be1/season-spring.png"><img src="runs/master/c3208be1/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (23 s) | <a href="runs/master/c3208be1/season-summer.png"><img src="runs/master/c3208be1/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (25 s) | <a href="runs/master/c3208be1/season-autumn.png"><img src="runs/master/c3208be1/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (25 s) | <a href="runs/master/c3208be1/season-winter.png"><img src="runs/master/c3208be1/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (29 s) | <a href="runs/master/c3208be1/scatter-curves.png"><img src="runs/master/c3208be1/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-240 @ `f057fd53` — 2026-11-29 20:14 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46300643550) · ref `dependabot/github_actions/github-actions-c4772ddb69` · commit [`f057fd53`](https://github.com/quat3d/quat-3d/commit/f057fd53c2e24c7ec8a9d2aeac88ae04398004bd)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-240/f057fd53/showcase-editor.png"><img src="runs/pr-240/f057fd53/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-240/f057fd53/editor-inspector.png"><img src="runs/pr-240/f057fd53/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-240/f057fd53/showcase.png"><img src="runs/pr-240/f057fd53/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (60 s) | <a href="runs/pr-240/f057fd53/terrain.png"><img src="runs/pr-240/f057fd53/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (42 s) | <a href="runs/pr-240/f057fd53/physics.png"><img src="runs/pr-240/f057fd53/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (181 s) | <a href="runs/pr-240/f057fd53/cinematic.png"><img src="runs/pr-240/f057fd53/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (15 s) | <a href="runs/pr-240/f057fd53/sunrise.png"><img src="runs/pr-240/f057fd53/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (15 s) | <a href="runs/pr-240/f057fd53/noon.png"><img src="runs/pr-240/f057fd53/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (15 s) | <a href="runs/pr-240/f057fd53/sunset.png"><img src="runs/pr-240/f057fd53/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (14 s) | <a href="runs/pr-240/f057fd53/twilight.png"><img src="runs/pr-240/f057fd53/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (28 s) | <a href="runs/pr-240/f057fd53/night.png"><img src="runs/pr-240/f057fd53/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-240/f057fd53/editor-time-of-day.png"><img src="runs/pr-240/f057fd53/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (20 s) | <a href="runs/pr-240/f057fd53/showcase-hdri.png"><img src="runs/pr-240/f057fd53/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (30 s) | <a href="runs/pr-240/f057fd53/mountain-forest.png"><img src="runs/pr-240/f057fd53/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (19 s) | <a href="runs/pr-240/f057fd53/rain-third-person.png"><img src="runs/pr-240/f057fd53/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (19 s) | <a href="runs/pr-240/f057fd53/snowfall.png"><img src="runs/pr-240/f057fd53/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (19 s) | <a href="runs/pr-240/f057fd53/storm-lightning.png"><img src="runs/pr-240/f057fd53/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (12 s) | <a href="runs/pr-240/f057fd53/procedural-village.png"><img src="runs/pr-240/f057fd53/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (30 s) | <a href="runs/pr-240/f057fd53/terrain-edits.png"><img src="runs/pr-240/f057fd53/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (25 s) | <a href="runs/pr-240/f057fd53/season-spring.png"><img src="runs/pr-240/f057fd53/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (23 s) | <a href="runs/pr-240/f057fd53/season-summer.png"><img src="runs/pr-240/f057fd53/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (24 s) | <a href="runs/pr-240/f057fd53/season-autumn.png"><img src="runs/pr-240/f057fd53/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (26 s) | <a href="runs/pr-240/f057fd53/season-winter.png"><img src="runs/pr-240/f057fd53/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (29 s) | <a href="runs/pr-240/f057fd53/scatter-curves.png"><img src="runs/pr-240/f057fd53/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-145 @ `b43dd090` — 2026-11-29 18:52 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46291899142) · ref `feat/r13-3-clouds-v2` · commit [`b43dd090`](https://github.com/quat3d/quat-3d/commit/b43dd090cc2b0d2c2da95b9bfb851d95330a2fdf)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (16 s) | <a href="runs/pr-145/b43dd090/showcase-editor.png"><img src="runs/pr-145/b43dd090/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (14 s) | <a href="runs/pr-145/b43dd090/editor-inspector.png"><img src="runs/pr-145/b43dd090/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (21 s) | <a href="runs/pr-145/b43dd090/showcase.png"><img src="runs/pr-145/b43dd090/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (69 s) | <a href="runs/pr-145/b43dd090/terrain.png"><img src="runs/pr-145/b43dd090/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (62 s) | <a href="runs/pr-145/b43dd090/physics.png"><img src="runs/pr-145/b43dd090/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (165 s) | <a href="runs/pr-145/b43dd090/cinematic.png"><img src="runs/pr-145/b43dd090/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (21 s) | <a href="runs/pr-145/b43dd090/sunrise.png"><img src="runs/pr-145/b43dd090/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (21 s) | <a href="runs/pr-145/b43dd090/noon.png"><img src="runs/pr-145/b43dd090/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (21 s) | <a href="runs/pr-145/b43dd090/sunset.png"><img src="runs/pr-145/b43dd090/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (19 s) | <a href="runs/pr-145/b43dd090/twilight.png"><img src="runs/pr-145/b43dd090/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (27 s) | <a href="runs/pr-145/b43dd090/night.png"><img src="runs/pr-145/b43dd090/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (15 s) | <a href="runs/pr-145/b43dd090/editor-time-of-day.png"><img src="runs/pr-145/b43dd090/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-145/b43dd090/showcase-hdri.png"><img src="runs/pr-145/b43dd090/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (33 s) | <a href="runs/pr-145/b43dd090/mountain-forest.png"><img src="runs/pr-145/b43dd090/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `clouds-clear` — Clouds v2: clear sky, fair-weather cumuli under cirrus | ok (27 s) | <a href="runs/pr-145/b43dd090/clouds-clear.png"><img src="runs/pr-145/b43dd090/clouds-clear.png" width="320" alt="clouds-clear"></a> |
| `clouds-cumulus` — Clouds v2: a cumulus field | ok (32 s) | <a href="runs/pr-145/b43dd090/clouds-cumulus.png"><img src="runs/pr-145/b43dd090/clouds-cumulus.png" width="320" alt="clouds-cumulus"></a> |
| `clouds-overcast` — Clouds v2: overcast stratocumulus deck | ok (40 s) | <a href="runs/pr-145/b43dd090/clouds-overcast.png"><img src="runs/pr-145/b43dd090/clouds-overcast.png" width="320" alt="clouds-overcast"></a> |
| `clouds-sunset` — Clouds v2: cumulus at sunset (world clock) | ok (32 s) | <a href="runs/pr-145/b43dd090/clouds-sunset.png"><img src="runs/pr-145/b43dd090/clouds-sunset.png" width="320" alt="clouds-sunset"></a> |
| `clouds-inside-layer` — Clouds v2: inside the top of an overcast stratocumulus deck (camera at 2.3 km) | ok (59 s) | <a href="runs/pr-145/b43dd090/clouds-inside-layer.png"><img src="runs/pr-145/b43dd090/clouds-inside-layer.png" width="320" alt="clouds-inside-layer"></a> |
| `foggy-valley` — Volumetric fog: a foggy valley in the mountain scene at sunrise | ok (31 s) | <a href="runs/pr-145/b43dd090/foggy-valley.png"><img src="runs/pr-145/b43dd090/foggy-valley.png" width="320" alt="foggy-valley"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (23 s) | <a href="runs/pr-145/b43dd090/rain-third-person.png"><img src="runs/pr-145/b43dd090/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (23 s) | <a href="runs/pr-145/b43dd090/snowfall.png"><img src="runs/pr-145/b43dd090/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (23 s) | <a href="runs/pr-145/b43dd090/storm-lightning.png"><img src="runs/pr-145/b43dd090/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (18 s) | <a href="runs/pr-145/b43dd090/procedural-village.png"><img src="runs/pr-145/b43dd090/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (39 s) | <a href="runs/pr-145/b43dd090/terrain-edits.png"><img src="runs/pr-145/b43dd090/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (30 s) | <a href="runs/pr-145/b43dd090/season-spring.png"><img src="runs/pr-145/b43dd090/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (21 s) | <a href="runs/pr-145/b43dd090/season-summer.png"><img src="runs/pr-145/b43dd090/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (30 s) | <a href="runs/pr-145/b43dd090/season-autumn.png"><img src="runs/pr-145/b43dd090/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (32 s) | <a href="runs/pr-145/b43dd090/season-winter.png"><img src="runs/pr-145/b43dd090/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (29 s) | <a href="runs/pr-145/b43dd090/scatter-curves.png"><img src="runs/pr-145/b43dd090/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-250 @ `e71ea4b1` — 2026-11-29 18:49 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46292676602) · ref `feat/s9-7-2-snapshot-hooks` · commit [`e71ea4b1`](https://github.com/quat3d/quat-3d/commit/e71ea4b1277769038053419927b7b0a686b4ddb7)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (13 s) | <a href="runs/pr-250/e71ea4b1/showcase-editor.png"><img src="runs/pr-250/e71ea4b1/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (11 s) | <a href="runs/pr-250/e71ea4b1/editor-inspector.png"><img src="runs/pr-250/e71ea4b1/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (16 s) | <a href="runs/pr-250/e71ea4b1/showcase.png"><img src="runs/pr-250/e71ea4b1/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (63 s) | <a href="runs/pr-250/e71ea4b1/terrain.png"><img src="runs/pr-250/e71ea4b1/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (49 s) | <a href="runs/pr-250/e71ea4b1/physics.png"><img src="runs/pr-250/e71ea4b1/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (178 s) | <a href="runs/pr-250/e71ea4b1/cinematic.png"><img src="runs/pr-250/e71ea4b1/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (17 s) | <a href="runs/pr-250/e71ea4b1/sunrise.png"><img src="runs/pr-250/e71ea4b1/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (16 s) | <a href="runs/pr-250/e71ea4b1/noon.png"><img src="runs/pr-250/e71ea4b1/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (16 s) | <a href="runs/pr-250/e71ea4b1/sunset.png"><img src="runs/pr-250/e71ea4b1/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (15 s) | <a href="runs/pr-250/e71ea4b1/twilight.png"><img src="runs/pr-250/e71ea4b1/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (29 s) | <a href="runs/pr-250/e71ea4b1/night.png"><img src="runs/pr-250/e71ea4b1/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (11 s) | <a href="runs/pr-250/e71ea4b1/editor-time-of-day.png"><img src="runs/pr-250/e71ea4b1/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (21 s) | <a href="runs/pr-250/e71ea4b1/showcase-hdri.png"><img src="runs/pr-250/e71ea4b1/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (31 s) | <a href="runs/pr-250/e71ea4b1/mountain-forest.png"><img src="runs/pr-250/e71ea4b1/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (21 s) | <a href="runs/pr-250/e71ea4b1/rain-third-person.png"><img src="runs/pr-250/e71ea4b1/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (22 s) | <a href="runs/pr-250/e71ea4b1/snowfall.png"><img src="runs/pr-250/e71ea4b1/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (21 s) | <a href="runs/pr-250/e71ea4b1/storm-lightning.png"><img src="runs/pr-250/e71ea4b1/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (13 s) | <a href="runs/pr-250/e71ea4b1/procedural-village.png"><img src="runs/pr-250/e71ea4b1/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (31 s) | <a href="runs/pr-250/e71ea4b1/terrain-edits.png"><img src="runs/pr-250/e71ea4b1/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (26 s) | <a href="runs/pr-250/e71ea4b1/season-spring.png"><img src="runs/pr-250/e71ea4b1/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (23 s) | <a href="runs/pr-250/e71ea4b1/season-summer.png"><img src="runs/pr-250/e71ea4b1/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (24 s) | <a href="runs/pr-250/e71ea4b1/season-autumn.png"><img src="runs/pr-250/e71ea4b1/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (26 s) | <a href="runs/pr-250/e71ea4b1/season-winter.png"><img src="runs/pr-250/e71ea4b1/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (31 s) | <a href="runs/pr-250/e71ea4b1/scatter-curves.png"><img src="runs/pr-250/e71ea4b1/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## master @ `cdbae614` — 2026-11-29 18:40 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46290612894) · ref `master` · commit [`cdbae614`](https://github.com/quat3d/quat-3d/commit/cdbae61475977d2c5e226508e61341885a68b01f)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/master/cdbae614/showcase-editor.png"><img src="runs/master/cdbae614/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/master/cdbae614/editor-inspector.png"><img src="runs/master/cdbae614/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/master/cdbae614/showcase.png"><img src="runs/master/cdbae614/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/master/cdbae614/terrain.png"><img src="runs/master/cdbae614/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (42 s) | <a href="runs/master/cdbae614/physics.png"><img src="runs/master/cdbae614/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (164 s) | <a href="runs/master/cdbae614/cinematic.png"><img src="runs/master/cdbae614/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/master/cdbae614/sunrise.png"><img src="runs/master/cdbae614/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/master/cdbae614/noon.png"><img src="runs/master/cdbae614/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/master/cdbae614/sunset.png"><img src="runs/master/cdbae614/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/master/cdbae614/twilight.png"><img src="runs/master/cdbae614/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/master/cdbae614/night.png"><img src="runs/master/cdbae614/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/master/cdbae614/editor-time-of-day.png"><img src="runs/master/cdbae614/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/master/cdbae614/showcase-hdri.png"><img src="runs/master/cdbae614/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/master/cdbae614/mountain-forest.png"><img src="runs/master/cdbae614/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (19 s) | <a href="runs/master/cdbae614/rain-third-person.png"><img src="runs/master/cdbae614/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (19 s) | <a href="runs/master/cdbae614/snowfall.png"><img src="runs/master/cdbae614/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (19 s) | <a href="runs/master/cdbae614/storm-lightning.png"><img src="runs/master/cdbae614/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (11 s) | <a href="runs/master/cdbae614/procedural-village.png"><img src="runs/master/cdbae614/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (28 s) | <a href="runs/master/cdbae614/terrain-edits.png"><img src="runs/master/cdbae614/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (22 s) | <a href="runs/master/cdbae614/season-spring.png"><img src="runs/master/cdbae614/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (20 s) | <a href="runs/master/cdbae614/season-summer.png"><img src="runs/master/cdbae614/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (21 s) | <a href="runs/master/cdbae614/season-autumn.png"><img src="runs/master/cdbae614/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (23 s) | <a href="runs/master/cdbae614/season-winter.png"><img src="runs/master/cdbae614/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (26 s) | <a href="runs/master/cdbae614/scatter-curves.png"><img src="runs/master/cdbae614/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-183 @ `3d29336b` — 2026-11-29 18:38 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46292139319) · ref `feat/r26-2-terrain-cdlod` · commit [`3d29336b`](https://github.com/quat3d/quat-3d/commit/3d29336b81548c4086c9e57fce4e151ca2975a02)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-183/3d29336b/showcase-editor.png"><img src="runs/pr-183/3d29336b/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-183/3d29336b/editor-inspector.png"><img src="runs/pr-183/3d29336b/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-183/3d29336b/showcase.png"><img src="runs/pr-183/3d29336b/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (56 s) | <a href="runs/pr-183/3d29336b/terrain.png"><img src="runs/pr-183/3d29336b/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (43 s) | <a href="runs/pr-183/3d29336b/physics.png"><img src="runs/pr-183/3d29336b/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (164 s) | <a href="runs/pr-183/3d29336b/cinematic.png"><img src="runs/pr-183/3d29336b/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-183/3d29336b/sunrise.png"><img src="runs/pr-183/3d29336b/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-183/3d29336b/noon.png"><img src="runs/pr-183/3d29336b/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-183/3d29336b/sunset.png"><img src="runs/pr-183/3d29336b/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-183/3d29336b/twilight.png"><img src="runs/pr-183/3d29336b/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (27 s) | <a href="runs/pr-183/3d29336b/night.png"><img src="runs/pr-183/3d29336b/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-183/3d29336b/editor-time-of-day.png"><img src="runs/pr-183/3d29336b/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-183/3d29336b/showcase-hdri.png"><img src="runs/pr-183/3d29336b/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-183/3d29336b/mountain-forest.png"><img src="runs/pr-183/3d29336b/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (19 s) | <a href="runs/pr-183/3d29336b/rain-third-person.png"><img src="runs/pr-183/3d29336b/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (19 s) | <a href="runs/pr-183/3d29336b/snowfall.png"><img src="runs/pr-183/3d29336b/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (19 s) | <a href="runs/pr-183/3d29336b/storm-lightning.png"><img src="runs/pr-183/3d29336b/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (12 s) | <a href="runs/pr-183/3d29336b/procedural-village.png"><img src="runs/pr-183/3d29336b/procedural-village.png" width="320" alt="procedural-village"></a> |
| `horizon` — Streamed terrain with the CDLOD far field to the geometric horizon on a curved planet, from 1.7 km up (R27.2) | ok (59 s) | <a href="runs/pr-183/3d29336b/horizon.png"><img src="runs/pr-183/3d29336b/horizon.png" width="320" alt="horizon"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (30 s) | <a href="runs/pr-183/3d29336b/terrain-edits.png"><img src="runs/pr-183/3d29336b/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (25 s) | <a href="runs/pr-183/3d29336b/season-spring.png"><img src="runs/pr-183/3d29336b/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (21 s) | <a href="runs/pr-183/3d29336b/season-summer.png"><img src="runs/pr-183/3d29336b/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (23 s) | <a href="runs/pr-183/3d29336b/season-autumn.png"><img src="runs/pr-183/3d29336b/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (25 s) | <a href="runs/pr-183/3d29336b/season-winter.png"><img src="runs/pr-183/3d29336b/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (27 s) | <a href="runs/pr-183/3d29336b/scatter-curves.png"><img src="runs/pr-183/3d29336b/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-230 @ `b8433620` — 2026-11-29 18:25 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46291035837) · ref `feat/s9-7-lua-registration` · commit [`b8433620`](https://github.com/quat3d/quat-3d/commit/b84336205333b9a19c82555d2f6b232be6333eb5)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-230/b8433620/showcase-editor.png"><img src="runs/pr-230/b8433620/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-230/b8433620/editor-inspector.png"><img src="runs/pr-230/b8433620/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-230/b8433620/showcase.png"><img src="runs/pr-230/b8433620/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-230/b8433620/terrain.png"><img src="runs/pr-230/b8433620/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (43 s) | <a href="runs/pr-230/b8433620/physics.png"><img src="runs/pr-230/b8433620/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/pr-230/b8433620/cinematic.png"><img src="runs/pr-230/b8433620/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-230/b8433620/sunrise.png"><img src="runs/pr-230/b8433620/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-230/b8433620/noon.png"><img src="runs/pr-230/b8433620/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-230/b8433620/sunset.png"><img src="runs/pr-230/b8433620/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-230/b8433620/twilight.png"><img src="runs/pr-230/b8433620/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-230/b8433620/night.png"><img src="runs/pr-230/b8433620/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-230/b8433620/editor-time-of-day.png"><img src="runs/pr-230/b8433620/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-230/b8433620/showcase-hdri.png"><img src="runs/pr-230/b8433620/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-230/b8433620/mountain-forest.png"><img src="runs/pr-230/b8433620/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (18 s) | <a href="runs/pr-230/b8433620/rain-third-person.png"><img src="runs/pr-230/b8433620/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (19 s) | <a href="runs/pr-230/b8433620/snowfall.png"><img src="runs/pr-230/b8433620/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (18 s) | <a href="runs/pr-230/b8433620/storm-lightning.png"><img src="runs/pr-230/b8433620/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (11 s) | <a href="runs/pr-230/b8433620/procedural-village.png"><img src="runs/pr-230/b8433620/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (28 s) | <a href="runs/pr-230/b8433620/terrain-edits.png"><img src="runs/pr-230/b8433620/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (22 s) | <a href="runs/pr-230/b8433620/season-spring.png"><img src="runs/pr-230/b8433620/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (20 s) | <a href="runs/pr-230/b8433620/season-summer.png"><img src="runs/pr-230/b8433620/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (22 s) | <a href="runs/pr-230/b8433620/season-autumn.png"><img src="runs/pr-230/b8433620/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (22 s) | <a href="runs/pr-230/b8433620/season-winter.png"><img src="runs/pr-230/b8433620/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (25 s) | <a href="runs/pr-230/b8433620/scatter-curves.png"><img src="runs/pr-230/b8433620/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-239 @ `ea8965f7` — 2026-11-29 18:22 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46290786344) · ref `feat/editor-input-icon-235-236` · commit [`ea8965f7`](https://github.com/quat3d/quat-3d/commit/ea8965f7c58548abb5efc9a4ce91657af6d987b7)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-239/ea8965f7/showcase-editor.png"><img src="runs/pr-239/ea8965f7/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-239/ea8965f7/editor-inspector.png"><img src="runs/pr-239/ea8965f7/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-239/ea8965f7/showcase.png"><img src="runs/pr-239/ea8965f7/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-239/ea8965f7/terrain.png"><img src="runs/pr-239/ea8965f7/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (44 s) | <a href="runs/pr-239/ea8965f7/physics.png"><img src="runs/pr-239/ea8965f7/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (164 s) | <a href="runs/pr-239/ea8965f7/cinematic.png"><img src="runs/pr-239/ea8965f7/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-239/ea8965f7/sunrise.png"><img src="runs/pr-239/ea8965f7/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-239/ea8965f7/noon.png"><img src="runs/pr-239/ea8965f7/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-239/ea8965f7/sunset.png"><img src="runs/pr-239/ea8965f7/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-239/ea8965f7/twilight.png"><img src="runs/pr-239/ea8965f7/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-239/ea8965f7/night.png"><img src="runs/pr-239/ea8965f7/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-239/ea8965f7/editor-time-of-day.png"><img src="runs/pr-239/ea8965f7/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-239/ea8965f7/showcase-hdri.png"><img src="runs/pr-239/ea8965f7/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-239/ea8965f7/mountain-forest.png"><img src="runs/pr-239/ea8965f7/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (18 s) | <a href="runs/pr-239/ea8965f7/rain-third-person.png"><img src="runs/pr-239/ea8965f7/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (18 s) | <a href="runs/pr-239/ea8965f7/snowfall.png"><img src="runs/pr-239/ea8965f7/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (18 s) | <a href="runs/pr-239/ea8965f7/storm-lightning.png"><img src="runs/pr-239/ea8965f7/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (12 s) | <a href="runs/pr-239/ea8965f7/procedural-village.png"><img src="runs/pr-239/ea8965f7/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (28 s) | <a href="runs/pr-239/ea8965f7/terrain-edits.png"><img src="runs/pr-239/ea8965f7/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (22 s) | <a href="runs/pr-239/ea8965f7/season-spring.png"><img src="runs/pr-239/ea8965f7/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (19 s) | <a href="runs/pr-239/ea8965f7/season-summer.png"><img src="runs/pr-239/ea8965f7/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (21 s) | <a href="runs/pr-239/ea8965f7/season-autumn.png"><img src="runs/pr-239/ea8965f7/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (23 s) | <a href="runs/pr-239/ea8965f7/season-winter.png"><img src="runs/pr-239/ea8965f7/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (27 s) | <a href="runs/pr-239/ea8965f7/scatter-curves.png"><img src="runs/pr-239/ea8965f7/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-244 @ `fac309f0` — 2026-11-29 18:21 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46290727733) · ref `feat/ci-speed` · commit [`fac309f0`](https://github.com/quat3d/quat-3d/commit/fac309f06b5204572899c944d983e3512c47627c)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-244/fac309f0/showcase-editor.png"><img src="runs/pr-244/fac309f0/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-244/fac309f0/editor-inspector.png"><img src="runs/pr-244/fac309f0/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-244/fac309f0/showcase.png"><img src="runs/pr-244/fac309f0/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-244/fac309f0/terrain.png"><img src="runs/pr-244/fac309f0/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (43 s) | <a href="runs/pr-244/fac309f0/physics.png"><img src="runs/pr-244/fac309f0/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (164 s) | <a href="runs/pr-244/fac309f0/cinematic.png"><img src="runs/pr-244/fac309f0/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-244/fac309f0/sunrise.png"><img src="runs/pr-244/fac309f0/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-244/fac309f0/noon.png"><img src="runs/pr-244/fac309f0/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-244/fac309f0/sunset.png"><img src="runs/pr-244/fac309f0/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-244/fac309f0/twilight.png"><img src="runs/pr-244/fac309f0/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-244/fac309f0/night.png"><img src="runs/pr-244/fac309f0/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-244/fac309f0/editor-time-of-day.png"><img src="runs/pr-244/fac309f0/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-244/fac309f0/showcase-hdri.png"><img src="runs/pr-244/fac309f0/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-244/fac309f0/mountain-forest.png"><img src="runs/pr-244/fac309f0/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (19 s) | <a href="runs/pr-244/fac309f0/rain-third-person.png"><img src="runs/pr-244/fac309f0/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (19 s) | <a href="runs/pr-244/fac309f0/snowfall.png"><img src="runs/pr-244/fac309f0/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (19 s) | <a href="runs/pr-244/fac309f0/storm-lightning.png"><img src="runs/pr-244/fac309f0/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (12 s) | <a href="runs/pr-244/fac309f0/procedural-village.png"><img src="runs/pr-244/fac309f0/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (28 s) | <a href="runs/pr-244/fac309f0/terrain-edits.png"><img src="runs/pr-244/fac309f0/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (22 s) | <a href="runs/pr-244/fac309f0/season-spring.png"><img src="runs/pr-244/fac309f0/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (20 s) | <a href="runs/pr-244/fac309f0/season-summer.png"><img src="runs/pr-244/fac309f0/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (22 s) | <a href="runs/pr-244/fac309f0/season-autumn.png"><img src="runs/pr-244/fac309f0/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (23 s) | <a href="runs/pr-244/fac309f0/season-winter.png"><img src="runs/pr-244/fac309f0/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (27 s) | <a href="runs/pr-244/fac309f0/scatter-curves.png"><img src="runs/pr-244/fac309f0/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## master @ `8cbfa4d7` — 2026-11-29 17:56 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46287311766) · ref `master` · commit [`8cbfa4d7`](https://github.com/quat3d/quat-3d/commit/8cbfa4d776e60db34173c1aab81a1f3e87f62903)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/master/8cbfa4d7/showcase-editor.png"><img src="runs/master/8cbfa4d7/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (13 s) | <a href="runs/master/8cbfa4d7/editor-inspector.png"><img src="runs/master/8cbfa4d7/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/master/8cbfa4d7/showcase.png"><img src="runs/master/8cbfa4d7/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (68 s) | <a href="runs/master/8cbfa4d7/terrain.png"><img src="runs/master/8cbfa4d7/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (56 s) | <a href="runs/master/8cbfa4d7/physics.png"><img src="runs/master/8cbfa4d7/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (220 s) | <a href="runs/master/8cbfa4d7/cinematic.png"><img src="runs/master/8cbfa4d7/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/master/8cbfa4d7/sunrise.png"><img src="runs/master/8cbfa4d7/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/master/8cbfa4d7/noon.png"><img src="runs/master/8cbfa4d7/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/master/8cbfa4d7/sunset.png"><img src="runs/master/8cbfa4d7/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (17 s) | <a href="runs/master/8cbfa4d7/twilight.png"><img src="runs/master/8cbfa4d7/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (33 s) | <a href="runs/master/8cbfa4d7/night.png"><img src="runs/master/8cbfa4d7/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/master/8cbfa4d7/editor-time-of-day.png"><img src="runs/master/8cbfa4d7/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/master/8cbfa4d7/showcase-hdri.png"><img src="runs/master/8cbfa4d7/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (36 s) | <a href="runs/master/8cbfa4d7/mountain-forest.png"><img src="runs/master/8cbfa4d7/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (15 s) | <a href="runs/master/8cbfa4d7/procedural-village.png"><img src="runs/master/8cbfa4d7/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (37 s) | <a href="runs/master/8cbfa4d7/terrain-edits.png"><img src="runs/master/8cbfa4d7/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (30 s) | <a href="runs/master/8cbfa4d7/season-spring.png"><img src="runs/master/8cbfa4d7/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (28 s) | <a href="runs/master/8cbfa4d7/season-summer.png"><img src="runs/master/8cbfa4d7/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (29 s) | <a href="runs/master/8cbfa4d7/season-autumn.png"><img src="runs/master/8cbfa4d7/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (31 s) | <a href="runs/master/8cbfa4d7/season-winter.png"><img src="runs/master/8cbfa4d7/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (35 s) | <a href="runs/master/8cbfa4d7/scatter-curves.png"><img src="runs/master/8cbfa4d7/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-245 @ `139e210d` — 2026-11-29 17:56 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46290730733) · ref `feat/pipeline-cache-76` · commit [`139e210d`](https://github.com/quat3d/quat-3d/commit/139e210d354b197f67082f72852b5c0d70d415e9)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-245/139e210d/showcase-editor.png"><img src="runs/pr-245/139e210d/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/pr-245/139e210d/editor-inspector.png"><img src="runs/pr-245/139e210d/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-245/139e210d/showcase.png"><img src="runs/pr-245/139e210d/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (47 s) | <a href="runs/pr-245/139e210d/terrain.png"><img src="runs/pr-245/139e210d/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (33 s) | <a href="runs/pr-245/139e210d/physics.png"><img src="runs/pr-245/139e210d/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (131 s) | <a href="runs/pr-245/139e210d/cinematic.png"><img src="runs/pr-245/139e210d/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (11 s) | <a href="runs/pr-245/139e210d/sunrise.png"><img src="runs/pr-245/139e210d/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (11 s) | <a href="runs/pr-245/139e210d/noon.png"><img src="runs/pr-245/139e210d/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (11 s) | <a href="runs/pr-245/139e210d/sunset.png"><img src="runs/pr-245/139e210d/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (10 s) | <a href="runs/pr-245/139e210d/twilight.png"><img src="runs/pr-245/139e210d/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (23 s) | <a href="runs/pr-245/139e210d/night.png"><img src="runs/pr-245/139e210d/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (8 s) | <a href="runs/pr-245/139e210d/editor-time-of-day.png"><img src="runs/pr-245/139e210d/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (15 s) | <a href="runs/pr-245/139e210d/showcase-hdri.png"><img src="runs/pr-245/139e210d/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (23 s) | <a href="runs/pr-245/139e210d/mountain-forest.png"><img src="runs/pr-245/139e210d/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (23 s) | <a href="runs/pr-245/139e210d/terrain-edits.png"><img src="runs/pr-245/139e210d/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (20 s) | <a href="runs/pr-245/139e210d/season-spring.png"><img src="runs/pr-245/139e210d/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (18 s) | <a href="runs/pr-245/139e210d/season-summer.png"><img src="runs/pr-245/139e210d/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (20 s) | <a href="runs/pr-245/139e210d/season-autumn.png"><img src="runs/pr-245/139e210d/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (21 s) | <a href="runs/pr-245/139e210d/season-winter.png"><img src="runs/pr-245/139e210d/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (21 s) | <a href="runs/pr-245/139e210d/scatter-curves.png"><img src="runs/pr-245/139e210d/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-244 @ `19434fad` — 2026-11-29 17:21 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46285278707) · ref `feat/ci-speed` · commit [`19434fad`](https://github.com/quat3d/quat-3d/commit/19434fadf4743673dcae8927f86512f98251f2ac)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-244/19434fad/showcase-editor.png"><img src="runs/pr-244/19434fad/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-244/19434fad/editor-inspector.png"><img src="runs/pr-244/19434fad/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-244/19434fad/showcase.png"><img src="runs/pr-244/19434fad/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (56 s) | <a href="runs/pr-244/19434fad/terrain.png"><img src="runs/pr-244/19434fad/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (44 s) | <a href="runs/pr-244/19434fad/physics.png"><img src="runs/pr-244/19434fad/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (164 s) | <a href="runs/pr-244/19434fad/cinematic.png"><img src="runs/pr-244/19434fad/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-244/19434fad/sunrise.png"><img src="runs/pr-244/19434fad/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-244/19434fad/noon.png"><img src="runs/pr-244/19434fad/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-244/19434fad/sunset.png"><img src="runs/pr-244/19434fad/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-244/19434fad/twilight.png"><img src="runs/pr-244/19434fad/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (26 s) | <a href="runs/pr-244/19434fad/night.png"><img src="runs/pr-244/19434fad/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-244/19434fad/editor-time-of-day.png"><img src="runs/pr-244/19434fad/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-244/19434fad/showcase-hdri.png"><img src="runs/pr-244/19434fad/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-244/19434fad/mountain-forest.png"><img src="runs/pr-244/19434fad/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (11 s) | <a href="runs/pr-244/19434fad/procedural-village.png"><img src="runs/pr-244/19434fad/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (27 s) | <a href="runs/pr-244/19434fad/terrain-edits.png"><img src="runs/pr-244/19434fad/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-244/19434fad/season-spring.png"><img src="runs/pr-244/19434fad/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (21 s) | <a href="runs/pr-244/19434fad/season-summer.png"><img src="runs/pr-244/19434fad/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (22 s) | <a href="runs/pr-244/19434fad/season-autumn.png"><img src="runs/pr-244/19434fad/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (24 s) | <a href="runs/pr-244/19434fad/season-winter.png"><img src="runs/pr-244/19434fad/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (27 s) | <a href="runs/pr-244/19434fad/scatter-curves.png"><img src="runs/pr-244/19434fad/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-245 @ `bad39b41` — 2026-11-29 17:20 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46285280163) · ref `feat/pipeline-cache-76` · commit [`bad39b41`](https://github.com/quat3d/quat-3d/commit/bad39b41717995eca45ea26c3254b92b23c2038b)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-245/bad39b41/showcase-editor.png"><img src="runs/pr-245/bad39b41/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-245/bad39b41/editor-inspector.png"><img src="runs/pr-245/bad39b41/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-245/bad39b41/showcase.png"><img src="runs/pr-245/bad39b41/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-245/bad39b41/terrain.png"><img src="runs/pr-245/bad39b41/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (43 s) | <a href="runs/pr-245/bad39b41/physics.png"><img src="runs/pr-245/bad39b41/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/pr-245/bad39b41/cinematic.png"><img src="runs/pr-245/bad39b41/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-245/bad39b41/sunrise.png"><img src="runs/pr-245/bad39b41/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-245/bad39b41/noon.png"><img src="runs/pr-245/bad39b41/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-245/bad39b41/sunset.png"><img src="runs/pr-245/bad39b41/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-245/bad39b41/twilight.png"><img src="runs/pr-245/bad39b41/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-245/bad39b41/night.png"><img src="runs/pr-245/bad39b41/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-245/bad39b41/editor-time-of-day.png"><img src="runs/pr-245/bad39b41/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-245/bad39b41/showcase-hdri.png"><img src="runs/pr-245/bad39b41/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-245/bad39b41/mountain-forest.png"><img src="runs/pr-245/bad39b41/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (28 s) | <a href="runs/pr-245/bad39b41/terrain-edits.png"><img src="runs/pr-245/bad39b41/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-245/bad39b41/season-spring.png"><img src="runs/pr-245/bad39b41/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (21 s) | <a href="runs/pr-245/bad39b41/season-summer.png"><img src="runs/pr-245/bad39b41/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (22 s) | <a href="runs/pr-245/bad39b41/season-autumn.png"><img src="runs/pr-245/bad39b41/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (24 s) | <a href="runs/pr-245/bad39b41/season-winter.png"><img src="runs/pr-245/bad39b41/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (26 s) | <a href="runs/pr-245/bad39b41/scatter-curves.png"><img src="runs/pr-245/bad39b41/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-214 @ `75cee994` — 2026-11-29 16:36 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46278567577) · ref `feat/r22-2-1-exposure-key` · commit [`75cee994`](https://github.com/quat3d/quat-3d/commit/75cee99499993901629077f4459e114d11d1679a)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/pr-214/75cee994/showcase-editor.png"><img src="runs/pr-214/75cee994/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-214/75cee994/editor-inspector.png"><img src="runs/pr-214/75cee994/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-214/75cee994/showcase.png"><img src="runs/pr-214/75cee994/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (75 s) | <a href="runs/pr-214/75cee994/terrain.png"><img src="runs/pr-214/75cee994/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (51 s) | <a href="runs/pr-214/75cee994/physics.png"><img src="runs/pr-214/75cee994/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (235 s) | <a href="runs/pr-214/75cee994/cinematic.png"><img src="runs/pr-214/75cee994/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-214/75cee994/sunrise.png"><img src="runs/pr-214/75cee994/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/pr-214/75cee994/noon.png"><img src="runs/pr-214/75cee994/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/pr-214/75cee994/sunset.png"><img src="runs/pr-214/75cee994/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (16 s) | <a href="runs/pr-214/75cee994/twilight.png"><img src="runs/pr-214/75cee994/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (35 s) | <a href="runs/pr-214/75cee994/night.png"><img src="runs/pr-214/75cee994/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (13 s) | <a href="runs/pr-214/75cee994/editor-time-of-day.png"><img src="runs/pr-214/75cee994/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-214/75cee994/showcase-hdri.png"><img src="runs/pr-214/75cee994/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (37 s) | <a href="runs/pr-214/75cee994/mountain-forest.png"><img src="runs/pr-214/75cee994/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (14 s) | <a href="runs/pr-214/75cee994/procedural-village.png"><img src="runs/pr-214/75cee994/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (36 s) | <a href="runs/pr-214/75cee994/terrain-edits.png"><img src="runs/pr-214/75cee994/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (32 s) | <a href="runs/pr-214/75cee994/season-spring.png"><img src="runs/pr-214/75cee994/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (29 s) | <a href="runs/pr-214/75cee994/season-summer.png"><img src="runs/pr-214/75cee994/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (31 s) | <a href="runs/pr-214/75cee994/season-autumn.png"><img src="runs/pr-214/75cee994/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (33 s) | <a href="runs/pr-214/75cee994/season-winter.png"><img src="runs/pr-214/75cee994/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (36 s) | <a href="runs/pr-214/75cee994/scatter-curves.png"><img src="runs/pr-214/75cee994/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## master @ `eeace986` — 2026-11-29 16:26 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46275099580) · ref `master` · commit [`eeace986`](https://github.com/quat3d/quat-3d/commit/eeace98689b0d16dba47859455650135eacef27a)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/master/eeace986/showcase-editor.png"><img src="runs/master/eeace986/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (13 s) | <a href="runs/master/eeace986/editor-inspector.png"><img src="runs/master/eeace986/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/master/eeace986/showcase.png"><img src="runs/master/eeace986/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (73 s) | <a href="runs/master/eeace986/terrain.png"><img src="runs/master/eeace986/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (53 s) | <a href="runs/master/eeace986/physics.png"><img src="runs/master/eeace986/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (231 s) | <a href="runs/master/eeace986/cinematic.png"><img src="runs/master/eeace986/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (19 s) | <a href="runs/master/eeace986/sunrise.png"><img src="runs/master/eeace986/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/master/eeace986/noon.png"><img src="runs/master/eeace986/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/master/eeace986/sunset.png"><img src="runs/master/eeace986/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (17 s) | <a href="runs/master/eeace986/twilight.png"><img src="runs/master/eeace986/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (36 s) | <a href="runs/master/eeace986/night.png"><img src="runs/master/eeace986/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/master/eeace986/editor-time-of-day.png"><img src="runs/master/eeace986/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (25 s) | <a href="runs/master/eeace986/showcase-hdri.png"><img src="runs/master/eeace986/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (38 s) | <a href="runs/master/eeace986/mountain-forest.png"><img src="runs/master/eeace986/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (14 s) | <a href="runs/master/eeace986/procedural-village.png"><img src="runs/master/eeace986/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (37 s) | <a href="runs/master/eeace986/terrain-edits.png"><img src="runs/master/eeace986/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (33 s) | <a href="runs/master/eeace986/season-spring.png"><img src="runs/master/eeace986/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (30 s) | <a href="runs/master/eeace986/season-summer.png"><img src="runs/master/eeace986/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (31 s) | <a href="runs/master/eeace986/season-autumn.png"><img src="runs/master/eeace986/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (33 s) | <a href="runs/master/eeace986/season-winter.png"><img src="runs/master/eeace986/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (35 s) | <a href="runs/master/eeace986/scatter-curves.png"><img src="runs/master/eeace986/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-145 @ `1152d91b` — 2026-11-29 16:21 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46277959728) · ref `feat/r13-3-clouds-v2` · commit [`1152d91b`](https://github.com/quat3d/quat-3d/commit/1152d91bec9fc5edcbe5bdfd2da817e3a361eca2)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (16 s) | <a href="runs/pr-145/1152d91b/showcase-editor.png"><img src="runs/pr-145/1152d91b/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (15 s) | <a href="runs/pr-145/1152d91b/editor-inspector.png"><img src="runs/pr-145/1152d91b/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (21 s) | <a href="runs/pr-145/1152d91b/showcase.png"><img src="runs/pr-145/1152d91b/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (70 s) | <a href="runs/pr-145/1152d91b/terrain.png"><img src="runs/pr-145/1152d91b/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (62 s) | <a href="runs/pr-145/1152d91b/physics.png"><img src="runs/pr-145/1152d91b/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (166 s) | <a href="runs/pr-145/1152d91b/cinematic.png"><img src="runs/pr-145/1152d91b/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (21 s) | <a href="runs/pr-145/1152d91b/sunrise.png"><img src="runs/pr-145/1152d91b/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (20 s) | <a href="runs/pr-145/1152d91b/noon.png"><img src="runs/pr-145/1152d91b/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (21 s) | <a href="runs/pr-145/1152d91b/sunset.png"><img src="runs/pr-145/1152d91b/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (20 s) | <a href="runs/pr-145/1152d91b/twilight.png"><img src="runs/pr-145/1152d91b/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (27 s) | <a href="runs/pr-145/1152d91b/night.png"><img src="runs/pr-145/1152d91b/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (14 s) | <a href="runs/pr-145/1152d91b/editor-time-of-day.png"><img src="runs/pr-145/1152d91b/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-145/1152d91b/showcase-hdri.png"><img src="runs/pr-145/1152d91b/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (33 s) | <a href="runs/pr-145/1152d91b/mountain-forest.png"><img src="runs/pr-145/1152d91b/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `clouds-clear` — Clouds v2: clear sky, fair-weather cumuli under cirrus | ok (27 s) | <a href="runs/pr-145/1152d91b/clouds-clear.png"><img src="runs/pr-145/1152d91b/clouds-clear.png" width="320" alt="clouds-clear"></a> |
| `clouds-cumulus` — Clouds v2: a cumulus field | ok (31 s) | <a href="runs/pr-145/1152d91b/clouds-cumulus.png"><img src="runs/pr-145/1152d91b/clouds-cumulus.png" width="320" alt="clouds-cumulus"></a> |
| `clouds-overcast` — Clouds v2: overcast stratocumulus deck | ok (40 s) | <a href="runs/pr-145/1152d91b/clouds-overcast.png"><img src="runs/pr-145/1152d91b/clouds-overcast.png" width="320" alt="clouds-overcast"></a> |
| `clouds-sunset` — Clouds v2: cumulus at sunset (world clock) | ok (33 s) | <a href="runs/pr-145/1152d91b/clouds-sunset.png"><img src="runs/pr-145/1152d91b/clouds-sunset.png" width="320" alt="clouds-sunset"></a> |
| `clouds-inside-layer` — Clouds v2: inside the top of an overcast stratocumulus deck (camera at 2.3 km) | ok (60 s) | <a href="runs/pr-145/1152d91b/clouds-inside-layer.png"><img src="runs/pr-145/1152d91b/clouds-inside-layer.png" width="320" alt="clouds-inside-layer"></a> |
| `foggy-valley` — Volumetric fog: a foggy valley in the mountain scene at sunrise | ok (32 s) | <a href="runs/pr-145/1152d91b/foggy-valley.png"><img src="runs/pr-145/1152d91b/foggy-valley.png" width="320" alt="foggy-valley"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (18 s) | <a href="runs/pr-145/1152d91b/procedural-village.png"><img src="runs/pr-145/1152d91b/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (39 s) | <a href="runs/pr-145/1152d91b/terrain-edits.png"><img src="runs/pr-145/1152d91b/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (31 s) | <a href="runs/pr-145/1152d91b/season-spring.png"><img src="runs/pr-145/1152d91b/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (23 s) | <a href="runs/pr-145/1152d91b/season-summer.png"><img src="runs/pr-145/1152d91b/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (30 s) | <a href="runs/pr-145/1152d91b/season-autumn.png"><img src="runs/pr-145/1152d91b/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (33 s) | <a href="runs/pr-145/1152d91b/season-winter.png"><img src="runs/pr-145/1152d91b/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (31 s) | <a href="runs/pr-145/1152d91b/scatter-curves.png"><img src="runs/pr-145/1152d91b/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-169 @ `757df761` — 2026-11-29 16:20 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46275746757) · ref `feat/r13-2-precipitation` · commit [`757df761`](https://github.com/quat3d/quat-3d/commit/757df761be47078a037da0e5d4d507ed5f8dda66)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/pr-169/757df761/showcase-editor.png"><img src="runs/pr-169/757df761/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-169/757df761/editor-inspector.png"><img src="runs/pr-169/757df761/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-169/757df761/showcase.png"><img src="runs/pr-169/757df761/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (75 s) | <a href="runs/pr-169/757df761/terrain.png"><img src="runs/pr-169/757df761/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (51 s) | <a href="runs/pr-169/757df761/physics.png"><img src="runs/pr-169/757df761/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (234 s) | <a href="runs/pr-169/757df761/cinematic.png"><img src="runs/pr-169/757df761/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (19 s) | <a href="runs/pr-169/757df761/sunrise.png"><img src="runs/pr-169/757df761/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/pr-169/757df761/noon.png"><img src="runs/pr-169/757df761/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/pr-169/757df761/sunset.png"><img src="runs/pr-169/757df761/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (17 s) | <a href="runs/pr-169/757df761/twilight.png"><img src="runs/pr-169/757df761/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (35 s) | <a href="runs/pr-169/757df761/night.png"><img src="runs/pr-169/757df761/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-169/757df761/editor-time-of-day.png"><img src="runs/pr-169/757df761/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-169/757df761/showcase-hdri.png"><img src="runs/pr-169/757df761/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (37 s) | <a href="runs/pr-169/757df761/mountain-forest.png"><img src="runs/pr-169/757df761/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (23 s) | <a href="runs/pr-169/757df761/rain-third-person.png"><img src="runs/pr-169/757df761/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (23 s) | <a href="runs/pr-169/757df761/snowfall.png"><img src="runs/pr-169/757df761/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (23 s) | <a href="runs/pr-169/757df761/storm-lightning.png"><img src="runs/pr-169/757df761/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (14 s) | <a href="runs/pr-169/757df761/procedural-village.png"><img src="runs/pr-169/757df761/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (34 s) | <a href="runs/pr-169/757df761/terrain-edits.png"><img src="runs/pr-169/757df761/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (32 s) | <a href="runs/pr-169/757df761/season-spring.png"><img src="runs/pr-169/757df761/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (29 s) | <a href="runs/pr-169/757df761/season-summer.png"><img src="runs/pr-169/757df761/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (30 s) | <a href="runs/pr-169/757df761/season-autumn.png"><img src="runs/pr-169/757df761/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (31 s) | <a href="runs/pr-169/757df761/season-winter.png"><img src="runs/pr-169/757df761/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (37 s) | <a href="runs/pr-169/757df761/scatter-curves.png"><img src="runs/pr-169/757df761/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-216 @ `9bf869bc` — 2026-11-29 16:08 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46278472752) · ref `feat/release-v0.2.0` · commit [`9bf869bc`](https://github.com/quat3d/quat-3d/commit/9bf869bcd12d95146d69c4f212845edeb1327c54)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-216/9bf869bc/showcase-editor.png"><img src="runs/pr-216/9bf869bc/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-216/9bf869bc/editor-inspector.png"><img src="runs/pr-216/9bf869bc/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-216/9bf869bc/showcase.png"><img src="runs/pr-216/9bf869bc/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-216/9bf869bc/terrain.png"><img src="runs/pr-216/9bf869bc/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (42 s) | <a href="runs/pr-216/9bf869bc/physics.png"><img src="runs/pr-216/9bf869bc/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/pr-216/9bf869bc/cinematic.png"><img src="runs/pr-216/9bf869bc/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-216/9bf869bc/sunrise.png"><img src="runs/pr-216/9bf869bc/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-216/9bf869bc/noon.png"><img src="runs/pr-216/9bf869bc/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-216/9bf869bc/sunset.png"><img src="runs/pr-216/9bf869bc/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (12 s) | <a href="runs/pr-216/9bf869bc/twilight.png"><img src="runs/pr-216/9bf869bc/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-216/9bf869bc/night.png"><img src="runs/pr-216/9bf869bc/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-216/9bf869bc/editor-time-of-day.png"><img src="runs/pr-216/9bf869bc/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-216/9bf869bc/showcase-hdri.png"><img src="runs/pr-216/9bf869bc/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-216/9bf869bc/mountain-forest.png"><img src="runs/pr-216/9bf869bc/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (11 s) | <a href="runs/pr-216/9bf869bc/procedural-village.png"><img src="runs/pr-216/9bf869bc/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (27 s) | <a href="runs/pr-216/9bf869bc/terrain-edits.png"><img src="runs/pr-216/9bf869bc/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (22 s) | <a href="runs/pr-216/9bf869bc/season-spring.png"><img src="runs/pr-216/9bf869bc/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (20 s) | <a href="runs/pr-216/9bf869bc/season-summer.png"><img src="runs/pr-216/9bf869bc/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (22 s) | <a href="runs/pr-216/9bf869bc/season-autumn.png"><img src="runs/pr-216/9bf869bc/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (24 s) | <a href="runs/pr-216/9bf869bc/season-winter.png"><img src="runs/pr-216/9bf869bc/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (26 s) | <a href="runs/pr-216/9bf869bc/scatter-curves.png"><img src="runs/pr-216/9bf869bc/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-239 @ `32a81d7a` — 2026-11-29 15:33 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46274194793) · ref `feat/editor-input-icon-235-236` · commit [`32a81d7a`](https://github.com/quat3d/quat-3d/commit/32a81d7a38bcd5d1c055d5114c8c0a3d1a488c76)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-239/32a81d7a/showcase-editor.png"><img src="runs/pr-239/32a81d7a/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-239/32a81d7a/editor-inspector.png"><img src="runs/pr-239/32a81d7a/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-239/32a81d7a/showcase.png"><img src="runs/pr-239/32a81d7a/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (56 s) | <a href="runs/pr-239/32a81d7a/terrain.png"><img src="runs/pr-239/32a81d7a/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (41 s) | <a href="runs/pr-239/32a81d7a/physics.png"><img src="runs/pr-239/32a81d7a/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (180 s) | <a href="runs/pr-239/32a81d7a/cinematic.png"><img src="runs/pr-239/32a81d7a/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-239/32a81d7a/sunrise.png"><img src="runs/pr-239/32a81d7a/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-239/32a81d7a/noon.png"><img src="runs/pr-239/32a81d7a/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-239/32a81d7a/sunset.png"><img src="runs/pr-239/32a81d7a/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-239/32a81d7a/twilight.png"><img src="runs/pr-239/32a81d7a/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (28 s) | <a href="runs/pr-239/32a81d7a/night.png"><img src="runs/pr-239/32a81d7a/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-239/32a81d7a/editor-time-of-day.png"><img src="runs/pr-239/32a81d7a/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-239/32a81d7a/showcase-hdri.png"><img src="runs/pr-239/32a81d7a/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-239/32a81d7a/mountain-forest.png"><img src="runs/pr-239/32a81d7a/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (29 s) | <a href="runs/pr-239/32a81d7a/terrain-edits.png"><img src="runs/pr-239/32a81d7a/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (25 s) | <a href="runs/pr-239/32a81d7a/season-spring.png"><img src="runs/pr-239/32a81d7a/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (24 s) | <a href="runs/pr-239/32a81d7a/season-summer.png"><img src="runs/pr-239/32a81d7a/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (25 s) | <a href="runs/pr-239/32a81d7a/season-autumn.png"><img src="runs/pr-239/32a81d7a/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (26 s) | <a href="runs/pr-239/32a81d7a/season-winter.png"><img src="runs/pr-239/32a81d7a/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (29 s) | <a href="runs/pr-239/32a81d7a/scatter-curves.png"><img src="runs/pr-239/32a81d7a/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-244 @ `36334a61` — 2026-11-29 15:31 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46274363078) · ref `feat/ci-speed` · commit [`36334a61`](https://github.com/quat3d/quat-3d/commit/36334a61220b4d9e3e0f020b496bc46ffd480ebc)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-244/36334a61/showcase-editor.png"><img src="runs/pr-244/36334a61/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-244/36334a61/editor-inspector.png"><img src="runs/pr-244/36334a61/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-244/36334a61/showcase.png"><img src="runs/pr-244/36334a61/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-244/36334a61/terrain.png"><img src="runs/pr-244/36334a61/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (43 s) | <a href="runs/pr-244/36334a61/physics.png"><img src="runs/pr-244/36334a61/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (164 s) | <a href="runs/pr-244/36334a61/cinematic.png"><img src="runs/pr-244/36334a61/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-244/36334a61/sunrise.png"><img src="runs/pr-244/36334a61/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-244/36334a61/noon.png"><img src="runs/pr-244/36334a61/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-244/36334a61/sunset.png"><img src="runs/pr-244/36334a61/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-244/36334a61/twilight.png"><img src="runs/pr-244/36334a61/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-244/36334a61/night.png"><img src="runs/pr-244/36334a61/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-244/36334a61/editor-time-of-day.png"><img src="runs/pr-244/36334a61/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-244/36334a61/showcase-hdri.png"><img src="runs/pr-244/36334a61/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-244/36334a61/mountain-forest.png"><img src="runs/pr-244/36334a61/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (27 s) | <a href="runs/pr-244/36334a61/terrain-edits.png"><img src="runs/pr-244/36334a61/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-244/36334a61/season-spring.png"><img src="runs/pr-244/36334a61/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (21 s) | <a href="runs/pr-244/36334a61/season-summer.png"><img src="runs/pr-244/36334a61/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (22 s) | <a href="runs/pr-244/36334a61/season-autumn.png"><img src="runs/pr-244/36334a61/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (24 s) | <a href="runs/pr-244/36334a61/season-winter.png"><img src="runs/pr-244/36334a61/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (27 s) | <a href="runs/pr-244/36334a61/scatter-curves.png"><img src="runs/pr-244/36334a61/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-178 @ `dc3dcae5` — 2026-11-29 15:25 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46270722996) · ref `feat/r26-4-aerial-perspective` · commit [`dc3dcae5`](https://github.com/quat3d/quat-3d/commit/dc3dcae55ea48869e2d43e7a671fbf33e16ca183)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (16 s) | <a href="runs/pr-178/dc3dcae5/showcase-editor.png"><img src="runs/pr-178/dc3dcae5/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (14 s) | <a href="runs/pr-178/dc3dcae5/editor-inspector.png"><img src="runs/pr-178/dc3dcae5/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (20 s) | <a href="runs/pr-178/dc3dcae5/showcase.png"><img src="runs/pr-178/dc3dcae5/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (67 s) | <a href="runs/pr-178/dc3dcae5/terrain.png"><img src="runs/pr-178/dc3dcae5/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (60 s) | <a href="runs/pr-178/dc3dcae5/physics.png"><img src="runs/pr-178/dc3dcae5/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (167 s) | <a href="runs/pr-178/dc3dcae5/cinematic.png"><img src="runs/pr-178/dc3dcae5/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (21 s) | <a href="runs/pr-178/dc3dcae5/sunrise.png"><img src="runs/pr-178/dc3dcae5/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (21 s) | <a href="runs/pr-178/dc3dcae5/noon.png"><img src="runs/pr-178/dc3dcae5/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (21 s) | <a href="runs/pr-178/dc3dcae5/sunset.png"><img src="runs/pr-178/dc3dcae5/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (19 s) | <a href="runs/pr-178/dc3dcae5/twilight.png"><img src="runs/pr-178/dc3dcae5/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (27 s) | <a href="runs/pr-178/dc3dcae5/night.png"><img src="runs/pr-178/dc3dcae5/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (14 s) | <a href="runs/pr-178/dc3dcae5/editor-time-of-day.png"><img src="runs/pr-178/dc3dcae5/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (20 s) | <a href="runs/pr-178/dc3dcae5/showcase-hdri.png"><img src="runs/pr-178/dc3dcae5/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (33 s) | <a href="runs/pr-178/dc3dcae5/mountain-forest.png"><img src="runs/pr-178/dc3dcae5/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `clouds-clear` — Clouds v2: clear sky, fair-weather cumuli under cirrus | ok (26 s) | <a href="runs/pr-178/dc3dcae5/clouds-clear.png"><img src="runs/pr-178/dc3dcae5/clouds-clear.png" width="320" alt="clouds-clear"></a> |
| `clouds-cumulus` — Clouds v2: a cumulus field | ok (31 s) | <a href="runs/pr-178/dc3dcae5/clouds-cumulus.png"><img src="runs/pr-178/dc3dcae5/clouds-cumulus.png" width="320" alt="clouds-cumulus"></a> |
| `clouds-overcast` — Clouds v2: overcast stratocumulus deck | ok (39 s) | <a href="runs/pr-178/dc3dcae5/clouds-overcast.png"><img src="runs/pr-178/dc3dcae5/clouds-overcast.png" width="320" alt="clouds-overcast"></a> |
| `clouds-sunset` — Clouds v2: cumulus at sunset (world clock) | ok (32 s) | <a href="runs/pr-178/dc3dcae5/clouds-sunset.png"><img src="runs/pr-178/dc3dcae5/clouds-sunset.png" width="320" alt="clouds-sunset"></a> |
| `clouds-inside-layer` — Clouds v2: inside the top of an overcast stratocumulus deck (camera at 2.3 km) | ok (40 s) | <a href="runs/pr-178/dc3dcae5/clouds-inside-layer.png"><img src="runs/pr-178/dc3dcae5/clouds-inside-layer.png" width="320" alt="clouds-inside-layer"></a> |
| `foggy-valley` — Volumetric fog: a foggy valley in the mountain scene at sunrise | ok (31 s) | <a href="runs/pr-178/dc3dcae5/foggy-valley.png"><img src="runs/pr-178/dc3dcae5/foggy-valley.png" width="320" alt="foggy-valley"></a> |
| `vista-haze-noon` — Aerial perspective: open ranges receding into blue haze at midday under a cumulus deck 1 km above the camera, valley mist | ok (36 s) | <a href="runs/pr-178/dc3dcae5/vista-haze-noon.png"><img src="runs/pr-178/dc3dcae5/vista-haze-noon.png" width="320" alt="vista-haze-noon"></a> |
| `vista-haze-sunset` — Aerial perspective at sunset: warm haze toward the sun, layered ridges, cumulus above | ok (41 s) | <a href="runs/pr-178/dc3dcae5/vista-haze-sunset.png"><img src="runs/pr-178/dc3dcae5/vista-haze-sunset.png" width="320" alt="vista-haze-sunset"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (40 s) | <a href="runs/pr-178/dc3dcae5/terrain-edits.png"><img src="runs/pr-178/dc3dcae5/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (31 s) | <a href="runs/pr-178/dc3dcae5/season-spring.png"><img src="runs/pr-178/dc3dcae5/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (22 s) | <a href="runs/pr-178/dc3dcae5/season-summer.png"><img src="runs/pr-178/dc3dcae5/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (29 s) | <a href="runs/pr-178/dc3dcae5/season-autumn.png"><img src="runs/pr-178/dc3dcae5/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (33 s) | <a href="runs/pr-178/dc3dcae5/season-winter.png"><img src="runs/pr-178/dc3dcae5/season-winter.png" width="320" alt="season-winter"></a> |

## master @ `d8633285` — 2026-11-29 15:23 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46265339087) · ref `master` · commit [`d8633285`](https://github.com/quat3d/quat-3d/commit/d8633285e7db895ddc30f5f8649c0fa975fb125d)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/master/d8633285/showcase-editor.png"><img src="runs/master/d8633285/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/master/d8633285/editor-inspector.png"><img src="runs/master/d8633285/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/master/d8633285/showcase.png"><img src="runs/master/d8633285/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/master/d8633285/terrain.png"><img src="runs/master/d8633285/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (44 s) | <a href="runs/master/d8633285/physics.png"><img src="runs/master/d8633285/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (164 s) | <a href="runs/master/d8633285/cinematic.png"><img src="runs/master/d8633285/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/master/d8633285/sunrise.png"><img src="runs/master/d8633285/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/master/d8633285/noon.png"><img src="runs/master/d8633285/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/master/d8633285/sunset.png"><img src="runs/master/d8633285/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/master/d8633285/twilight.png"><img src="runs/master/d8633285/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (26 s) | <a href="runs/master/d8633285/night.png"><img src="runs/master/d8633285/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/master/d8633285/editor-time-of-day.png"><img src="runs/master/d8633285/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/master/d8633285/showcase-hdri.png"><img src="runs/master/d8633285/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/master/d8633285/mountain-forest.png"><img src="runs/master/d8633285/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (27 s) | <a href="runs/master/d8633285/terrain-edits.png"><img src="runs/master/d8633285/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (24 s) | <a href="runs/master/d8633285/season-spring.png"><img src="runs/master/d8633285/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (21 s) | <a href="runs/master/d8633285/season-summer.png"><img src="runs/master/d8633285/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (22 s) | <a href="runs/master/d8633285/season-autumn.png"><img src="runs/master/d8633285/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (24 s) | <a href="runs/master/d8633285/season-winter.png"><img src="runs/master/d8633285/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (26 s) | <a href="runs/master/d8633285/scatter-curves.png"><img src="runs/master/d8633285/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-238 @ `026cba8a` — 2026-11-29 15:21 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46260746892) · ref `feat/macos-display-move-234` · commit [`026cba8a`](https://github.com/quat3d/quat-3d/commit/026cba8a5eed117574026f6321dc62b4cef8e940)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/pr-238/026cba8a/showcase-editor.png"><img src="runs/pr-238/026cba8a/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-238/026cba8a/editor-inspector.png"><img src="runs/pr-238/026cba8a/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-238/026cba8a/showcase.png"><img src="runs/pr-238/026cba8a/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (74 s) | <a href="runs/pr-238/026cba8a/terrain.png"><img src="runs/pr-238/026cba8a/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (51 s) | <a href="runs/pr-238/026cba8a/physics.png"><img src="runs/pr-238/026cba8a/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (234 s) | <a href="runs/pr-238/026cba8a/cinematic.png"><img src="runs/pr-238/026cba8a/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-238/026cba8a/sunrise.png"><img src="runs/pr-238/026cba8a/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-238/026cba8a/noon.png"><img src="runs/pr-238/026cba8a/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-238/026cba8a/sunset.png"><img src="runs/pr-238/026cba8a/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (16 s) | <a href="runs/pr-238/026cba8a/twilight.png"><img src="runs/pr-238/026cba8a/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (34 s) | <a href="runs/pr-238/026cba8a/night.png"><img src="runs/pr-238/026cba8a/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-238/026cba8a/editor-time-of-day.png"><img src="runs/pr-238/026cba8a/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-238/026cba8a/showcase-hdri.png"><img src="runs/pr-238/026cba8a/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (36 s) | <a href="runs/pr-238/026cba8a/mountain-forest.png"><img src="runs/pr-238/026cba8a/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (36 s) | <a href="runs/pr-238/026cba8a/terrain-edits.png"><img src="runs/pr-238/026cba8a/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (32 s) | <a href="runs/pr-238/026cba8a/season-spring.png"><img src="runs/pr-238/026cba8a/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (30 s) | <a href="runs/pr-238/026cba8a/season-summer.png"><img src="runs/pr-238/026cba8a/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (30 s) | <a href="runs/pr-238/026cba8a/season-autumn.png"><img src="runs/pr-238/026cba8a/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (33 s) | <a href="runs/pr-238/026cba8a/season-winter.png"><img src="runs/pr-238/026cba8a/season-winter.png" width="320" alt="season-winter"></a> |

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

## pr-214 @ `2caa9e9d` — 2026-11-29 15:12 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46259411855) · ref `feat/r22-2-1-exposure-key` · commit [`2caa9e9d`](https://github.com/quat3d/quat-3d/commit/2caa9e9dc9b29033572cfc5c3413808b7c2664c3)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-214/2caa9e9d/showcase-editor.png"><img src="runs/pr-214/2caa9e9d/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (13 s) | <a href="runs/pr-214/2caa9e9d/editor-inspector.png"><img src="runs/pr-214/2caa9e9d/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-214/2caa9e9d/showcase.png"><img src="runs/pr-214/2caa9e9d/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (75 s) | <a href="runs/pr-214/2caa9e9d/terrain.png"><img src="runs/pr-214/2caa9e9d/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (51 s) | <a href="runs/pr-214/2caa9e9d/physics.png"><img src="runs/pr-214/2caa9e9d/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (234 s) | <a href="runs/pr-214/2caa9e9d/cinematic.png"><img src="runs/pr-214/2caa9e9d/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-214/2caa9e9d/sunrise.png"><img src="runs/pr-214/2caa9e9d/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-214/2caa9e9d/noon.png"><img src="runs/pr-214/2caa9e9d/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/pr-214/2caa9e9d/sunset.png"><img src="runs/pr-214/2caa9e9d/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (16 s) | <a href="runs/pr-214/2caa9e9d/twilight.png"><img src="runs/pr-214/2caa9e9d/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (35 s) | <a href="runs/pr-214/2caa9e9d/night.png"><img src="runs/pr-214/2caa9e9d/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (13 s) | <a href="runs/pr-214/2caa9e9d/editor-time-of-day.png"><img src="runs/pr-214/2caa9e9d/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-214/2caa9e9d/showcase-hdri.png"><img src="runs/pr-214/2caa9e9d/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass (golden hour, sun 5.5° up; the scene turns the dusk exposure compensation off as an artistic choice) | ok (36 s) | <a href="runs/pr-214/2caa9e9d/mountain-forest.png"><img src="runs/pr-214/2caa9e9d/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (36 s) | <a href="runs/pr-214/2caa9e9d/terrain-edits.png"><img src="runs/pr-214/2caa9e9d/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (33 s) | <a href="runs/pr-214/2caa9e9d/season-spring.png"><img src="runs/pr-214/2caa9e9d/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (30 s) | <a href="runs/pr-214/2caa9e9d/season-summer.png"><img src="runs/pr-214/2caa9e9d/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (30 s) | <a href="runs/pr-214/2caa9e9d/season-autumn.png"><img src="runs/pr-214/2caa9e9d/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (33 s) | <a href="runs/pr-214/2caa9e9d/season-winter.png"><img src="runs/pr-214/2caa9e9d/season-winter.png" width="320" alt="season-winter"></a> |

## pr-245 @ `903e5966` — 2026-11-29 15:08 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46274367356) · ref `feat/pipeline-cache-76` · commit [`903e5966`](https://github.com/quat3d/quat-3d/commit/903e5966b6df1ea68c90f7f9f1de14a351103d4d)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-245/903e5966/showcase-editor.png"><img src="runs/pr-245/903e5966/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-245/903e5966/editor-inspector.png"><img src="runs/pr-245/903e5966/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-245/903e5966/showcase.png"><img src="runs/pr-245/903e5966/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-245/903e5966/terrain.png"><img src="runs/pr-245/903e5966/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (43 s) | <a href="runs/pr-245/903e5966/physics.png"><img src="runs/pr-245/903e5966/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (164 s) | <a href="runs/pr-245/903e5966/cinematic.png"><img src="runs/pr-245/903e5966/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-245/903e5966/sunrise.png"><img src="runs/pr-245/903e5966/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-245/903e5966/noon.png"><img src="runs/pr-245/903e5966/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-245/903e5966/sunset.png"><img src="runs/pr-245/903e5966/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-245/903e5966/twilight.png"><img src="runs/pr-245/903e5966/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (26 s) | <a href="runs/pr-245/903e5966/night.png"><img src="runs/pr-245/903e5966/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-245/903e5966/editor-time-of-day.png"><img src="runs/pr-245/903e5966/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-245/903e5966/showcase-hdri.png"><img src="runs/pr-245/903e5966/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-245/903e5966/mountain-forest.png"><img src="runs/pr-245/903e5966/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (28 s) | <a href="runs/pr-245/903e5966/terrain-edits.png"><img src="runs/pr-245/903e5966/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-245/903e5966/season-spring.png"><img src="runs/pr-245/903e5966/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (21 s) | <a href="runs/pr-245/903e5966/season-summer.png"><img src="runs/pr-245/903e5966/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (22 s) | <a href="runs/pr-245/903e5966/season-autumn.png"><img src="runs/pr-245/903e5966/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (24 s) | <a href="runs/pr-245/903e5966/season-winter.png"><img src="runs/pr-245/903e5966/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (26 s) | <a href="runs/pr-245/903e5966/scatter-curves.png"><img src="runs/pr-245/903e5966/scatter-curves.png" width="320" alt="scatter-curves"></a> |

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

## pr-169 @ `c5a1b8d4` — 2026-11-29 14:43 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46266128908) · ref `feat/r13-2-precipitation` · commit [`c5a1b8d4`](https://github.com/quat3d/quat-3d/commit/c5a1b8d4f9af81cc63fe42045766b5b56db37d26)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/pr-169/c5a1b8d4/showcase-editor.png"><img src="runs/pr-169/c5a1b8d4/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-169/c5a1b8d4/editor-inspector.png"><img src="runs/pr-169/c5a1b8d4/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-169/c5a1b8d4/showcase.png"><img src="runs/pr-169/c5a1b8d4/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (76 s) | <a href="runs/pr-169/c5a1b8d4/terrain.png"><img src="runs/pr-169/c5a1b8d4/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (52 s) | <a href="runs/pr-169/c5a1b8d4/physics.png"><img src="runs/pr-169/c5a1b8d4/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (235 s) | <a href="runs/pr-169/c5a1b8d4/cinematic.png"><img src="runs/pr-169/c5a1b8d4/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-169/c5a1b8d4/sunrise.png"><img src="runs/pr-169/c5a1b8d4/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/pr-169/c5a1b8d4/noon.png"><img src="runs/pr-169/c5a1b8d4/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/pr-169/c5a1b8d4/sunset.png"><img src="runs/pr-169/c5a1b8d4/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (17 s) | <a href="runs/pr-169/c5a1b8d4/twilight.png"><img src="runs/pr-169/c5a1b8d4/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (34 s) | <a href="runs/pr-169/c5a1b8d4/night.png"><img src="runs/pr-169/c5a1b8d4/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (13 s) | <a href="runs/pr-169/c5a1b8d4/editor-time-of-day.png"><img src="runs/pr-169/c5a1b8d4/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-169/c5a1b8d4/showcase-hdri.png"><img src="runs/pr-169/c5a1b8d4/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (37 s) | <a href="runs/pr-169/c5a1b8d4/mountain-forest.png"><img src="runs/pr-169/c5a1b8d4/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (23 s) | <a href="runs/pr-169/c5a1b8d4/rain-third-person.png"><img src="runs/pr-169/c5a1b8d4/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (23 s) | <a href="runs/pr-169/c5a1b8d4/snowfall.png"><img src="runs/pr-169/c5a1b8d4/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (23 s) | <a href="runs/pr-169/c5a1b8d4/storm-lightning.png"><img src="runs/pr-169/c5a1b8d4/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (36 s) | <a href="runs/pr-169/c5a1b8d4/terrain-edits.png"><img src="runs/pr-169/c5a1b8d4/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (31 s) | <a href="runs/pr-169/c5a1b8d4/season-spring.png"><img src="runs/pr-169/c5a1b8d4/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (29 s) | <a href="runs/pr-169/c5a1b8d4/season-summer.png"><img src="runs/pr-169/c5a1b8d4/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (31 s) | <a href="runs/pr-169/c5a1b8d4/season-autumn.png"><img src="runs/pr-169/c5a1b8d4/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (32 s) | <a href="runs/pr-169/c5a1b8d4/season-winter.png"><img src="runs/pr-169/c5a1b8d4/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (36 s) | <a href="runs/pr-169/c5a1b8d4/scatter-curves.png"><img src="runs/pr-169/c5a1b8d4/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## master @ `fcdc005f` — 2026-11-29 14:18 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46258237735) · ref `master` · commit [`fcdc005f`](https://github.com/quat3d/quat-3d/commit/fcdc005f55f651255b054a6a9ac492c57858b667)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/master/fcdc005f/showcase-editor.png"><img src="runs/master/fcdc005f/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/master/fcdc005f/editor-inspector.png"><img src="runs/master/fcdc005f/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/master/fcdc005f/showcase.png"><img src="runs/master/fcdc005f/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (47 s) | <a href="runs/master/fcdc005f/terrain.png"><img src="runs/master/fcdc005f/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (34 s) | <a href="runs/master/fcdc005f/physics.png"><img src="runs/master/fcdc005f/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (135 s) | <a href="runs/master/fcdc005f/cinematic.png"><img src="runs/master/fcdc005f/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (12 s) | <a href="runs/master/fcdc005f/sunrise.png"><img src="runs/master/fcdc005f/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (11 s) | <a href="runs/master/fcdc005f/noon.png"><img src="runs/master/fcdc005f/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (11 s) | <a href="runs/master/fcdc005f/sunset.png"><img src="runs/master/fcdc005f/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (10 s) | <a href="runs/master/fcdc005f/twilight.png"><img src="runs/master/fcdc005f/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (22 s) | <a href="runs/master/fcdc005f/night.png"><img src="runs/master/fcdc005f/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (8 s) | <a href="runs/master/fcdc005f/editor-time-of-day.png"><img src="runs/master/fcdc005f/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (15 s) | <a href="runs/master/fcdc005f/showcase-hdri.png"><img src="runs/master/fcdc005f/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (24 s) | <a href="runs/master/fcdc005f/mountain-forest.png"><img src="runs/master/fcdc005f/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (23 s) | <a href="runs/master/fcdc005f/terrain-edits.png"><img src="runs/master/fcdc005f/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (20 s) | <a href="runs/master/fcdc005f/season-spring.png"><img src="runs/master/fcdc005f/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (20 s) | <a href="runs/master/fcdc005f/season-summer.png"><img src="runs/master/fcdc005f/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (20 s) | <a href="runs/master/fcdc005f/season-autumn.png"><img src="runs/master/fcdc005f/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (21 s) | <a href="runs/master/fcdc005f/season-winter.png"><img src="runs/master/fcdc005f/season-winter.png" width="320" alt="season-winter"></a> |

## pr-178 @ `95b10abb` — 2026-11-29 12:58 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/46259254783) · ref `feat/r26-4-aerial-perspective` · commit [`95b10abb`](https://github.com/quat3d/quat-3d/commit/95b10abb2a2f0e3c721c8124371a40a1a10e14e7)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/pr-178/95b10abb/showcase-editor.png"><img src="runs/pr-178/95b10abb/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (13 s) | <a href="runs/pr-178/95b10abb/editor-inspector.png"><img src="runs/pr-178/95b10abb/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (19 s) | <a href="runs/pr-178/95b10abb/showcase.png"><img src="runs/pr-178/95b10abb/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (63 s) | <a href="runs/pr-178/95b10abb/terrain.png"><img src="runs/pr-178/95b10abb/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (52 s) | <a href="runs/pr-178/95b10abb/physics.png"><img src="runs/pr-178/95b10abb/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (165 s) | <a href="runs/pr-178/95b10abb/cinematic.png"><img src="runs/pr-178/95b10abb/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (19 s) | <a href="runs/pr-178/95b10abb/sunrise.png"><img src="runs/pr-178/95b10abb/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/pr-178/95b10abb/noon.png"><img src="runs/pr-178/95b10abb/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (19 s) | <a href="runs/pr-178/95b10abb/sunset.png"><img src="runs/pr-178/95b10abb/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (18 s) | <a href="runs/pr-178/95b10abb/twilight.png"><img src="runs/pr-178/95b10abb/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (26 s) | <a href="runs/pr-178/95b10abb/night.png"><img src="runs/pr-178/95b10abb/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (14 s) | <a href="runs/pr-178/95b10abb/editor-time-of-day.png"><img src="runs/pr-178/95b10abb/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (20 s) | <a href="runs/pr-178/95b10abb/showcase-hdri.png"><img src="runs/pr-178/95b10abb/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (30 s) | <a href="runs/pr-178/95b10abb/mountain-forest.png"><img src="runs/pr-178/95b10abb/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `clouds-clear` — Clouds v2: clear sky, fair-weather cumuli under cirrus | ok (25 s) | <a href="runs/pr-178/95b10abb/clouds-clear.png"><img src="runs/pr-178/95b10abb/clouds-clear.png" width="320" alt="clouds-clear"></a> |
| `clouds-cumulus` — Clouds v2: a cumulus field | ok (27 s) | <a href="runs/pr-178/95b10abb/clouds-cumulus.png"><img src="runs/pr-178/95b10abb/clouds-cumulus.png" width="320" alt="clouds-cumulus"></a> |
| `clouds-overcast` — Clouds v2: overcast stratocumulus deck | ok (32 s) | <a href="runs/pr-178/95b10abb/clouds-overcast.png"><img src="runs/pr-178/95b10abb/clouds-overcast.png" width="320" alt="clouds-overcast"></a> |
| `clouds-sunset` — Clouds v2: cumulus at sunset (world clock) | ok (29 s) | <a href="runs/pr-178/95b10abb/clouds-sunset.png"><img src="runs/pr-178/95b10abb/clouds-sunset.png" width="320" alt="clouds-sunset"></a> |
| `clouds-inside-layer` — Clouds v2: camera at cloud-base height, inside the cumulus layer | ok (17 s) | <a href="runs/pr-178/95b10abb/clouds-inside-layer.png"><img src="runs/pr-178/95b10abb/clouds-inside-layer.png" width="320" alt="clouds-inside-layer"></a> |
| `foggy-valley` — Volumetric fog: a foggy valley in the mountain scene at sunrise | ok (29 s) | <a href="runs/pr-178/95b10abb/foggy-valley.png"><img src="runs/pr-178/95b10abb/foggy-valley.png" width="320" alt="foggy-valley"></a> |
| `vista-haze-noon` — Aerial perspective: open ranges receding into blue haze at midday under a cumulus deck 1 km above the camera, valley mist | ok (32 s) | <a href="runs/pr-178/95b10abb/vista-haze-noon.png"><img src="runs/pr-178/95b10abb/vista-haze-noon.png" width="320" alt="vista-haze-noon"></a> |
| `vista-haze-sunset` — Aerial perspective at sunset: warm haze toward the sun, layered ridges, cumulus above | ok (35 s) | <a href="runs/pr-178/95b10abb/vista-haze-sunset.png"><img src="runs/pr-178/95b10abb/vista-haze-sunset.png" width="320" alt="vista-haze-sunset"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (34 s) | <a href="runs/pr-178/95b10abb/terrain-edits.png"><img src="runs/pr-178/95b10abb/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (26 s) | <a href="runs/pr-178/95b10abb/season-spring.png"><img src="runs/pr-178/95b10abb/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (21 s) | <a href="runs/pr-178/95b10abb/season-summer.png"><img src="runs/pr-178/95b10abb/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (26 s) | <a href="runs/pr-178/95b10abb/season-autumn.png"><img src="runs/pr-178/95b10abb/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (28 s) | <a href="runs/pr-178/95b10abb/season-winter.png"><img src="runs/pr-178/95b10abb/season-winter.png" width="320" alt="season-winter"></a> |

## pr-125 @ `0aa0ee5e` — 2026-11-29 11:39 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46253621218) · ref `feat/ci-hardening` · commit [`0aa0ee5e`](https://github.com/tomerab1/quat-3d/commit/0aa0ee5ece0483fcceaee9a9304d1c6ab8149374)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-125/0aa0ee5e/showcase-editor.png"><img src="runs/pr-125/0aa0ee5e/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-125/0aa0ee5e/editor-inspector.png"><img src="runs/pr-125/0aa0ee5e/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-125/0aa0ee5e/showcase.png"><img src="runs/pr-125/0aa0ee5e/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-125/0aa0ee5e/terrain.png"><img src="runs/pr-125/0aa0ee5e/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (44 s) | <a href="runs/pr-125/0aa0ee5e/physics.png"><img src="runs/pr-125/0aa0ee5e/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/pr-125/0aa0ee5e/cinematic.png"><img src="runs/pr-125/0aa0ee5e/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-125/0aa0ee5e/sunrise.png"><img src="runs/pr-125/0aa0ee5e/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-125/0aa0ee5e/noon.png"><img src="runs/pr-125/0aa0ee5e/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-125/0aa0ee5e/sunset.png"><img src="runs/pr-125/0aa0ee5e/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (12 s) | <a href="runs/pr-125/0aa0ee5e/twilight.png"><img src="runs/pr-125/0aa0ee5e/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-125/0aa0ee5e/night.png"><img src="runs/pr-125/0aa0ee5e/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-125/0aa0ee5e/editor-time-of-day.png"><img src="runs/pr-125/0aa0ee5e/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-125/0aa0ee5e/showcase-hdri.png"><img src="runs/pr-125/0aa0ee5e/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-125/0aa0ee5e/mountain-forest.png"><img src="runs/pr-125/0aa0ee5e/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (28 s) | <a href="runs/pr-125/0aa0ee5e/terrain-edits.png"><img src="runs/pr-125/0aa0ee5e/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-125/0aa0ee5e/season-spring.png"><img src="runs/pr-125/0aa0ee5e/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (21 s) | <a href="runs/pr-125/0aa0ee5e/season-summer.png"><img src="runs/pr-125/0aa0ee5e/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (22 s) | <a href="runs/pr-125/0aa0ee5e/season-autumn.png"><img src="runs/pr-125/0aa0ee5e/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (24 s) | <a href="runs/pr-125/0aa0ee5e/season-winter.png"><img src="runs/pr-125/0aa0ee5e/season-winter.png" width="320" alt="season-winter"></a> |

## pr-148 @ `66ec872b` — 2026-11-29 11:32 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46250681432) · ref `feat/r23-2-dynamic-meshes` · commit [`66ec872b`](https://github.com/tomerab1/quat-3d/commit/66ec872be72f24f2c5ebab03a3abebab91cd8afe)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-148/66ec872b/showcase-editor.png"><img src="runs/pr-148/66ec872b/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-148/66ec872b/editor-inspector.png"><img src="runs/pr-148/66ec872b/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-148/66ec872b/showcase.png"><img src="runs/pr-148/66ec872b/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (56 s) | <a href="runs/pr-148/66ec872b/terrain.png"><img src="runs/pr-148/66ec872b/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (41 s) | <a href="runs/pr-148/66ec872b/physics.png"><img src="runs/pr-148/66ec872b/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (178 s) | <a href="runs/pr-148/66ec872b/cinematic.png"><img src="runs/pr-148/66ec872b/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (15 s) | <a href="runs/pr-148/66ec872b/sunrise.png"><img src="runs/pr-148/66ec872b/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-148/66ec872b/noon.png"><img src="runs/pr-148/66ec872b/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-148/66ec872b/sunset.png"><img src="runs/pr-148/66ec872b/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-148/66ec872b/twilight.png"><img src="runs/pr-148/66ec872b/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (28 s) | <a href="runs/pr-148/66ec872b/night.png"><img src="runs/pr-148/66ec872b/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-148/66ec872b/editor-time-of-day.png"><img src="runs/pr-148/66ec872b/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-148/66ec872b/showcase-hdri.png"><img src="runs/pr-148/66ec872b/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-148/66ec872b/mountain-forest.png"><img src="runs/pr-148/66ec872b/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (11 s) | <a href="runs/pr-148/66ec872b/procedural-village.png"><img src="runs/pr-148/66ec872b/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (28 s) | <a href="runs/pr-148/66ec872b/terrain-edits.png"><img src="runs/pr-148/66ec872b/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (26 s) | <a href="runs/pr-148/66ec872b/season-spring.png"><img src="runs/pr-148/66ec872b/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (24 s) | <a href="runs/pr-148/66ec872b/season-summer.png"><img src="runs/pr-148/66ec872b/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (25 s) | <a href="runs/pr-148/66ec872b/season-autumn.png"><img src="runs/pr-148/66ec872b/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (25 s) | <a href="runs/pr-148/66ec872b/season-winter.png"><img src="runs/pr-148/66ec872b/season-winter.png" width="320" alt="season-winter"></a> |

## pr-181 @ `c91e7b0b` — 2026-11-29 11:31 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46247948157) · ref `feat/r26-1-terrain-synthesis` · commit [`c91e7b0b`](https://github.com/tomerab1/quat-3d/commit/c91e7b0b1f90c8d36a8b35d2d89a5d8c836cabb3)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (13 s) | <a href="runs/pr-181/c91e7b0b/showcase-editor.png"><img src="runs/pr-181/c91e7b0b/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-181/c91e7b0b/editor-inspector.png"><img src="runs/pr-181/c91e7b0b/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-181/c91e7b0b/showcase.png"><img src="runs/pr-181/c91e7b0b/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (71 s) | <a href="runs/pr-181/c91e7b0b/terrain.png"><img src="runs/pr-181/c91e7b0b/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (55 s) | <a href="runs/pr-181/c91e7b0b/physics.png"><img src="runs/pr-181/c91e7b0b/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (214 s) | <a href="runs/pr-181/c91e7b0b/cinematic.png"><img src="runs/pr-181/c91e7b0b/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-181/c91e7b0b/sunrise.png"><img src="runs/pr-181/c91e7b0b/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/pr-181/c91e7b0b/noon.png"><img src="runs/pr-181/c91e7b0b/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/pr-181/c91e7b0b/sunset.png"><img src="runs/pr-181/c91e7b0b/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (17 s) | <a href="runs/pr-181/c91e7b0b/twilight.png"><img src="runs/pr-181/c91e7b0b/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (32 s) | <a href="runs/pr-181/c91e7b0b/night.png"><img src="runs/pr-181/c91e7b0b/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (13 s) | <a href="runs/pr-181/c91e7b0b/editor-time-of-day.png"><img src="runs/pr-181/c91e7b0b/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-181/c91e7b0b/showcase-hdri.png"><img src="runs/pr-181/c91e7b0b/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (35 s) | <a href="runs/pr-181/c91e7b0b/mountain-forest.png"><img src="runs/pr-181/c91e7b0b/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (35 s) | <a href="runs/pr-181/c91e7b0b/terrain-edits.png"><img src="runs/pr-181/c91e7b0b/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (29 s) | <a href="runs/pr-181/c91e7b0b/season-spring.png"><img src="runs/pr-181/c91e7b0b/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (26 s) | <a href="runs/pr-181/c91e7b0b/season-summer.png"><img src="runs/pr-181/c91e7b0b/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (28 s) | <a href="runs/pr-181/c91e7b0b/season-autumn.png"><img src="runs/pr-181/c91e7b0b/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (31 s) | <a href="runs/pr-181/c91e7b0b/season-winter.png"><img src="runs/pr-181/c91e7b0b/season-winter.png" width="320" alt="season-winter"></a> |
| `vista` — Vista terrain (R27): aerial, ~1500 m above a valley, looking at an eroded range | ok (253 s) | <a href="runs/pr-181/c91e7b0b/vista.png"><img src="runs/pr-181/c91e7b0b/vista.png" width="320" alt="vista"></a> |
| `vista-valley` — Vista terrain (R27): from the valley floor toward the range | ok (236 s) | <a href="runs/pr-181/c91e7b0b/vista-valley.png"><img src="runs/pr-181/c91e7b0b/vista-valley.png" width="320" alt="vista-valley"></a> |

## pr-238 @ `d300a3bb` — 2026-11-29 11:30 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46253701568) · ref `feat/macos-display-move-234` · commit [`d300a3bb`](https://github.com/tomerab1/quat-3d/commit/d300a3bb6622c6f17e8e744408c459dd5dad1351)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-238/d300a3bb/showcase-editor.png"><img src="runs/pr-238/d300a3bb/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/pr-238/d300a3bb/editor-inspector.png"><img src="runs/pr-238/d300a3bb/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-238/d300a3bb/showcase.png"><img src="runs/pr-238/d300a3bb/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (44 s) | <a href="runs/pr-238/d300a3bb/terrain.png"><img src="runs/pr-238/d300a3bb/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (33 s) | <a href="runs/pr-238/d300a3bb/physics.png"><img src="runs/pr-238/d300a3bb/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (126 s) | <a href="runs/pr-238/d300a3bb/cinematic.png"><img src="runs/pr-238/d300a3bb/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (11 s) | <a href="runs/pr-238/d300a3bb/sunrise.png"><img src="runs/pr-238/d300a3bb/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (11 s) | <a href="runs/pr-238/d300a3bb/noon.png"><img src="runs/pr-238/d300a3bb/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (11 s) | <a href="runs/pr-238/d300a3bb/sunset.png"><img src="runs/pr-238/d300a3bb/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (11 s) | <a href="runs/pr-238/d300a3bb/twilight.png"><img src="runs/pr-238/d300a3bb/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (21 s) | <a href="runs/pr-238/d300a3bb/night.png"><img src="runs/pr-238/d300a3bb/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (7 s) | <a href="runs/pr-238/d300a3bb/editor-time-of-day.png"><img src="runs/pr-238/d300a3bb/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (15 s) | <a href="runs/pr-238/d300a3bb/showcase-hdri.png"><img src="runs/pr-238/d300a3bb/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (22 s) | <a href="runs/pr-238/d300a3bb/mountain-forest.png"><img src="runs/pr-238/d300a3bb/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (21 s) | <a href="runs/pr-238/d300a3bb/terrain-edits.png"><img src="runs/pr-238/d300a3bb/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (20 s) | <a href="runs/pr-238/d300a3bb/season-spring.png"><img src="runs/pr-238/d300a3bb/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (18 s) | <a href="runs/pr-238/d300a3bb/season-summer.png"><img src="runs/pr-238/d300a3bb/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (19 s) | <a href="runs/pr-238/d300a3bb/season-autumn.png"><img src="runs/pr-238/d300a3bb/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (22 s) | <a href="runs/pr-238/d300a3bb/season-winter.png"><img src="runs/pr-238/d300a3bb/season-winter.png" width="320" alt="season-winter"></a> |

## pr-178 @ `69fe48e7` — 2026-11-29 11:29 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46250874672) · ref `feat/r26-4-aerial-perspective` · commit [`69fe48e7`](https://github.com/tomerab1/quat-3d/commit/69fe48e729176259bf37a761bdb90e7226e9587b)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/pr-178/69fe48e7/showcase-editor.png"><img src="runs/pr-178/69fe48e7/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (13 s) | <a href="runs/pr-178/69fe48e7/editor-inspector.png"><img src="runs/pr-178/69fe48e7/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (19 s) | <a href="runs/pr-178/69fe48e7/showcase.png"><img src="runs/pr-178/69fe48e7/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (64 s) | <a href="runs/pr-178/69fe48e7/terrain.png"><img src="runs/pr-178/69fe48e7/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (53 s) | <a href="runs/pr-178/69fe48e7/physics.png"><img src="runs/pr-178/69fe48e7/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (166 s) | <a href="runs/pr-178/69fe48e7/cinematic.png"><img src="runs/pr-178/69fe48e7/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (19 s) | <a href="runs/pr-178/69fe48e7/sunrise.png"><img src="runs/pr-178/69fe48e7/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/pr-178/69fe48e7/noon.png"><img src="runs/pr-178/69fe48e7/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (20 s) | <a href="runs/pr-178/69fe48e7/sunset.png"><img src="runs/pr-178/69fe48e7/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (18 s) | <a href="runs/pr-178/69fe48e7/twilight.png"><img src="runs/pr-178/69fe48e7/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (26 s) | <a href="runs/pr-178/69fe48e7/night.png"><img src="runs/pr-178/69fe48e7/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (13 s) | <a href="runs/pr-178/69fe48e7/editor-time-of-day.png"><img src="runs/pr-178/69fe48e7/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-178/69fe48e7/showcase-hdri.png"><img src="runs/pr-178/69fe48e7/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (30 s) | <a href="runs/pr-178/69fe48e7/mountain-forest.png"><img src="runs/pr-178/69fe48e7/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `clouds-clear` — Clouds v2: clear sky, fair-weather cumuli under cirrus | ok (25 s) | <a href="runs/pr-178/69fe48e7/clouds-clear.png"><img src="runs/pr-178/69fe48e7/clouds-clear.png" width="320" alt="clouds-clear"></a> |
| `clouds-cumulus` — Clouds v2: a cumulus field | ok (27 s) | <a href="runs/pr-178/69fe48e7/clouds-cumulus.png"><img src="runs/pr-178/69fe48e7/clouds-cumulus.png" width="320" alt="clouds-cumulus"></a> |
| `clouds-overcast` — Clouds v2: overcast stratocumulus deck | ok (32 s) | <a href="runs/pr-178/69fe48e7/clouds-overcast.png"><img src="runs/pr-178/69fe48e7/clouds-overcast.png" width="320" alt="clouds-overcast"></a> |
| `clouds-sunset` — Clouds v2: cumulus at sunset (world clock) | ok (29 s) | <a href="runs/pr-178/69fe48e7/clouds-sunset.png"><img src="runs/pr-178/69fe48e7/clouds-sunset.png" width="320" alt="clouds-sunset"></a> |
| `clouds-inside-layer` — Clouds v2: camera at cloud-base height, inside the cumulus layer | ok (17 s) | <a href="runs/pr-178/69fe48e7/clouds-inside-layer.png"><img src="runs/pr-178/69fe48e7/clouds-inside-layer.png" width="320" alt="clouds-inside-layer"></a> |
| `foggy-valley` — Volumetric fog: a foggy valley in the mountain scene at sunrise | ok (30 s) | <a href="runs/pr-178/69fe48e7/foggy-valley.png"><img src="runs/pr-178/69fe48e7/foggy-valley.png" width="320" alt="foggy-valley"></a> |
| `vista-haze-noon` — Aerial perspective: open ranges receding into blue haze at midday under a cumulus deck 1 km above the camera, valley mist | ok (33 s) | <a href="runs/pr-178/69fe48e7/vista-haze-noon.png"><img src="runs/pr-178/69fe48e7/vista-haze-noon.png" width="320" alt="vista-haze-noon"></a> |
| `vista-haze-sunset` — Aerial perspective at sunset: warm haze toward the sun, layered ridges, cumulus above | ok (35 s) | <a href="runs/pr-178/69fe48e7/vista-haze-sunset.png"><img src="runs/pr-178/69fe48e7/vista-haze-sunset.png" width="320" alt="vista-haze-sunset"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (34 s) | <a href="runs/pr-178/69fe48e7/terrain-edits.png"><img src="runs/pr-178/69fe48e7/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (27 s) | <a href="runs/pr-178/69fe48e7/season-spring.png"><img src="runs/pr-178/69fe48e7/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (22 s) | <a href="runs/pr-178/69fe48e7/season-summer.png"><img src="runs/pr-178/69fe48e7/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (26 s) | <a href="runs/pr-178/69fe48e7/season-autumn.png"><img src="runs/pr-178/69fe48e7/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (28 s) | <a href="runs/pr-178/69fe48e7/season-winter.png"><img src="runs/pr-178/69fe48e7/season-winter.png" width="320" alt="season-winter"></a> |

## pr-150 @ `2d7c6879` — 2026-11-29 11:28 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46252132126) · ref `feat/terrain-materials` · commit [`2d7c6879`](https://github.com/tomerab1/quat-3d/commit/2d7c6879cb4c049bbd96263f0f13959f8d653bb2)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-150/2d7c6879/showcase-editor.png"><img src="runs/pr-150/2d7c6879/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-150/2d7c6879/editor-inspector.png"><img src="runs/pr-150/2d7c6879/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-150/2d7c6879/showcase.png"><img src="runs/pr-150/2d7c6879/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (126 s) | <a href="runs/pr-150/2d7c6879/terrain.png"><img src="runs/pr-150/2d7c6879/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-150/2d7c6879/physics.png"><img src="runs/pr-150/2d7c6879/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (164 s) | <a href="runs/pr-150/2d7c6879/cinematic.png"><img src="runs/pr-150/2d7c6879/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-150/2d7c6879/sunrise.png"><img src="runs/pr-150/2d7c6879/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-150/2d7c6879/noon.png"><img src="runs/pr-150/2d7c6879/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-150/2d7c6879/sunset.png"><img src="runs/pr-150/2d7c6879/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-150/2d7c6879/twilight.png"><img src="runs/pr-150/2d7c6879/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (62 s) | <a href="runs/pr-150/2d7c6879/night.png"><img src="runs/pr-150/2d7c6879/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-150/2d7c6879/editor-time-of-day.png"><img src="runs/pr-150/2d7c6879/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-150/2d7c6879/showcase-hdri.png"><img src="runs/pr-150/2d7c6879/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (64 s) | <a href="runs/pr-150/2d7c6879/mountain-forest.png"><img src="runs/pr-150/2d7c6879/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-materials` — Terrain materials (R26.1): meadow valley floor, scree and rock flanks, snow above the snowline, dirt in wet gullies, side-lit to show the normal detail; GPU grass | ok (82 s) | <a href="runs/pr-150/2d7c6879/terrain-materials.png"><img src="runs/pr-150/2d7c6879/terrain-materials.png" width="320" alt="terrain-materials"></a> |
| `terrain-forest` — Fir forest on forest-floor terrain (R26.1 + hashed alpha foliage R26.3) | ok (182 s) | <a href="runs/pr-150/2d7c6879/terrain-forest.png"><img src="runs/pr-150/2d7c6879/terrain-forest.png" width="320" alt="terrain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (93 s) | <a href="runs/pr-150/2d7c6879/terrain-edits.png"><img src="runs/pr-150/2d7c6879/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (46 s) | <a href="runs/pr-150/2d7c6879/season-spring.png"><img src="runs/pr-150/2d7c6879/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (44 s) | <a href="runs/pr-150/2d7c6879/season-summer.png"><img src="runs/pr-150/2d7c6879/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (45 s) | <a href="runs/pr-150/2d7c6879/season-autumn.png"><img src="runs/pr-150/2d7c6879/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (48 s) | <a href="runs/pr-150/2d7c6879/season-winter.png"><img src="runs/pr-150/2d7c6879/season-winter.png" width="320" alt="season-winter"></a> |

## pr-145 @ `a3628714` — 2026-11-29 11:28 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46249412865) · ref `feat/r13-3-clouds-v2` · commit [`a3628714`](https://github.com/tomerab1/quat-3d/commit/a362871455e36c04278a4e6bc6719bba5e71389c)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-145/a3628714/showcase-editor.png"><img src="runs/pr-145/a3628714/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (13 s) | <a href="runs/pr-145/a3628714/editor-inspector.png"><img src="runs/pr-145/a3628714/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (19 s) | <a href="runs/pr-145/a3628714/showcase.png"><img src="runs/pr-145/a3628714/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (63 s) | <a href="runs/pr-145/a3628714/terrain.png"><img src="runs/pr-145/a3628714/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (53 s) | <a href="runs/pr-145/a3628714/physics.png"><img src="runs/pr-145/a3628714/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (165 s) | <a href="runs/pr-145/a3628714/cinematic.png"><img src="runs/pr-145/a3628714/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (20 s) | <a href="runs/pr-145/a3628714/sunrise.png"><img src="runs/pr-145/a3628714/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/pr-145/a3628714/noon.png"><img src="runs/pr-145/a3628714/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (19 s) | <a href="runs/pr-145/a3628714/sunset.png"><img src="runs/pr-145/a3628714/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (17 s) | <a href="runs/pr-145/a3628714/twilight.png"><img src="runs/pr-145/a3628714/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-145/a3628714/night.png"><img src="runs/pr-145/a3628714/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (13 s) | <a href="runs/pr-145/a3628714/editor-time-of-day.png"><img src="runs/pr-145/a3628714/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-145/a3628714/showcase-hdri.png"><img src="runs/pr-145/a3628714/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (30 s) | <a href="runs/pr-145/a3628714/mountain-forest.png"><img src="runs/pr-145/a3628714/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `clouds-clear` — Clouds v2: clear sky, fair-weather cumuli under cirrus | ok (25 s) | <a href="runs/pr-145/a3628714/clouds-clear.png"><img src="runs/pr-145/a3628714/clouds-clear.png" width="320" alt="clouds-clear"></a> |
| `clouds-cumulus` — Clouds v2: a cumulus field | ok (28 s) | <a href="runs/pr-145/a3628714/clouds-cumulus.png"><img src="runs/pr-145/a3628714/clouds-cumulus.png" width="320" alt="clouds-cumulus"></a> |
| `clouds-overcast` — Clouds v2: overcast stratocumulus deck | ok (32 s) | <a href="runs/pr-145/a3628714/clouds-overcast.png"><img src="runs/pr-145/a3628714/clouds-overcast.png" width="320" alt="clouds-overcast"></a> |
| `clouds-sunset` — Clouds v2: cumulus at sunset (world clock) | ok (29 s) | <a href="runs/pr-145/a3628714/clouds-sunset.png"><img src="runs/pr-145/a3628714/clouds-sunset.png" width="320" alt="clouds-sunset"></a> |
| `clouds-inside-layer` — Clouds v2: camera at cloud-base height, inside the cumulus layer | ok (17 s) | <a href="runs/pr-145/a3628714/clouds-inside-layer.png"><img src="runs/pr-145/a3628714/clouds-inside-layer.png" width="320" alt="clouds-inside-layer"></a> |
| `foggy-valley` — Volumetric fog: a foggy valley in the mountain scene at sunrise | ok (29 s) | <a href="runs/pr-145/a3628714/foggy-valley.png"><img src="runs/pr-145/a3628714/foggy-valley.png" width="320" alt="foggy-valley"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (34 s) | <a href="runs/pr-145/a3628714/terrain-edits.png"><img src="runs/pr-145/a3628714/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (26 s) | <a href="runs/pr-145/a3628714/season-spring.png"><img src="runs/pr-145/a3628714/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (21 s) | <a href="runs/pr-145/a3628714/season-summer.png"><img src="runs/pr-145/a3628714/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (27 s) | <a href="runs/pr-145/a3628714/season-autumn.png"><img src="runs/pr-145/a3628714/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (28 s) | <a href="runs/pr-145/a3628714/season-winter.png"><img src="runs/pr-145/a3628714/season-winter.png" width="320" alt="season-winter"></a> |

## pr-163 @ `4022ea38` — 2026-11-29 10:56 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46246183754) · ref `feat/r9-5-curve-placement` · commit [`4022ea38`](https://github.com/tomerab1/quat-3d/commit/4022ea3824b3640b925e90d3f05f4c7d250fba91)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-163/4022ea38/showcase-editor.png"><img src="runs/pr-163/4022ea38/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-163/4022ea38/editor-inspector.png"><img src="runs/pr-163/4022ea38/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-163/4022ea38/showcase.png"><img src="runs/pr-163/4022ea38/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (60 s) | <a href="runs/pr-163/4022ea38/terrain.png"><img src="runs/pr-163/4022ea38/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (42 s) | <a href="runs/pr-163/4022ea38/physics.png"><img src="runs/pr-163/4022ea38/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (179 s) | <a href="runs/pr-163/4022ea38/cinematic.png"><img src="runs/pr-163/4022ea38/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (15 s) | <a href="runs/pr-163/4022ea38/sunrise.png"><img src="runs/pr-163/4022ea38/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-163/4022ea38/noon.png"><img src="runs/pr-163/4022ea38/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-163/4022ea38/sunset.png"><img src="runs/pr-163/4022ea38/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-163/4022ea38/twilight.png"><img src="runs/pr-163/4022ea38/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (27 s) | <a href="runs/pr-163/4022ea38/night.png"><img src="runs/pr-163/4022ea38/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-163/4022ea38/editor-time-of-day.png"><img src="runs/pr-163/4022ea38/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-163/4022ea38/showcase-hdri.png"><img src="runs/pr-163/4022ea38/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-163/4022ea38/mountain-forest.png"><img src="runs/pr-163/4022ea38/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (28 s) | <a href="runs/pr-163/4022ea38/terrain-edits.png"><img src="runs/pr-163/4022ea38/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (25 s) | <a href="runs/pr-163/4022ea38/season-spring.png"><img src="runs/pr-163/4022ea38/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (24 s) | <a href="runs/pr-163/4022ea38/season-summer.png"><img src="runs/pr-163/4022ea38/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (24 s) | <a href="runs/pr-163/4022ea38/season-autumn.png"><img src="runs/pr-163/4022ea38/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (26 s) | <a href="runs/pr-163/4022ea38/season-winter.png"><img src="runs/pr-163/4022ea38/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (28 s) | <a href="runs/pr-163/4022ea38/scatter-curves.png"><img src="runs/pr-163/4022ea38/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## master @ `36df07da` — 2026-11-29 10:45 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46246051298) · ref `master` · commit [`36df07da`](https://github.com/tomerab1/quat-3d/commit/36df07dab8f30266593f721e328ed2188b5d6cea)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/master/36df07da/showcase-editor.png"><img src="runs/master/36df07da/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/master/36df07da/editor-inspector.png"><img src="runs/master/36df07da/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/master/36df07da/showcase.png"><img src="runs/master/36df07da/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (59 s) | <a href="runs/master/36df07da/terrain.png"><img src="runs/master/36df07da/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (42 s) | <a href="runs/master/36df07da/physics.png"><img src="runs/master/36df07da/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (178 s) | <a href="runs/master/36df07da/cinematic.png"><img src="runs/master/36df07da/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/master/36df07da/sunrise.png"><img src="runs/master/36df07da/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/master/36df07da/noon.png"><img src="runs/master/36df07da/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/master/36df07da/sunset.png"><img src="runs/master/36df07da/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/master/36df07da/twilight.png"><img src="runs/master/36df07da/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (27 s) | <a href="runs/master/36df07da/night.png"><img src="runs/master/36df07da/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/master/36df07da/editor-time-of-day.png"><img src="runs/master/36df07da/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/master/36df07da/showcase-hdri.png"><img src="runs/master/36df07da/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (30 s) | <a href="runs/master/36df07da/mountain-forest.png"><img src="runs/master/36df07da/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (29 s) | <a href="runs/master/36df07da/terrain-edits.png"><img src="runs/master/36df07da/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (25 s) | <a href="runs/master/36df07da/season-spring.png"><img src="runs/master/36df07da/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (23 s) | <a href="runs/master/36df07da/season-summer.png"><img src="runs/master/36df07da/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (24 s) | <a href="runs/master/36df07da/season-autumn.png"><img src="runs/master/36df07da/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (26 s) | <a href="runs/master/36df07da/season-winter.png"><img src="runs/master/36df07da/season-winter.png" width="320" alt="season-winter"></a> |

## pr-214 @ `04512ca3` — 2026-11-29 10:40 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46242089826) · ref `feat/r22-2-1-exposure-key` · commit [`04512ca3`](https://github.com/tomerab1/quat-3d/commit/04512ca3a563f24848e5f5ef3bdc7cb8b7e41b3f)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-214/04512ca3/showcase-editor.png"><img src="runs/pr-214/04512ca3/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-214/04512ca3/editor-inspector.png"><img src="runs/pr-214/04512ca3/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-214/04512ca3/showcase.png"><img src="runs/pr-214/04512ca3/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-214/04512ca3/terrain.png"><img src="runs/pr-214/04512ca3/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-214/04512ca3/physics.png"><img src="runs/pr-214/04512ca3/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/pr-214/04512ca3/cinematic.png"><img src="runs/pr-214/04512ca3/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-214/04512ca3/sunrise.png"><img src="runs/pr-214/04512ca3/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-214/04512ca3/noon.png"><img src="runs/pr-214/04512ca3/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-214/04512ca3/sunset.png"><img src="runs/pr-214/04512ca3/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (12 s) | <a href="runs/pr-214/04512ca3/twilight.png"><img src="runs/pr-214/04512ca3/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-214/04512ca3/night.png"><img src="runs/pr-214/04512ca3/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-214/04512ca3/editor-time-of-day.png"><img src="runs/pr-214/04512ca3/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-214/04512ca3/showcase-hdri.png"><img src="runs/pr-214/04512ca3/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | bad capture: mean luma 103.5 < 125.7: underexposed (27 s) | — |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (27 s) | <a href="runs/pr-214/04512ca3/terrain-edits.png"><img src="runs/pr-214/04512ca3/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-214/04512ca3/season-spring.png"><img src="runs/pr-214/04512ca3/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (21 s) | <a href="runs/pr-214/04512ca3/season-summer.png"><img src="runs/pr-214/04512ca3/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (22 s) | <a href="runs/pr-214/04512ca3/season-autumn.png"><img src="runs/pr-214/04512ca3/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (23 s) | <a href="runs/pr-214/04512ca3/season-winter.png"><img src="runs/pr-214/04512ca3/season-winter.png" width="320" alt="season-winter"></a> |

## pr-125 @ `c8283114` — 2026-11-29 10:40 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46248159581) · ref `feat/ci-hardening` · commit [`c8283114`](https://github.com/tomerab1/quat-3d/commit/c8283114881dfbc91c7e62cc4749cc75c0b752a2)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-125/c8283114/showcase-editor.png"><img src="runs/pr-125/c8283114/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-125/c8283114/editor-inspector.png"><img src="runs/pr-125/c8283114/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-125/c8283114/showcase.png"><img src="runs/pr-125/c8283114/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-125/c8283114/terrain.png"><img src="runs/pr-125/c8283114/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | ok (42 s) | <a href="runs/pr-125/c8283114/physics.png"><img src="runs/pr-125/c8283114/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (162 s) | <a href="runs/pr-125/c8283114/cinematic.png"><img src="runs/pr-125/c8283114/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-125/c8283114/sunrise.png"><img src="runs/pr-125/c8283114/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-125/c8283114/noon.png"><img src="runs/pr-125/c8283114/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-125/c8283114/sunset.png"><img src="runs/pr-125/c8283114/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (12 s) | <a href="runs/pr-125/c8283114/twilight.png"><img src="runs/pr-125/c8283114/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (24 s) | <a href="runs/pr-125/c8283114/night.png"><img src="runs/pr-125/c8283114/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-125/c8283114/editor-time-of-day.png"><img src="runs/pr-125/c8283114/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (17 s) | <a href="runs/pr-125/c8283114/showcase-hdri.png"><img src="runs/pr-125/c8283114/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-125/c8283114/mountain-forest.png"><img src="runs/pr-125/c8283114/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (28 s) | <a href="runs/pr-125/c8283114/terrain-edits.png"><img src="runs/pr-125/c8283114/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-125/c8283114/season-spring.png"><img src="runs/pr-125/c8283114/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (20 s) | <a href="runs/pr-125/c8283114/season-summer.png"><img src="runs/pr-125/c8283114/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (21 s) | <a href="runs/pr-125/c8283114/season-autumn.png"><img src="runs/pr-125/c8283114/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (23 s) | <a href="runs/pr-125/c8283114/season-winter.png"><img src="runs/pr-125/c8283114/season-winter.png" width="320" alt="season-winter"></a> |

## pr-230 @ `34391616` — 2026-11-29 10:39 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46246389329) · ref `feat/s9-7-lua-registration` · commit [`34391616`](https://github.com/tomerab1/quat-3d/commit/343916169dc65dea9b64b5c505183b327d65cada)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-230/34391616/showcase-editor.png"><img src="runs/pr-230/34391616/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (13 s) | <a href="runs/pr-230/34391616/editor-inspector.png"><img src="runs/pr-230/34391616/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-230/34391616/showcase.png"><img src="runs/pr-230/34391616/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (71 s) | <a href="runs/pr-230/34391616/terrain.png"><img src="runs/pr-230/34391616/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (56 s) | <a href="runs/pr-230/34391616/physics.png"><img src="runs/pr-230/34391616/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (216 s) | <a href="runs/pr-230/34391616/cinematic.png"><img src="runs/pr-230/34391616/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (17 s) | <a href="runs/pr-230/34391616/sunrise.png"><img src="runs/pr-230/34391616/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-230/34391616/noon.png"><img src="runs/pr-230/34391616/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/pr-230/34391616/sunset.png"><img src="runs/pr-230/34391616/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (17 s) | <a href="runs/pr-230/34391616/twilight.png"><img src="runs/pr-230/34391616/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (34 s) | <a href="runs/pr-230/34391616/night.png"><img src="runs/pr-230/34391616/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (13 s) | <a href="runs/pr-230/34391616/editor-time-of-day.png"><img src="runs/pr-230/34391616/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-230/34391616/showcase-hdri.png"><img src="runs/pr-230/34391616/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (36 s) | <a href="runs/pr-230/34391616/mountain-forest.png"><img src="runs/pr-230/34391616/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (36 s) | <a href="runs/pr-230/34391616/terrain-edits.png"><img src="runs/pr-230/34391616/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (30 s) | <a href="runs/pr-230/34391616/season-spring.png"><img src="runs/pr-230/34391616/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (27 s) | <a href="runs/pr-230/34391616/season-summer.png"><img src="runs/pr-230/34391616/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (29 s) | <a href="runs/pr-230/34391616/season-autumn.png"><img src="runs/pr-230/34391616/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (31 s) | <a href="runs/pr-230/34391616/season-winter.png"><img src="runs/pr-230/34391616/season-winter.png" width="320" alt="season-winter"></a> |

## pr-178 @ `cf6df910` — 2026-11-29 10:23 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46245035879) · ref `feat/r26-4-aerial-perspective` · commit [`cf6df910`](https://github.com/tomerab1/quat-3d/commit/cf6df9108c916f10d5381272d1a559562a906fca)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (20 s) | <a href="runs/pr-178/cf6df910/showcase-editor.png"><img src="runs/pr-178/cf6df910/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (19 s) | <a href="runs/pr-178/cf6df910/editor-inspector.png"><img src="runs/pr-178/cf6df910/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (27 s) | <a href="runs/pr-178/cf6df910/showcase.png"><img src="runs/pr-178/cf6df910/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (95 s) | <a href="runs/pr-178/cf6df910/terrain.png"><img src="runs/pr-178/cf6df910/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (74 s) | <a href="runs/pr-178/cf6df910/physics.png"><img src="runs/pr-178/cf6df910/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (240 s) | <a href="runs/pr-178/cf6df910/cinematic.png"><img src="runs/pr-178/cf6df910/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (28 s) | <a href="runs/pr-178/cf6df910/sunrise.png"><img src="runs/pr-178/cf6df910/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (26 s) | <a href="runs/pr-178/cf6df910/noon.png"><img src="runs/pr-178/cf6df910/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (27 s) | <a href="runs/pr-178/cf6df910/sunset.png"><img src="runs/pr-178/cf6df910/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (28 s) | <a href="runs/pr-178/cf6df910/twilight.png"><img src="runs/pr-178/cf6df910/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (36 s) | <a href="runs/pr-178/cf6df910/night.png"><img src="runs/pr-178/cf6df910/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (19 s) | <a href="runs/pr-178/cf6df910/editor-time-of-day.png"><img src="runs/pr-178/cf6df910/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (26 s) | <a href="runs/pr-178/cf6df910/showcase-hdri.png"><img src="runs/pr-178/cf6df910/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (43 s) | <a href="runs/pr-178/cf6df910/mountain-forest.png"><img src="runs/pr-178/cf6df910/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `clouds-clear` — Clouds v2: clear sky, fair-weather cumuli under cirrus | ok (35 s) | <a href="runs/pr-178/cf6df910/clouds-clear.png"><img src="runs/pr-178/cf6df910/clouds-clear.png" width="320" alt="clouds-clear"></a> |
| `clouds-cumulus` — Clouds v2: a cumulus field | ok (38 s) | <a href="runs/pr-178/cf6df910/clouds-cumulus.png"><img src="runs/pr-178/cf6df910/clouds-cumulus.png" width="320" alt="clouds-cumulus"></a> |
| `clouds-overcast` — Clouds v2: overcast stratocumulus deck | ok (46 s) | <a href="runs/pr-178/cf6df910/clouds-overcast.png"><img src="runs/pr-178/cf6df910/clouds-overcast.png" width="320" alt="clouds-overcast"></a> |
| `clouds-sunset` — Clouds v2: cumulus at sunset (world clock) | ok (40 s) | <a href="runs/pr-178/cf6df910/clouds-sunset.png"><img src="runs/pr-178/cf6df910/clouds-sunset.png" width="320" alt="clouds-sunset"></a> |
| `clouds-inside-layer` — Clouds v2: camera at cloud-base height, inside the cumulus layer | ok (24 s) | <a href="runs/pr-178/cf6df910/clouds-inside-layer.png"><img src="runs/pr-178/cf6df910/clouds-inside-layer.png" width="320" alt="clouds-inside-layer"></a> |
| `foggy-valley` — Volumetric fog: a foggy valley in the mountain scene at sunrise | ok (49 s) | <a href="runs/pr-178/cf6df910/foggy-valley.png"><img src="runs/pr-178/cf6df910/foggy-valley.png" width="320" alt="foggy-valley"></a> |
| `vista-haze-noon` — Aerial perspective: ranges receding into blue haze at midday, valley mist | ok (56 s) | <a href="runs/pr-178/cf6df910/vista-haze-noon.png"><img src="runs/pr-178/cf6df910/vista-haze-noon.png" width="320" alt="vista-haze-noon"></a> |
| `vista-haze-sunset` — Aerial perspective at sunset: warm haze toward the sun, layered ridges | ok (57 s) | <a href="runs/pr-178/cf6df910/vista-haze-sunset.png"><img src="runs/pr-178/cf6df910/vista-haze-sunset.png" width="320" alt="vista-haze-sunset"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (41 s) | <a href="runs/pr-178/cf6df910/season-spring.png"><img src="runs/pr-178/cf6df910/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (31 s) | <a href="runs/pr-178/cf6df910/season-summer.png"><img src="runs/pr-178/cf6df910/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (41 s) | <a href="runs/pr-178/cf6df910/season-autumn.png"><img src="runs/pr-178/cf6df910/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (45 s) | <a href="runs/pr-178/cf6df910/season-winter.png"><img src="runs/pr-178/cf6df910/season-winter.png" width="320" alt="season-winter"></a> |

## pr-169 @ `6c4eabfa` — 2026-11-29 10:15 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46247100508) · ref `feat/r13-2-precipitation` · commit [`6c4eabfa`](https://github.com/tomerab1/quat-3d/commit/6c4eabfa5dd1ec8f7f29811ad296ee75ca4cb5a2)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-169/6c4eabfa/showcase-editor.png"><img src="runs/pr-169/6c4eabfa/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/pr-169/6c4eabfa/editor-inspector.png"><img src="runs/pr-169/6c4eabfa/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (12 s) | <a href="runs/pr-169/6c4eabfa/showcase.png"><img src="runs/pr-169/6c4eabfa/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (50 s) | <a href="runs/pr-169/6c4eabfa/terrain.png"><img src="runs/pr-169/6c4eabfa/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (35 s) | <a href="runs/pr-169/6c4eabfa/physics.png"><img src="runs/pr-169/6c4eabfa/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (142 s) | <a href="runs/pr-169/6c4eabfa/cinematic.png"><img src="runs/pr-169/6c4eabfa/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-169/6c4eabfa/sunrise.png"><img src="runs/pr-169/6c4eabfa/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (12 s) | <a href="runs/pr-169/6c4eabfa/noon.png"><img src="runs/pr-169/6c4eabfa/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-169/6c4eabfa/sunset.png"><img src="runs/pr-169/6c4eabfa/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (12 s) | <a href="runs/pr-169/6c4eabfa/twilight.png"><img src="runs/pr-169/6c4eabfa/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-169/6c4eabfa/night.png"><img src="runs/pr-169/6c4eabfa/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-169/6c4eabfa/editor-time-of-day.png"><img src="runs/pr-169/6c4eabfa/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (17 s) | <a href="runs/pr-169/6c4eabfa/showcase-hdri.png"><img src="runs/pr-169/6c4eabfa/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-169/6c4eabfa/mountain-forest.png"><img src="runs/pr-169/6c4eabfa/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (16 s) | <a href="runs/pr-169/6c4eabfa/rain-third-person.png"><img src="runs/pr-169/6c4eabfa/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (15 s) | <a href="runs/pr-169/6c4eabfa/snowfall.png"><img src="runs/pr-169/6c4eabfa/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (15 s) | <a href="runs/pr-169/6c4eabfa/storm-lightning.png"><img src="runs/pr-169/6c4eabfa/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (26 s) | <a href="runs/pr-169/6c4eabfa/terrain-edits.png"><img src="runs/pr-169/6c4eabfa/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (22 s) | <a href="runs/pr-169/6c4eabfa/season-spring.png"><img src="runs/pr-169/6c4eabfa/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (21 s) | <a href="runs/pr-169/6c4eabfa/season-summer.png"><img src="runs/pr-169/6c4eabfa/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) on wet ground and puddles | ok (22 s) | <a href="runs/pr-169/6c4eabfa/season-autumn.png"><img src="runs/pr-169/6c4eabfa/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) on lying snow | ok (23 s) | <a href="runs/pr-169/6c4eabfa/season-winter.png"><img src="runs/pr-169/6c4eabfa/season-winter.png" width="320" alt="season-winter"></a> |

## pr-148 @ `fd4ea802` — 2026-11-29 10:11 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46246974549) · ref `feat/r23-2-dynamic-meshes` · commit [`fd4ea802`](https://github.com/tomerab1/quat-3d/commit/fd4ea8028ea16e717822a292d2ded20baa0632c8)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-148/fd4ea802/showcase-editor.png"><img src="runs/pr-148/fd4ea802/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-148/fd4ea802/editor-inspector.png"><img src="runs/pr-148/fd4ea802/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-148/fd4ea802/showcase.png"><img src="runs/pr-148/fd4ea802/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-148/fd4ea802/terrain.png"><img src="runs/pr-148/fd4ea802/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-148/fd4ea802/physics.png"><img src="runs/pr-148/fd4ea802/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/pr-148/fd4ea802/cinematic.png"><img src="runs/pr-148/fd4ea802/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-148/fd4ea802/sunrise.png"><img src="runs/pr-148/fd4ea802/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-148/fd4ea802/noon.png"><img src="runs/pr-148/fd4ea802/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-148/fd4ea802/sunset.png"><img src="runs/pr-148/fd4ea802/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-148/fd4ea802/twilight.png"><img src="runs/pr-148/fd4ea802/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-148/fd4ea802/night.png"><img src="runs/pr-148/fd4ea802/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-148/fd4ea802/editor-time-of-day.png"><img src="runs/pr-148/fd4ea802/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-148/fd4ea802/showcase-hdri.png"><img src="runs/pr-148/fd4ea802/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-148/fd4ea802/mountain-forest.png"><img src="runs/pr-148/fd4ea802/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (11 s) | <a href="runs/pr-148/fd4ea802/procedural-village.png"><img src="runs/pr-148/fd4ea802/procedural-village.png" width="320" alt="procedural-village"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (27 s) | <a href="runs/pr-148/fd4ea802/terrain-edits.png"><img src="runs/pr-148/fd4ea802/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-148/fd4ea802/season-spring.png"><img src="runs/pr-148/fd4ea802/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (20 s) | <a href="runs/pr-148/fd4ea802/season-summer.png"><img src="runs/pr-148/fd4ea802/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (22 s) | <a href="runs/pr-148/fd4ea802/season-autumn.png"><img src="runs/pr-148/fd4ea802/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (23 s) | <a href="runs/pr-148/fd4ea802/season-winter.png"><img src="runs/pr-148/fd4ea802/season-winter.png" width="320" alt="season-winter"></a> |

## pr-183 @ `56a9939e` — 2026-11-29 10:10 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46247271231) · ref `feat/r26-2-terrain-cdlod` · commit [`56a9939e`](https://github.com/tomerab1/quat-3d/commit/56a9939e0ed961c25f370f68032f210fddd846d4)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-183/56a9939e/showcase-editor.png"><img src="runs/pr-183/56a9939e/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-183/56a9939e/editor-inspector.png"><img src="runs/pr-183/56a9939e/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-183/56a9939e/showcase.png"><img src="runs/pr-183/56a9939e/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-183/56a9939e/terrain.png"><img src="runs/pr-183/56a9939e/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-183/56a9939e/physics.png"><img src="runs/pr-183/56a9939e/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (164 s) | <a href="runs/pr-183/56a9939e/cinematic.png"><img src="runs/pr-183/56a9939e/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-183/56a9939e/sunrise.png"><img src="runs/pr-183/56a9939e/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-183/56a9939e/noon.png"><img src="runs/pr-183/56a9939e/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-183/56a9939e/sunset.png"><img src="runs/pr-183/56a9939e/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-183/56a9939e/twilight.png"><img src="runs/pr-183/56a9939e/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-183/56a9939e/night.png"><img src="runs/pr-183/56a9939e/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-183/56a9939e/editor-time-of-day.png"><img src="runs/pr-183/56a9939e/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-183/56a9939e/showcase-hdri.png"><img src="runs/pr-183/56a9939e/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-183/56a9939e/mountain-forest.png"><img src="runs/pr-183/56a9939e/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `horizon` — Streamed terrain with the CDLOD far field to the geometric horizon on a curved planet, from 1.7 km up (R27.2) | ok (59 s) | <a href="runs/pr-183/56a9939e/horizon.png"><img src="runs/pr-183/56a9939e/horizon.png" width="320" alt="horizon"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (30 s) | <a href="runs/pr-183/56a9939e/terrain-edits.png"><img src="runs/pr-183/56a9939e/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-183/56a9939e/season-spring.png"><img src="runs/pr-183/56a9939e/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (20 s) | <a href="runs/pr-183/56a9939e/season-summer.png"><img src="runs/pr-183/56a9939e/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (21 s) | <a href="runs/pr-183/56a9939e/season-autumn.png"><img src="runs/pr-183/56a9939e/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (24 s) | <a href="runs/pr-183/56a9939e/season-winter.png"><img src="runs/pr-183/56a9939e/season-winter.png" width="320" alt="season-winter"></a> |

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

## pr-167 @ `d934b858` — 2026-11-29 10:09 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46244404603) · ref `feat/r9-4-2-lod` · commit [`d934b858`](https://github.com/tomerab1/quat-3d/commit/d934b85830ce0263fce49e475039a5872fa41441)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/pr-167/d934b858/showcase-editor.png"><img src="runs/pr-167/d934b858/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-167/d934b858/editor-inspector.png"><img src="runs/pr-167/d934b858/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-167/d934b858/showcase.png"><img src="runs/pr-167/d934b858/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (74 s) | <a href="runs/pr-167/d934b858/terrain.png"><img src="runs/pr-167/d934b858/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (51 s) | <a href="runs/pr-167/d934b858/physics.png"><img src="runs/pr-167/d934b858/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (234 s) | <a href="runs/pr-167/d934b858/cinematic.png"><img src="runs/pr-167/d934b858/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-167/d934b858/sunrise.png"><img src="runs/pr-167/d934b858/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/pr-167/d934b858/noon.png"><img src="runs/pr-167/d934b858/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-167/d934b858/sunset.png"><img src="runs/pr-167/d934b858/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (16 s) | <a href="runs/pr-167/d934b858/twilight.png"><img src="runs/pr-167/d934b858/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (34 s) | <a href="runs/pr-167/d934b858/night.png"><img src="runs/pr-167/d934b858/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-167/d934b858/editor-time-of-day.png"><img src="runs/pr-167/d934b858/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-167/d934b858/showcase-hdri.png"><img src="runs/pr-167/d934b858/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (37 s) | <a href="runs/pr-167/d934b858/mountain-forest.png"><img src="runs/pr-167/d934b858/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (35 s) | <a href="runs/pr-167/d934b858/terrain-edits.png"><img src="runs/pr-167/d934b858/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (32 s) | <a href="runs/pr-167/d934b858/season-spring.png"><img src="runs/pr-167/d934b858/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (29 s) | <a href="runs/pr-167/d934b858/season-summer.png"><img src="runs/pr-167/d934b858/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (30 s) | <a href="runs/pr-167/d934b858/season-autumn.png"><img src="runs/pr-167/d934b858/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (33 s) | <a href="runs/pr-167/d934b858/season-winter.png"><img src="runs/pr-167/d934b858/season-winter.png" width="320" alt="season-winter"></a> |

## pr-195 @ `8be7f623` — 2026-11-29 10:01 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46245930352) · ref `feat/sdk-stable-headers-189` · commit [`8be7f623`](https://github.com/tomerab1/quat-3d/commit/8be7f62358ec58e0aaa55fbe6c1208b0447c45fb)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-195/8be7f623/showcase-editor.png"><img src="runs/pr-195/8be7f623/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-195/8be7f623/editor-inspector.png"><img src="runs/pr-195/8be7f623/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-195/8be7f623/showcase.png"><img src="runs/pr-195/8be7f623/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-195/8be7f623/terrain.png"><img src="runs/pr-195/8be7f623/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-195/8be7f623/physics.png"><img src="runs/pr-195/8be7f623/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/pr-195/8be7f623/cinematic.png"><img src="runs/pr-195/8be7f623/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-195/8be7f623/sunrise.png"><img src="runs/pr-195/8be7f623/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-195/8be7f623/noon.png"><img src="runs/pr-195/8be7f623/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-195/8be7f623/sunset.png"><img src="runs/pr-195/8be7f623/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-195/8be7f623/twilight.png"><img src="runs/pr-195/8be7f623/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-195/8be7f623/night.png"><img src="runs/pr-195/8be7f623/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-195/8be7f623/editor-time-of-day.png"><img src="runs/pr-195/8be7f623/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-195/8be7f623/showcase-hdri.png"><img src="runs/pr-195/8be7f623/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-195/8be7f623/mountain-forest.png"><img src="runs/pr-195/8be7f623/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (28 s) | <a href="runs/pr-195/8be7f623/terrain-edits.png"><img src="runs/pr-195/8be7f623/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-195/8be7f623/season-spring.png"><img src="runs/pr-195/8be7f623/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (21 s) | <a href="runs/pr-195/8be7f623/season-summer.png"><img src="runs/pr-195/8be7f623/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (22 s) | <a href="runs/pr-195/8be7f623/season-autumn.png"><img src="runs/pr-195/8be7f623/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (24 s) | <a href="runs/pr-195/8be7f623/season-winter.png"><img src="runs/pr-195/8be7f623/season-winter.png" width="320" alt="season-winter"></a> |

## pr-163 @ `db893496` — 2026-11-29 09:57 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46245218603) · ref `feat/r9-5-curve-placement` · commit [`db893496`](https://github.com/tomerab1/quat-3d/commit/db8934969dd43c3288a84128dd85cc4a5c1150e7)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-163/db893496/showcase-editor.png"><img src="runs/pr-163/db893496/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-163/db893496/editor-inspector.png"><img src="runs/pr-163/db893496/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-163/db893496/showcase.png"><img src="runs/pr-163/db893496/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-163/db893496/terrain.png"><img src="runs/pr-163/db893496/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-163/db893496/physics.png"><img src="runs/pr-163/db893496/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (162 s) | <a href="runs/pr-163/db893496/cinematic.png"><img src="runs/pr-163/db893496/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-163/db893496/sunrise.png"><img src="runs/pr-163/db893496/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-163/db893496/noon.png"><img src="runs/pr-163/db893496/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-163/db893496/sunset.png"><img src="runs/pr-163/db893496/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (12 s) | <a href="runs/pr-163/db893496/twilight.png"><img src="runs/pr-163/db893496/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-163/db893496/night.png"><img src="runs/pr-163/db893496/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-163/db893496/editor-time-of-day.png"><img src="runs/pr-163/db893496/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-163/db893496/showcase-hdri.png"><img src="runs/pr-163/db893496/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-163/db893496/mountain-forest.png"><img src="runs/pr-163/db893496/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (27 s) | <a href="runs/pr-163/db893496/terrain-edits.png"><img src="runs/pr-163/db893496/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-163/db893496/season-spring.png"><img src="runs/pr-163/db893496/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (20 s) | <a href="runs/pr-163/db893496/season-summer.png"><img src="runs/pr-163/db893496/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (22 s) | <a href="runs/pr-163/db893496/season-autumn.png"><img src="runs/pr-163/db893496/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (23 s) | <a href="runs/pr-163/db893496/season-winter.png"><img src="runs/pr-163/db893496/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (25 s) | <a href="runs/pr-163/db893496/scatter-curves.png"><img src="runs/pr-163/db893496/scatter-curves.png" width="320" alt="scatter-curves"></a> |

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

## pr-214 @ `cc2db2c2` — 2026-11-29 09:42 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46241533539) · ref `feat/r22-2-1-exposure-key` · commit [`cc2db2c2`](https://github.com/tomerab1/quat-3d/commit/cc2db2c2f07aa1514117d8805069eea35f791ffa)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-214/cc2db2c2/showcase-editor.png"><img src="runs/pr-214/cc2db2c2/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (7 s) | <a href="runs/pr-214/cc2db2c2/editor-inspector.png"><img src="runs/pr-214/cc2db2c2/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (10 s) | <a href="runs/pr-214/cc2db2c2/showcase.png"><img src="runs/pr-214/cc2db2c2/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (45 s) | <a href="runs/pr-214/cc2db2c2/terrain.png"><img src="runs/pr-214/cc2db2c2/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (32 s) | <a href="runs/pr-214/cc2db2c2/physics.png"><img src="runs/pr-214/cc2db2c2/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (128 s) | <a href="runs/pr-214/cc2db2c2/cinematic.png"><img src="runs/pr-214/cc2db2c2/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (11 s) | <a href="runs/pr-214/cc2db2c2/sunrise.png"><img src="runs/pr-214/cc2db2c2/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (10 s) | <a href="runs/pr-214/cc2db2c2/noon.png"><img src="runs/pr-214/cc2db2c2/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (10 s) | <a href="runs/pr-214/cc2db2c2/sunset.png"><img src="runs/pr-214/cc2db2c2/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (10 s) | <a href="runs/pr-214/cc2db2c2/twilight.png"><img src="runs/pr-214/cc2db2c2/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (20 s) | <a href="runs/pr-214/cc2db2c2/night.png"><img src="runs/pr-214/cc2db2c2/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (7 s) | <a href="runs/pr-214/cc2db2c2/editor-time-of-day.png"><img src="runs/pr-214/cc2db2c2/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (14 s) | <a href="runs/pr-214/cc2db2c2/showcase-hdri.png"><img src="runs/pr-214/cc2db2c2/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (22 s) | <a href="runs/pr-214/cc2db2c2/mountain-forest.png"><img src="runs/pr-214/cc2db2c2/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (22 s) | <a href="runs/pr-214/cc2db2c2/terrain-edits.png"><img src="runs/pr-214/cc2db2c2/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (18 s) | <a href="runs/pr-214/cc2db2c2/season-spring.png"><img src="runs/pr-214/cc2db2c2/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (17 s) | <a href="runs/pr-214/cc2db2c2/season-summer.png"><img src="runs/pr-214/cc2db2c2/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (18 s) | <a href="runs/pr-214/cc2db2c2/season-autumn.png"><img src="runs/pr-214/cc2db2c2/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (19 s) | <a href="runs/pr-214/cc2db2c2/season-winter.png"><img src="runs/pr-214/cc2db2c2/season-winter.png" width="320" alt="season-winter"></a> |

## master @ `73985377` — 2026-11-29 09:31 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46239678578) · ref `master` · commit [`73985377`](https://github.com/tomerab1/quat-3d/commit/7398537754961b8df6add0946ab83fe3c83c17aa)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/master/73985377/showcase-editor.png"><img src="runs/master/73985377/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/master/73985377/editor-inspector.png"><img src="runs/master/73985377/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/master/73985377/showcase.png"><img src="runs/master/73985377/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (75 s) | <a href="runs/master/73985377/terrain.png"><img src="runs/master/73985377/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (51 s) | <a href="runs/master/73985377/physics.png"><img src="runs/master/73985377/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (233 s) | <a href="runs/master/73985377/cinematic.png"><img src="runs/master/73985377/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/master/73985377/sunrise.png"><img src="runs/master/73985377/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/master/73985377/noon.png"><img src="runs/master/73985377/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/master/73985377/sunset.png"><img src="runs/master/73985377/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (17 s) | <a href="runs/master/73985377/twilight.png"><img src="runs/master/73985377/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (34 s) | <a href="runs/master/73985377/night.png"><img src="runs/master/73985377/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (13 s) | <a href="runs/master/73985377/editor-time-of-day.png"><img src="runs/master/73985377/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/master/73985377/showcase-hdri.png"><img src="runs/master/73985377/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (36 s) | <a href="runs/master/73985377/mountain-forest.png"><img src="runs/master/73985377/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (35 s) | <a href="runs/master/73985377/terrain-edits.png"><img src="runs/master/73985377/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (32 s) | <a href="runs/master/73985377/season-spring.png"><img src="runs/master/73985377/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (30 s) | <a href="runs/master/73985377/season-summer.png"><img src="runs/master/73985377/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (31 s) | <a href="runs/master/73985377/season-autumn.png"><img src="runs/master/73985377/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (33 s) | <a href="runs/master/73985377/season-winter.png"><img src="runs/master/73985377/season-winter.png" width="320" alt="season-winter"></a> |

## pr-140 @ `97253bd2` — 2026-11-29 09:05 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46240846831) · ref `feat/g17-1-game-modules` · commit [`97253bd2`](https://github.com/tomerab1/quat-3d/commit/97253bd237095c7b708555126f48fc68a3c80275)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-140/97253bd2/showcase-editor.png"><img src="runs/pr-140/97253bd2/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-140/97253bd2/editor-inspector.png"><img src="runs/pr-140/97253bd2/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-140/97253bd2/showcase.png"><img src="runs/pr-140/97253bd2/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (57 s) | <a href="runs/pr-140/97253bd2/terrain.png"><img src="runs/pr-140/97253bd2/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-140/97253bd2/physics.png"><img src="runs/pr-140/97253bd2/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (158 s) | <a href="runs/pr-140/97253bd2/cinematic.png"><img src="runs/pr-140/97253bd2/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (15 s) | <a href="runs/pr-140/97253bd2/sunrise.png"><img src="runs/pr-140/97253bd2/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-140/97253bd2/noon.png"><img src="runs/pr-140/97253bd2/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-140/97253bd2/sunset.png"><img src="runs/pr-140/97253bd2/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-140/97253bd2/twilight.png"><img src="runs/pr-140/97253bd2/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (26 s) | <a href="runs/pr-140/97253bd2/night.png"><img src="runs/pr-140/97253bd2/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-140/97253bd2/editor-time-of-day.png"><img src="runs/pr-140/97253bd2/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-140/97253bd2/showcase-hdri.png"><img src="runs/pr-140/97253bd2/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-140/97253bd2/mountain-forest.png"><img src="runs/pr-140/97253bd2/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (29 s) | <a href="runs/pr-140/97253bd2/terrain-edits.png"><img src="runs/pr-140/97253bd2/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (24 s) | <a href="runs/pr-140/97253bd2/season-spring.png"><img src="runs/pr-140/97253bd2/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (22 s) | <a href="runs/pr-140/97253bd2/season-summer.png"><img src="runs/pr-140/97253bd2/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (23 s) | <a href="runs/pr-140/97253bd2/season-autumn.png"><img src="runs/pr-140/97253bd2/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (24 s) | <a href="runs/pr-140/97253bd2/season-winter.png"><img src="runs/pr-140/97253bd2/season-winter.png" width="320" alt="season-winter"></a> |

## pr-145 @ `b3ea6c4e` — 2026-11-29 09:05 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46233324964) · ref `feat/r13-3-clouds-v2` · commit [`b3ea6c4e`](https://github.com/tomerab1/quat-3d/commit/b3ea6c4ecea98b1ebc18cb0dc65e0925a0d17e9e)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (19 s) | <a href="runs/pr-145/b3ea6c4e/showcase-editor.png"><img src="runs/pr-145/b3ea6c4e/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (17 s) | <a href="runs/pr-145/b3ea6c4e/editor-inspector.png"><img src="runs/pr-145/b3ea6c4e/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (24 s) | <a href="runs/pr-145/b3ea6c4e/showcase.png"><img src="runs/pr-145/b3ea6c4e/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (86 s) | <a href="runs/pr-145/b3ea6c4e/terrain.png"><img src="runs/pr-145/b3ea6c4e/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (71 s) | <a href="runs/pr-145/b3ea6c4e/physics.png"><img src="runs/pr-145/b3ea6c4e/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (236 s) | <a href="runs/pr-145/b3ea6c4e/cinematic.png"><img src="runs/pr-145/b3ea6c4e/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (25 s) | <a href="runs/pr-145/b3ea6c4e/sunrise.png"><img src="runs/pr-145/b3ea6c4e/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (24 s) | <a href="runs/pr-145/b3ea6c4e/noon.png"><img src="runs/pr-145/b3ea6c4e/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (26 s) | <a href="runs/pr-145/b3ea6c4e/sunset.png"><img src="runs/pr-145/b3ea6c4e/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (23 s) | <a href="runs/pr-145/b3ea6c4e/twilight.png"><img src="runs/pr-145/b3ea6c4e/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (35 s) | <a href="runs/pr-145/b3ea6c4e/night.png"><img src="runs/pr-145/b3ea6c4e/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (18 s) | <a href="runs/pr-145/b3ea6c4e/editor-time-of-day.png"><img src="runs/pr-145/b3ea6c4e/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (25 s) | <a href="runs/pr-145/b3ea6c4e/showcase-hdri.png"><img src="runs/pr-145/b3ea6c4e/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (43 s) | <a href="runs/pr-145/b3ea6c4e/mountain-forest.png"><img src="runs/pr-145/b3ea6c4e/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `clouds-clear` — Clouds v2: clear sky, fair-weather cumuli under cirrus | ok (33 s) | <a href="runs/pr-145/b3ea6c4e/clouds-clear.png"><img src="runs/pr-145/b3ea6c4e/clouds-clear.png" width="320" alt="clouds-clear"></a> |
| `clouds-cumulus` — Clouds v2: a cumulus field | ok (37 s) | <a href="runs/pr-145/b3ea6c4e/clouds-cumulus.png"><img src="runs/pr-145/b3ea6c4e/clouds-cumulus.png" width="320" alt="clouds-cumulus"></a> |
| `clouds-overcast` — Clouds v2: overcast stratocumulus deck | ok (46 s) | <a href="runs/pr-145/b3ea6c4e/clouds-overcast.png"><img src="runs/pr-145/b3ea6c4e/clouds-overcast.png" width="320" alt="clouds-overcast"></a> |
| `clouds-sunset` — Clouds v2: cumulus at sunset (world clock) | ok (39 s) | <a href="runs/pr-145/b3ea6c4e/clouds-sunset.png"><img src="runs/pr-145/b3ea6c4e/clouds-sunset.png" width="320" alt="clouds-sunset"></a> |
| `foggy-valley` — Volumetric fog: a foggy valley in the mountain scene at sunrise | ok (41 s) | <a href="runs/pr-145/b3ea6c4e/foggy-valley.png"><img src="runs/pr-145/b3ea6c4e/foggy-valley.png" width="320" alt="foggy-valley"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (39 s) | <a href="runs/pr-145/b3ea6c4e/season-spring.png"><img src="runs/pr-145/b3ea6c4e/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (31 s) | <a href="runs/pr-145/b3ea6c4e/season-summer.png"><img src="runs/pr-145/b3ea6c4e/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (39 s) | <a href="runs/pr-145/b3ea6c4e/season-autumn.png"><img src="runs/pr-145/b3ea6c4e/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (42 s) | <a href="runs/pr-145/b3ea6c4e/season-winter.png"><img src="runs/pr-145/b3ea6c4e/season-winter.png" width="320" alt="season-winter"></a> |

## pr-165 @ `9746c0a1` — 2026-11-29 09:05 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46241354022) · ref `feat/grass-look` · commit [`9746c0a1`](https://github.com/tomerab1/quat-3d/commit/9746c0a1fee387b7a3446c19d51e2704d71c7373)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-165/9746c0a1/showcase-editor.png"><img src="runs/pr-165/9746c0a1/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (11 s) | <a href="runs/pr-165/9746c0a1/editor-inspector.png"><img src="runs/pr-165/9746c0a1/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (15 s) | <a href="runs/pr-165/9746c0a1/showcase.png"><img src="runs/pr-165/9746c0a1/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (61 s) | <a href="runs/pr-165/9746c0a1/terrain.png"><img src="runs/pr-165/9746c0a1/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (48 s) | <a href="runs/pr-165/9746c0a1/physics.png"><img src="runs/pr-165/9746c0a1/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (176 s) | <a href="runs/pr-165/9746c0a1/cinematic.png"><img src="runs/pr-165/9746c0a1/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (16 s) | <a href="runs/pr-165/9746c0a1/sunrise.png"><img src="runs/pr-165/9746c0a1/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (16 s) | <a href="runs/pr-165/9746c0a1/noon.png"><img src="runs/pr-165/9746c0a1/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (16 s) | <a href="runs/pr-165/9746c0a1/sunset.png"><img src="runs/pr-165/9746c0a1/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (15 s) | <a href="runs/pr-165/9746c0a1/twilight.png"><img src="runs/pr-165/9746c0a1/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (29 s) | <a href="runs/pr-165/9746c0a1/night.png"><img src="runs/pr-165/9746c0a1/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (11 s) | <a href="runs/pr-165/9746c0a1/editor-time-of-day.png"><img src="runs/pr-165/9746c0a1/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (21 s) | <a href="runs/pr-165/9746c0a1/showcase-hdri.png"><img src="runs/pr-165/9746c0a1/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (30 s) | <a href="runs/pr-165/9746c0a1/mountain-forest.png"><img src="runs/pr-165/9746c0a1/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (31 s) | <a href="runs/pr-165/9746c0a1/terrain-edits.png"><img src="runs/pr-165/9746c0a1/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (25 s) | <a href="runs/pr-165/9746c0a1/season-spring.png"><img src="runs/pr-165/9746c0a1/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (23 s) | <a href="runs/pr-165/9746c0a1/season-summer.png"><img src="runs/pr-165/9746c0a1/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (25 s) | <a href="runs/pr-165/9746c0a1/season-autumn.png"><img src="runs/pr-165/9746c0a1/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (26 s) | <a href="runs/pr-165/9746c0a1/season-winter.png"><img src="runs/pr-165/9746c0a1/season-winter.png" width="320" alt="season-winter"></a> |

## pr-178 @ `3354ab45` — 2026-11-29 08:55 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46233378650) · ref `feat/r26-4-aerial-perspective` · commit [`3354ab45`](https://github.com/tomerab1/quat-3d/commit/3354ab45c75761e9a074ba4565031405b114e48e)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-178/3354ab45/showcase-editor.png"><img src="runs/pr-178/3354ab45/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-178/3354ab45/editor-inspector.png"><img src="runs/pr-178/3354ab45/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-178/3354ab45/showcase.png"><img src="runs/pr-178/3354ab45/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (64 s) | <a href="runs/pr-178/3354ab45/terrain.png"><img src="runs/pr-178/3354ab45/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (52 s) | <a href="runs/pr-178/3354ab45/physics.png"><img src="runs/pr-178/3354ab45/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (165 s) | <a href="runs/pr-178/3354ab45/cinematic.png"><img src="runs/pr-178/3354ab45/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-178/3354ab45/sunrise.png"><img src="runs/pr-178/3354ab45/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/pr-178/3354ab45/noon.png"><img src="runs/pr-178/3354ab45/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (19 s) | <a href="runs/pr-178/3354ab45/sunset.png"><img src="runs/pr-178/3354ab45/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (17 s) | <a href="runs/pr-178/3354ab45/twilight.png"><img src="runs/pr-178/3354ab45/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (24 s) | <a href="runs/pr-178/3354ab45/night.png"><img src="runs/pr-178/3354ab45/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (13 s) | <a href="runs/pr-178/3354ab45/editor-time-of-day.png"><img src="runs/pr-178/3354ab45/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-178/3354ab45/showcase-hdri.png"><img src="runs/pr-178/3354ab45/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-178/3354ab45/mountain-forest.png"><img src="runs/pr-178/3354ab45/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `clouds-clear` — Clouds v2: clear sky, fair-weather cumuli under cirrus | ok (24 s) | <a href="runs/pr-178/3354ab45/clouds-clear.png"><img src="runs/pr-178/3354ab45/clouds-clear.png" width="320" alt="clouds-clear"></a> |
| `clouds-cumulus` — Clouds v2: a cumulus field | ok (27 s) | <a href="runs/pr-178/3354ab45/clouds-cumulus.png"><img src="runs/pr-178/3354ab45/clouds-cumulus.png" width="320" alt="clouds-cumulus"></a> |
| `clouds-overcast` — Clouds v2: overcast stratocumulus deck | ok (32 s) | <a href="runs/pr-178/3354ab45/clouds-overcast.png"><img src="runs/pr-178/3354ab45/clouds-overcast.png" width="320" alt="clouds-overcast"></a> |
| `clouds-sunset` — Clouds v2: cumulus at sunset (world clock) | ok (29 s) | <a href="runs/pr-178/3354ab45/clouds-sunset.png"><img src="runs/pr-178/3354ab45/clouds-sunset.png" width="320" alt="clouds-sunset"></a> |
| `foggy-valley` — Volumetric fog: a foggy valley in the mountain scene at sunrise | ok (29 s) | <a href="runs/pr-178/3354ab45/foggy-valley.png"><img src="runs/pr-178/3354ab45/foggy-valley.png" width="320" alt="foggy-valley"></a> |
| `vista-haze-noon` — Aerial perspective: ranges receding into blue haze at midday, valley mist | ok (29 s) | <a href="runs/pr-178/3354ab45/vista-haze-noon.png"><img src="runs/pr-178/3354ab45/vista-haze-noon.png" width="320" alt="vista-haze-noon"></a> |
| `vista-haze-sunset` — Aerial perspective at sunset: warm haze toward the sun, layered ridges | ok (31 s) | <a href="runs/pr-178/3354ab45/vista-haze-sunset.png"><img src="runs/pr-178/3354ab45/vista-haze-sunset.png" width="320" alt="vista-haze-sunset"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (27 s) | <a href="runs/pr-178/3354ab45/season-spring.png"><img src="runs/pr-178/3354ab45/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (21 s) | <a href="runs/pr-178/3354ab45/season-summer.png"><img src="runs/pr-178/3354ab45/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (26 s) | <a href="runs/pr-178/3354ab45/season-autumn.png"><img src="runs/pr-178/3354ab45/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (28 s) | <a href="runs/pr-178/3354ab45/season-winter.png"><img src="runs/pr-178/3354ab45/season-winter.png" width="320" alt="season-winter"></a> |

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

## pr-123 @ `6c5e1100` — 2026-11-29 08:52 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46240749419) · ref `feat/device-lost` · commit [`6c5e1100`](https://github.com/tomerab1/quat-3d/commit/6c5e1100802ef96e3aa1e68111b1d7f246365a5f)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-123/6c5e1100/showcase-editor.png"><img src="runs/pr-123/6c5e1100/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-123/6c5e1100/editor-inspector.png"><img src="runs/pr-123/6c5e1100/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-123/6c5e1100/showcase.png"><img src="runs/pr-123/6c5e1100/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-123/6c5e1100/terrain.png"><img src="runs/pr-123/6c5e1100/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-123/6c5e1100/physics.png"><img src="runs/pr-123/6c5e1100/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (162 s) | <a href="runs/pr-123/6c5e1100/cinematic.png"><img src="runs/pr-123/6c5e1100/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-123/6c5e1100/sunrise.png"><img src="runs/pr-123/6c5e1100/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-123/6c5e1100/noon.png"><img src="runs/pr-123/6c5e1100/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-123/6c5e1100/sunset.png"><img src="runs/pr-123/6c5e1100/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-123/6c5e1100/twilight.png"><img src="runs/pr-123/6c5e1100/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-123/6c5e1100/night.png"><img src="runs/pr-123/6c5e1100/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-123/6c5e1100/editor-time-of-day.png"><img src="runs/pr-123/6c5e1100/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-123/6c5e1100/showcase-hdri.png"><img src="runs/pr-123/6c5e1100/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-123/6c5e1100/mountain-forest.png"><img src="runs/pr-123/6c5e1100/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (28 s) | <a href="runs/pr-123/6c5e1100/terrain-edits.png"><img src="runs/pr-123/6c5e1100/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-123/6c5e1100/season-spring.png"><img src="runs/pr-123/6c5e1100/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (20 s) | <a href="runs/pr-123/6c5e1100/season-summer.png"><img src="runs/pr-123/6c5e1100/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (21 s) | <a href="runs/pr-123/6c5e1100/season-autumn.png"><img src="runs/pr-123/6c5e1100/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (23 s) | <a href="runs/pr-123/6c5e1100/season-winter.png"><img src="runs/pr-123/6c5e1100/season-winter.png" width="320" alt="season-winter"></a> |

## pr-169 @ `dfd0659a` — 2026-11-29 08:51 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46235988362) · ref `feat/r13-2-precipitation` · commit [`dfd0659a`](https://github.com/tomerab1/quat-3d/commit/dfd0659a904470dca9a63dd3a21e8113af2f9da8)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-169/dfd0659a/showcase-editor.png"><img src="runs/pr-169/dfd0659a/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-169/dfd0659a/editor-inspector.png"><img src="runs/pr-169/dfd0659a/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (12 s) | <a href="runs/pr-169/dfd0659a/showcase.png"><img src="runs/pr-169/dfd0659a/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (52 s) | <a href="runs/pr-169/dfd0659a/terrain.png"><img src="runs/pr-169/dfd0659a/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (38 s) | <a href="runs/pr-169/dfd0659a/physics.png"><img src="runs/pr-169/dfd0659a/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (142 s) | <a href="runs/pr-169/dfd0659a/cinematic.png"><img src="runs/pr-169/dfd0659a/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-169/dfd0659a/sunrise.png"><img src="runs/pr-169/dfd0659a/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (12 s) | <a href="runs/pr-169/dfd0659a/noon.png"><img src="runs/pr-169/dfd0659a/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (12 s) | <a href="runs/pr-169/dfd0659a/sunset.png"><img src="runs/pr-169/dfd0659a/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (12 s) | <a href="runs/pr-169/dfd0659a/twilight.png"><img src="runs/pr-169/dfd0659a/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (26 s) | <a href="runs/pr-169/dfd0659a/night.png"><img src="runs/pr-169/dfd0659a/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-169/dfd0659a/editor-time-of-day.png"><img src="runs/pr-169/dfd0659a/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (17 s) | <a href="runs/pr-169/dfd0659a/showcase-hdri.png"><img src="runs/pr-169/dfd0659a/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (25 s) | <a href="runs/pr-169/dfd0659a/mountain-forest.png"><img src="runs/pr-169/dfd0659a/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (15 s) | <a href="runs/pr-169/dfd0659a/rain-third-person.png"><img src="runs/pr-169/dfd0659a/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (16 s) | <a href="runs/pr-169/dfd0659a/snowfall.png"><img src="runs/pr-169/dfd0659a/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (16 s) | <a href="runs/pr-169/dfd0659a/storm-lightning.png"><img src="runs/pr-169/dfd0659a/storm-lightning.png" width="320" alt="storm-lightning"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (21 s) | <a href="runs/pr-169/dfd0659a/season-spring.png"><img src="runs/pr-169/dfd0659a/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (19 s) | <a href="runs/pr-169/dfd0659a/season-summer.png"><img src="runs/pr-169/dfd0659a/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), a shower falling (R13.2) on wet ground and puddles | ok (21 s) | <a href="runs/pr-169/dfd0659a/season-autumn.png"><img src="runs/pr-169/dfd0659a/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), light snow falling (R13.2) on lying snow | ok (22 s) | <a href="runs/pr-169/dfd0659a/season-winter.png"><img src="runs/pr-169/dfd0659a/season-winter.png" width="320" alt="season-winter"></a> |

## pr-183 @ `68d5cb46` — 2026-11-29 08:41 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46233772617) · ref `feat/r26-2-terrain-cdlod` · commit [`68d5cb46`](https://github.com/tomerab1/quat-3d/commit/68d5cb4645c00b83d8630448520015a0028f4c3f)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-183/68d5cb46/showcase-editor.png"><img src="runs/pr-183/68d5cb46/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-183/68d5cb46/editor-inspector.png"><img src="runs/pr-183/68d5cb46/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-183/68d5cb46/showcase.png"><img src="runs/pr-183/68d5cb46/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-183/68d5cb46/terrain.png"><img src="runs/pr-183/68d5cb46/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-183/68d5cb46/physics.png"><img src="runs/pr-183/68d5cb46/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/pr-183/68d5cb46/cinematic.png"><img src="runs/pr-183/68d5cb46/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-183/68d5cb46/sunrise.png"><img src="runs/pr-183/68d5cb46/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-183/68d5cb46/noon.png"><img src="runs/pr-183/68d5cb46/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-183/68d5cb46/sunset.png"><img src="runs/pr-183/68d5cb46/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-183/68d5cb46/twilight.png"><img src="runs/pr-183/68d5cb46/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-183/68d5cb46/night.png"><img src="runs/pr-183/68d5cb46/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-183/68d5cb46/editor-time-of-day.png"><img src="runs/pr-183/68d5cb46/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-183/68d5cb46/showcase-hdri.png"><img src="runs/pr-183/68d5cb46/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (25 s) | <a href="runs/pr-183/68d5cb46/mountain-forest.png"><img src="runs/pr-183/68d5cb46/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `horizon` — Streamed terrain with the CDLOD far field to the geometric horizon on a curved planet, from 1.7 km up (R27.2) | ok (58 s) | <a href="runs/pr-183/68d5cb46/horizon.png"><img src="runs/pr-183/68d5cb46/horizon.png" width="320" alt="horizon"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (22 s) | <a href="runs/pr-183/68d5cb46/season-spring.png"><img src="runs/pr-183/68d5cb46/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (20 s) | <a href="runs/pr-183/68d5cb46/season-summer.png"><img src="runs/pr-183/68d5cb46/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (22 s) | <a href="runs/pr-183/68d5cb46/season-autumn.png"><img src="runs/pr-183/68d5cb46/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (24 s) | <a href="runs/pr-183/68d5cb46/season-winter.png"><img src="runs/pr-183/68d5cb46/season-winter.png" width="320" alt="season-winter"></a> |

## pr-216 @ `c7f74539` — 2026-11-29 08:37 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46238226330) · ref `feat/release-v0.2.0` · commit [`c7f74539`](https://github.com/tomerab1/quat-3d/commit/c7f745397d0a0b30b0cb24a79de073b6565bd76d)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-216/c7f74539/showcase-editor.png"><img src="runs/pr-216/c7f74539/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-216/c7f74539/editor-inspector.png"><img src="runs/pr-216/c7f74539/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-216/c7f74539/showcase.png"><img src="runs/pr-216/c7f74539/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-216/c7f74539/terrain.png"><img src="runs/pr-216/c7f74539/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-216/c7f74539/physics.png"><img src="runs/pr-216/c7f74539/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/pr-216/c7f74539/cinematic.png"><img src="runs/pr-216/c7f74539/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-216/c7f74539/sunrise.png"><img src="runs/pr-216/c7f74539/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-216/c7f74539/noon.png"><img src="runs/pr-216/c7f74539/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-216/c7f74539/sunset.png"><img src="runs/pr-216/c7f74539/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-216/c7f74539/twilight.png"><img src="runs/pr-216/c7f74539/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-216/c7f74539/night.png"><img src="runs/pr-216/c7f74539/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-216/c7f74539/editor-time-of-day.png"><img src="runs/pr-216/c7f74539/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (17 s) | <a href="runs/pr-216/c7f74539/showcase-hdri.png"><img src="runs/pr-216/c7f74539/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-216/c7f74539/mountain-forest.png"><img src="runs/pr-216/c7f74539/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (22 s) | <a href="runs/pr-216/c7f74539/season-spring.png"><img src="runs/pr-216/c7f74539/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (20 s) | <a href="runs/pr-216/c7f74539/season-summer.png"><img src="runs/pr-216/c7f74539/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (21 s) | <a href="runs/pr-216/c7f74539/season-autumn.png"><img src="runs/pr-216/c7f74539/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (23 s) | <a href="runs/pr-216/c7f74539/season-winter.png"><img src="runs/pr-216/c7f74539/season-winter.png" width="320" alt="season-winter"></a> |

## pr-209 @ `74738c25` — 2026-11-29 08:18 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46235180363) · ref `feat/a11-2-1-season-transitions` · commit [`74738c25`](https://github.com/tomerab1/quat-3d/commit/74738c250f0ea8bc2b592c9a442309dcae5fbaf0)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-209/74738c25/showcase-editor.png"><img src="runs/pr-209/74738c25/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-209/74738c25/editor-inspector.png"><img src="runs/pr-209/74738c25/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-209/74738c25/showcase.png"><img src="runs/pr-209/74738c25/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (59 s) | <a href="runs/pr-209/74738c25/terrain.png"><img src="runs/pr-209/74738c25/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (42 s) | <a href="runs/pr-209/74738c25/physics.png"><img src="runs/pr-209/74738c25/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (179 s) | <a href="runs/pr-209/74738c25/cinematic.png"><img src="runs/pr-209/74738c25/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-209/74738c25/sunrise.png"><img src="runs/pr-209/74738c25/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-209/74738c25/noon.png"><img src="runs/pr-209/74738c25/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-209/74738c25/sunset.png"><img src="runs/pr-209/74738c25/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-209/74738c25/twilight.png"><img src="runs/pr-209/74738c25/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (28 s) | <a href="runs/pr-209/74738c25/night.png"><img src="runs/pr-209/74738c25/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-209/74738c25/editor-time-of-day.png"><img src="runs/pr-209/74738c25/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-209/74738c25/showcase-hdri.png"><img src="runs/pr-209/74738c25/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-209/74738c25/mountain-forest.png"><img src="runs/pr-209/74738c25/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (26 s) | <a href="runs/pr-209/74738c25/season-spring.png"><img src="runs/pr-209/74738c25/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (24 s) | <a href="runs/pr-209/74738c25/season-summer.png"><img src="runs/pr-209/74738c25/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (25 s) | <a href="runs/pr-209/74738c25/season-autumn.png"><img src="runs/pr-209/74738c25/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (26 s) | <a href="runs/pr-209/74738c25/season-winter.png"><img src="runs/pr-209/74738c25/season-winter.png" width="320" alt="season-winter"></a> |

## pr-181 @ `3c7610ee` — 2026-11-29 08:05 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46230750170) · ref `feat/r26-1-terrain-synthesis` · commit [`3c7610ee`](https://github.com/tomerab1/quat-3d/commit/3c7610eea18bc6c5f68750f0d4d8259b0a5f17d7)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-181/3c7610ee/showcase-editor.png"><img src="runs/pr-181/3c7610ee/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (13 s) | <a href="runs/pr-181/3c7610ee/editor-inspector.png"><img src="runs/pr-181/3c7610ee/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-181/3c7610ee/showcase.png"><img src="runs/pr-181/3c7610ee/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (73 s) | <a href="runs/pr-181/3c7610ee/terrain.png"><img src="runs/pr-181/3c7610ee/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (58 s) | <a href="runs/pr-181/3c7610ee/physics.png"><img src="runs/pr-181/3c7610ee/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (221 s) | <a href="runs/pr-181/3c7610ee/cinematic.png"><img src="runs/pr-181/3c7610ee/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-181/3c7610ee/sunrise.png"><img src="runs/pr-181/3c7610ee/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-181/3c7610ee/noon.png"><img src="runs/pr-181/3c7610ee/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/pr-181/3c7610ee/sunset.png"><img src="runs/pr-181/3c7610ee/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (17 s) | <a href="runs/pr-181/3c7610ee/twilight.png"><img src="runs/pr-181/3c7610ee/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (33 s) | <a href="runs/pr-181/3c7610ee/night.png"><img src="runs/pr-181/3c7610ee/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-181/3c7610ee/editor-time-of-day.png"><img src="runs/pr-181/3c7610ee/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-181/3c7610ee/showcase-hdri.png"><img src="runs/pr-181/3c7610ee/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (34 s) | <a href="runs/pr-181/3c7610ee/mountain-forest.png"><img src="runs/pr-181/3c7610ee/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (29 s) | <a href="runs/pr-181/3c7610ee/season-spring.png"><img src="runs/pr-181/3c7610ee/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (27 s) | <a href="runs/pr-181/3c7610ee/season-summer.png"><img src="runs/pr-181/3c7610ee/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (30 s) | <a href="runs/pr-181/3c7610ee/season-autumn.png"><img src="runs/pr-181/3c7610ee/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (30 s) | <a href="runs/pr-181/3c7610ee/season-winter.png"><img src="runs/pr-181/3c7610ee/season-winter.png" width="320" alt="season-winter"></a> |
| `vista` — Vista terrain (R27): aerial, ~1500 m above a valley, looking at an eroded range | ok (240 s) | <a href="runs/pr-181/3c7610ee/vista.png"><img src="runs/pr-181/3c7610ee/vista.png" width="320" alt="vista"></a> |
| `vista-valley` — Vista terrain (R27): from the valley floor toward the range | ok (231 s) | <a href="runs/pr-181/3c7610ee/vista-valley.png"><img src="runs/pr-181/3c7610ee/vista-valley.png" width="320" alt="vista-valley"></a> |

## pr-214 @ `928f4a23` — 2026-11-29 08:04 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46235457411) · ref `feat/r22-2-1-exposure-key` · commit [`928f4a23`](https://github.com/tomerab1/quat-3d/commit/928f4a2388eb86a80cd845ba41f44999ba9f5687)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-214/928f4a23/showcase-editor.png"><img src="runs/pr-214/928f4a23/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-214/928f4a23/editor-inspector.png"><img src="runs/pr-214/928f4a23/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-214/928f4a23/showcase.png"><img src="runs/pr-214/928f4a23/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-214/928f4a23/terrain.png"><img src="runs/pr-214/928f4a23/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-214/928f4a23/physics.png"><img src="runs/pr-214/928f4a23/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (161 s) | <a href="runs/pr-214/928f4a23/cinematic.png"><img src="runs/pr-214/928f4a23/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-214/928f4a23/sunrise.png"><img src="runs/pr-214/928f4a23/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-214/928f4a23/noon.png"><img src="runs/pr-214/928f4a23/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-214/928f4a23/sunset.png"><img src="runs/pr-214/928f4a23/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-214/928f4a23/twilight.png"><img src="runs/pr-214/928f4a23/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (26 s) | <a href="runs/pr-214/928f4a23/night.png"><img src="runs/pr-214/928f4a23/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-214/928f4a23/editor-time-of-day.png"><img src="runs/pr-214/928f4a23/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-214/928f4a23/showcase-hdri.png"><img src="runs/pr-214/928f4a23/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-214/928f4a23/mountain-forest.png"><img src="runs/pr-214/928f4a23/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (24 s) | <a href="runs/pr-214/928f4a23/season-spring.png"><img src="runs/pr-214/928f4a23/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (20 s) | <a href="runs/pr-214/928f4a23/season-summer.png"><img src="runs/pr-214/928f4a23/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (21 s) | <a href="runs/pr-214/928f4a23/season-autumn.png"><img src="runs/pr-214/928f4a23/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (24 s) | <a href="runs/pr-214/928f4a23/season-winter.png"><img src="runs/pr-214/928f4a23/season-winter.png" width="320" alt="season-winter"></a> |

## master @ `8138daaa` — 2026-11-29 07:58 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46230056809) · ref `master` · commit [`8138daaa`](https://github.com/tomerab1/quat-3d/commit/8138daaa568df8323fc67880db9c6a8efa4dc88d)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/master/8138daaa/showcase-editor.png"><img src="runs/master/8138daaa/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/master/8138daaa/editor-inspector.png"><img src="runs/master/8138daaa/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/master/8138daaa/showcase.png"><img src="runs/master/8138daaa/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (59 s) | <a href="runs/master/8138daaa/terrain.png"><img src="runs/master/8138daaa/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (42 s) | <a href="runs/master/8138daaa/physics.png"><img src="runs/master/8138daaa/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (179 s) | <a href="runs/master/8138daaa/cinematic.png"><img src="runs/master/8138daaa/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/master/8138daaa/sunrise.png"><img src="runs/master/8138daaa/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/master/8138daaa/noon.png"><img src="runs/master/8138daaa/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/master/8138daaa/sunset.png"><img src="runs/master/8138daaa/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/master/8138daaa/twilight.png"><img src="runs/master/8138daaa/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (28 s) | <a href="runs/master/8138daaa/night.png"><img src="runs/master/8138daaa/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/master/8138daaa/editor-time-of-day.png"><img src="runs/master/8138daaa/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/master/8138daaa/showcase-hdri.png"><img src="runs/master/8138daaa/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/master/8138daaa/mountain-forest.png"><img src="runs/master/8138daaa/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (24 s) | <a href="runs/master/8138daaa/season-spring.png"><img src="runs/master/8138daaa/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (23 s) | <a href="runs/master/8138daaa/season-summer.png"><img src="runs/master/8138daaa/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (25 s) | <a href="runs/master/8138daaa/season-autumn.png"><img src="runs/master/8138daaa/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (25 s) | <a href="runs/master/8138daaa/season-winter.png"><img src="runs/master/8138daaa/season-winter.png" width="320" alt="season-winter"></a> |

## pr-167 @ `9212783b` — 2026-11-29 07:55 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46230591956) · ref `feat/r9-4-2-lod` · commit [`9212783b`](https://github.com/tomerab1/quat-3d/commit/9212783bd127e1eeb899f9129a5fc239edd87fe7)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-167/9212783b/showcase-editor.png"><img src="runs/pr-167/9212783b/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-167/9212783b/editor-inspector.png"><img src="runs/pr-167/9212783b/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-167/9212783b/showcase.png"><img src="runs/pr-167/9212783b/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-167/9212783b/terrain.png"><img src="runs/pr-167/9212783b/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-167/9212783b/physics.png"><img src="runs/pr-167/9212783b/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (164 s) | <a href="runs/pr-167/9212783b/cinematic.png"><img src="runs/pr-167/9212783b/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-167/9212783b/sunrise.png"><img src="runs/pr-167/9212783b/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-167/9212783b/noon.png"><img src="runs/pr-167/9212783b/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-167/9212783b/sunset.png"><img src="runs/pr-167/9212783b/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-167/9212783b/twilight.png"><img src="runs/pr-167/9212783b/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (26 s) | <a href="runs/pr-167/9212783b/night.png"><img src="runs/pr-167/9212783b/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-167/9212783b/editor-time-of-day.png"><img src="runs/pr-167/9212783b/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-167/9212783b/showcase-hdri.png"><img src="runs/pr-167/9212783b/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-167/9212783b/mountain-forest.png"><img src="runs/pr-167/9212783b/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-167/9212783b/season-spring.png"><img src="runs/pr-167/9212783b/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (21 s) | <a href="runs/pr-167/9212783b/season-summer.png"><img src="runs/pr-167/9212783b/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (21 s) | <a href="runs/pr-167/9212783b/season-autumn.png"><img src="runs/pr-167/9212783b/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (24 s) | <a href="runs/pr-167/9212783b/season-winter.png"><img src="runs/pr-167/9212783b/season-winter.png" width="320" alt="season-winter"></a> |

## pr-140 @ `eb65b4e8` — 2026-11-29 07:54 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46231687960) · ref `feat/g17-1-game-modules` · commit [`eb65b4e8`](https://github.com/tomerab1/quat-3d/commit/eb65b4e8aa7a3227ac146b1ab2d8b5946e07d56a)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (13 s) | <a href="runs/pr-140/eb65b4e8/showcase-editor.png"><img src="runs/pr-140/eb65b4e8/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-140/eb65b4e8/editor-inspector.png"><img src="runs/pr-140/eb65b4e8/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (15 s) | <a href="runs/pr-140/eb65b4e8/showcase.png"><img src="runs/pr-140/eb65b4e8/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (61 s) | <a href="runs/pr-140/eb65b4e8/terrain.png"><img src="runs/pr-140/eb65b4e8/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (42 s) | <a href="runs/pr-140/eb65b4e8/physics.png"><img src="runs/pr-140/eb65b4e8/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (179 s) | <a href="runs/pr-140/eb65b4e8/cinematic.png"><img src="runs/pr-140/eb65b4e8/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (15 s) | <a href="runs/pr-140/eb65b4e8/sunrise.png"><img src="runs/pr-140/eb65b4e8/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-140/eb65b4e8/noon.png"><img src="runs/pr-140/eb65b4e8/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-140/eb65b4e8/sunset.png"><img src="runs/pr-140/eb65b4e8/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-140/eb65b4e8/twilight.png"><img src="runs/pr-140/eb65b4e8/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (28 s) | <a href="runs/pr-140/eb65b4e8/night.png"><img src="runs/pr-140/eb65b4e8/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-140/eb65b4e8/editor-time-of-day.png"><img src="runs/pr-140/eb65b4e8/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-140/eb65b4e8/showcase-hdri.png"><img src="runs/pr-140/eb65b4e8/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-140/eb65b4e8/mountain-forest.png"><img src="runs/pr-140/eb65b4e8/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (26 s) | <a href="runs/pr-140/eb65b4e8/season-spring.png"><img src="runs/pr-140/eb65b4e8/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (23 s) | <a href="runs/pr-140/eb65b4e8/season-summer.png"><img src="runs/pr-140/eb65b4e8/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (25 s) | <a href="runs/pr-140/eb65b4e8/season-autumn.png"><img src="runs/pr-140/eb65b4e8/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (26 s) | <a href="runs/pr-140/eb65b4e8/season-winter.png"><img src="runs/pr-140/eb65b4e8/season-winter.png" width="320" alt="season-winter"></a> |

## pr-123 @ `4d947d52` — 2026-11-29 07:52 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46230657674) · ref `feat/device-lost` · commit [`4d947d52`](https://github.com/tomerab1/quat-3d/commit/4d947d523b0cd3b07b3087cd45cdd248021bbc65)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-123/4d947d52/showcase-editor.png"><img src="runs/pr-123/4d947d52/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-123/4d947d52/editor-inspector.png"><img src="runs/pr-123/4d947d52/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-123/4d947d52/showcase.png"><img src="runs/pr-123/4d947d52/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-123/4d947d52/terrain.png"><img src="runs/pr-123/4d947d52/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-123/4d947d52/physics.png"><img src="runs/pr-123/4d947d52/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (162 s) | <a href="runs/pr-123/4d947d52/cinematic.png"><img src="runs/pr-123/4d947d52/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-123/4d947d52/sunrise.png"><img src="runs/pr-123/4d947d52/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-123/4d947d52/noon.png"><img src="runs/pr-123/4d947d52/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-123/4d947d52/sunset.png"><img src="runs/pr-123/4d947d52/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-123/4d947d52/twilight.png"><img src="runs/pr-123/4d947d52/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (26 s) | <a href="runs/pr-123/4d947d52/night.png"><img src="runs/pr-123/4d947d52/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-123/4d947d52/editor-time-of-day.png"><img src="runs/pr-123/4d947d52/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-123/4d947d52/showcase-hdri.png"><img src="runs/pr-123/4d947d52/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-123/4d947d52/mountain-forest.png"><img src="runs/pr-123/4d947d52/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-123/4d947d52/season-spring.png"><img src="runs/pr-123/4d947d52/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (21 s) | <a href="runs/pr-123/4d947d52/season-summer.png"><img src="runs/pr-123/4d947d52/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (22 s) | <a href="runs/pr-123/4d947d52/season-autumn.png"><img src="runs/pr-123/4d947d52/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (23 s) | <a href="runs/pr-123/4d947d52/season-winter.png"><img src="runs/pr-123/4d947d52/season-winter.png" width="320" alt="season-winter"></a> |

## pr-165 @ `fb37eded` — 2026-11-29 07:51 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46230325656) · ref `feat/grass-look` · commit [`fb37eded`](https://github.com/tomerab1/quat-3d/commit/fb37eded8d0a59469d2ed0a685644ebcb2452756)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/pr-165/fb37eded/showcase-editor.png"><img src="runs/pr-165/fb37eded/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-165/fb37eded/editor-inspector.png"><img src="runs/pr-165/fb37eded/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-165/fb37eded/showcase.png"><img src="runs/pr-165/fb37eded/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (74 s) | <a href="runs/pr-165/fb37eded/terrain.png"><img src="runs/pr-165/fb37eded/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (50 s) | <a href="runs/pr-165/fb37eded/physics.png"><img src="runs/pr-165/fb37eded/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (233 s) | <a href="runs/pr-165/fb37eded/cinematic.png"><img src="runs/pr-165/fb37eded/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-165/fb37eded/sunrise.png"><img src="runs/pr-165/fb37eded/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-165/fb37eded/noon.png"><img src="runs/pr-165/fb37eded/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-165/fb37eded/sunset.png"><img src="runs/pr-165/fb37eded/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (16 s) | <a href="runs/pr-165/fb37eded/twilight.png"><img src="runs/pr-165/fb37eded/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (35 s) | <a href="runs/pr-165/fb37eded/night.png"><img src="runs/pr-165/fb37eded/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-165/fb37eded/editor-time-of-day.png"><img src="runs/pr-165/fb37eded/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-165/fb37eded/showcase-hdri.png"><img src="runs/pr-165/fb37eded/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (35 s) | <a href="runs/pr-165/fb37eded/mountain-forest.png"><img src="runs/pr-165/fb37eded/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (30 s) | <a href="runs/pr-165/fb37eded/season-spring.png"><img src="runs/pr-165/fb37eded/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (29 s) | <a href="runs/pr-165/fb37eded/season-summer.png"><img src="runs/pr-165/fb37eded/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (31 s) | <a href="runs/pr-165/fb37eded/season-autumn.png"><img src="runs/pr-165/fb37eded/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (32 s) | <a href="runs/pr-165/fb37eded/season-winter.png"><img src="runs/pr-165/fb37eded/season-winter.png" width="320" alt="season-winter"></a> |

## pr-135 @ `2ffb4a08` — 2026-11-29 07:46 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46232620145) · ref `feat/g19-terrain-edits` · commit [`2ffb4a08`](https://github.com/tomerab1/quat-3d/commit/2ffb4a0819fbd1d7b674c81b8d6e13559f7e6d76)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-135/2ffb4a08/showcase-editor.png"><img src="runs/pr-135/2ffb4a08/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-135/2ffb4a08/editor-inspector.png"><img src="runs/pr-135/2ffb4a08/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-135/2ffb4a08/showcase.png"><img src="runs/pr-135/2ffb4a08/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (59 s) | <a href="runs/pr-135/2ffb4a08/terrain.png"><img src="runs/pr-135/2ffb4a08/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (42 s) | <a href="runs/pr-135/2ffb4a08/physics.png"><img src="runs/pr-135/2ffb4a08/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (178 s) | <a href="runs/pr-135/2ffb4a08/cinematic.png"><img src="runs/pr-135/2ffb4a08/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (15 s) | <a href="runs/pr-135/2ffb4a08/sunrise.png"><img src="runs/pr-135/2ffb4a08/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-135/2ffb4a08/noon.png"><img src="runs/pr-135/2ffb4a08/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-135/2ffb4a08/sunset.png"><img src="runs/pr-135/2ffb4a08/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-135/2ffb4a08/twilight.png"><img src="runs/pr-135/2ffb4a08/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (27 s) | <a href="runs/pr-135/2ffb4a08/night.png"><img src="runs/pr-135/2ffb4a08/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-135/2ffb4a08/editor-time-of-day.png"><img src="runs/pr-135/2ffb4a08/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-135/2ffb4a08/showcase-hdri.png"><img src="runs/pr-135/2ffb4a08/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-135/2ffb4a08/mountain-forest.png"><img src="runs/pr-135/2ffb4a08/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (28 s) | <a href="runs/pr-135/2ffb4a08/terrain-edits.png"><img src="runs/pr-135/2ffb4a08/terrain-edits.png" width="320" alt="terrain-edits"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (26 s) | <a href="runs/pr-135/2ffb4a08/season-spring.png"><img src="runs/pr-135/2ffb4a08/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (23 s) | <a href="runs/pr-135/2ffb4a08/season-summer.png"><img src="runs/pr-135/2ffb4a08/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (24 s) | <a href="runs/pr-135/2ffb4a08/season-autumn.png"><img src="runs/pr-135/2ffb4a08/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (27 s) | <a href="runs/pr-135/2ffb4a08/season-winter.png"><img src="runs/pr-135/2ffb4a08/season-winter.png" width="320" alt="season-winter"></a> |

## pr-145 @ `93bfc2c7` — 2026-11-29 07:45 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46230410503) · ref `feat/r13-3-clouds-v2` · commit [`93bfc2c7`](https://github.com/tomerab1/quat-3d/commit/93bfc2c744cbc680debb7e66075c86e9ddd178e1)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-145/93bfc2c7/showcase-editor.png"><img src="runs/pr-145/93bfc2c7/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-145/93bfc2c7/editor-inspector.png"><img src="runs/pr-145/93bfc2c7/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-145/93bfc2c7/showcase.png"><img src="runs/pr-145/93bfc2c7/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (63 s) | <a href="runs/pr-145/93bfc2c7/terrain.png"><img src="runs/pr-145/93bfc2c7/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (56 s) | <a href="runs/pr-145/93bfc2c7/physics.png"><img src="runs/pr-145/93bfc2c7/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (164 s) | <a href="runs/pr-145/93bfc2c7/cinematic.png"><img src="runs/pr-145/93bfc2c7/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (19 s) | <a href="runs/pr-145/93bfc2c7/sunrise.png"><img src="runs/pr-145/93bfc2c7/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (22 s) | <a href="runs/pr-145/93bfc2c7/noon.png"><img src="runs/pr-145/93bfc2c7/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (22 s) | <a href="runs/pr-145/93bfc2c7/sunset.png"><img src="runs/pr-145/93bfc2c7/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (18 s) | <a href="runs/pr-145/93bfc2c7/twilight.png"><img src="runs/pr-145/93bfc2c7/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (26 s) | <a href="runs/pr-145/93bfc2c7/night.png"><img src="runs/pr-145/93bfc2c7/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (15 s) | <a href="runs/pr-145/93bfc2c7/editor-time-of-day.png"><img src="runs/pr-145/93bfc2c7/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-145/93bfc2c7/showcase-hdri.png"><img src="runs/pr-145/93bfc2c7/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (32 s) | <a href="runs/pr-145/93bfc2c7/mountain-forest.png"><img src="runs/pr-145/93bfc2c7/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `clouds-clear` — Clouds v2: clear sky, fair-weather cumuli under cirrus | ok (25 s) | <a href="runs/pr-145/93bfc2c7/clouds-clear.png"><img src="runs/pr-145/93bfc2c7/clouds-clear.png" width="320" alt="clouds-clear"></a> |
| `clouds-cumulus` — Clouds v2: a cumulus field | ok (28 s) | <a href="runs/pr-145/93bfc2c7/clouds-cumulus.png"><img src="runs/pr-145/93bfc2c7/clouds-cumulus.png" width="320" alt="clouds-cumulus"></a> |
| `clouds-overcast` — Clouds v2: overcast stratocumulus deck | ok (35 s) | <a href="runs/pr-145/93bfc2c7/clouds-overcast.png"><img src="runs/pr-145/93bfc2c7/clouds-overcast.png" width="320" alt="clouds-overcast"></a> |
| `clouds-sunset` — Clouds v2: cumulus at sunset (world clock) | ok (34 s) | <a href="runs/pr-145/93bfc2c7/clouds-sunset.png"><img src="runs/pr-145/93bfc2c7/clouds-sunset.png" width="320" alt="clouds-sunset"></a> |
| `foggy-valley` — Volumetric fog: a foggy valley in the mountain scene at sunrise | ok (29 s) | <a href="runs/pr-145/93bfc2c7/foggy-valley.png"><img src="runs/pr-145/93bfc2c7/foggy-valley.png" width="320" alt="foggy-valley"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (27 s) | <a href="runs/pr-145/93bfc2c7/season-spring.png"><img src="runs/pr-145/93bfc2c7/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (21 s) | <a href="runs/pr-145/93bfc2c7/season-summer.png"><img src="runs/pr-145/93bfc2c7/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (31 s) | <a href="runs/pr-145/93bfc2c7/season-autumn.png"><img src="runs/pr-145/93bfc2c7/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (36 s) | <a href="runs/pr-145/93bfc2c7/season-winter.png"><img src="runs/pr-145/93bfc2c7/season-winter.png" width="320" alt="season-winter"></a> |

## pr-171 @ `7f9e0063` — 2026-11-29 07:45 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46230785896) · ref `feat/r25-2-seasonal-materials` · commit [`7f9e0063`](https://github.com/tomerab1/quat-3d/commit/7f9e00632c46ab3c3e447acea150c96ab30f6ae8)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-171/7f9e0063/showcase-editor.png"><img src="runs/pr-171/7f9e0063/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-171/7f9e0063/editor-inspector.png"><img src="runs/pr-171/7f9e0063/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-171/7f9e0063/showcase.png"><img src="runs/pr-171/7f9e0063/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (59 s) | <a href="runs/pr-171/7f9e0063/terrain.png"><img src="runs/pr-171/7f9e0063/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (42 s) | <a href="runs/pr-171/7f9e0063/physics.png"><img src="runs/pr-171/7f9e0063/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (179 s) | <a href="runs/pr-171/7f9e0063/cinematic.png"><img src="runs/pr-171/7f9e0063/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-171/7f9e0063/sunrise.png"><img src="runs/pr-171/7f9e0063/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-171/7f9e0063/noon.png"><img src="runs/pr-171/7f9e0063/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-171/7f9e0063/sunset.png"><img src="runs/pr-171/7f9e0063/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-171/7f9e0063/twilight.png"><img src="runs/pr-171/7f9e0063/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (27 s) | <a href="runs/pr-171/7f9e0063/night.png"><img src="runs/pr-171/7f9e0063/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-171/7f9e0063/editor-time-of-day.png"><img src="runs/pr-171/7f9e0063/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-171/7f9e0063/showcase-hdri.png"><img src="runs/pr-171/7f9e0063/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-171/7f9e0063/mountain-forest.png"><img src="runs/pr-171/7f9e0063/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (25 s) | <a href="runs/pr-171/7f9e0063/season-spring.png"><img src="runs/pr-171/7f9e0063/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (23 s) | <a href="runs/pr-171/7f9e0063/season-summer.png"><img src="runs/pr-171/7f9e0063/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, wet ground after showers | ok (24 s) | <a href="runs/pr-171/7f9e0063/season-autumn.png"><img src="runs/pr-171/7f9e0063/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (26 s) | <a href="runs/pr-171/7f9e0063/season-winter.png"><img src="runs/pr-171/7f9e0063/season-winter.png" width="320" alt="season-winter"></a> |

## pr-148 @ `b81fff07` — 2026-11-29 07:44 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46234607599) · ref `feat/r23-2-dynamic-meshes` · commit [`b81fff07`](https://github.com/tomerab1/quat-3d/commit/b81fff074171fbbcefaaaff2d6fece20a149c159)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (8 s) | <a href="runs/pr-148/b81fff07/showcase-editor.png"><img src="runs/pr-148/b81fff07/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (7 s) | <a href="runs/pr-148/b81fff07/editor-inspector.png"><img src="runs/pr-148/b81fff07/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (10 s) | <a href="runs/pr-148/b81fff07/showcase.png"><img src="runs/pr-148/b81fff07/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (44 s) | <a href="runs/pr-148/b81fff07/terrain.png"><img src="runs/pr-148/b81fff07/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (31 s) | <a href="runs/pr-148/b81fff07/physics.png"><img src="runs/pr-148/b81fff07/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (123 s) | <a href="runs/pr-148/b81fff07/cinematic.png"><img src="runs/pr-148/b81fff07/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (11 s) | <a href="runs/pr-148/b81fff07/sunrise.png"><img src="runs/pr-148/b81fff07/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (10 s) | <a href="runs/pr-148/b81fff07/noon.png"><img src="runs/pr-148/b81fff07/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (10 s) | <a href="runs/pr-148/b81fff07/sunset.png"><img src="runs/pr-148/b81fff07/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (10 s) | <a href="runs/pr-148/b81fff07/twilight.png"><img src="runs/pr-148/b81fff07/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (20 s) | <a href="runs/pr-148/b81fff07/night.png"><img src="runs/pr-148/b81fff07/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (7 s) | <a href="runs/pr-148/b81fff07/editor-time-of-day.png"><img src="runs/pr-148/b81fff07/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (13 s) | <a href="runs/pr-148/b81fff07/showcase-hdri.png"><img src="runs/pr-148/b81fff07/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (21 s) | <a href="runs/pr-148/b81fff07/mountain-forest.png"><img src="runs/pr-148/b81fff07/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (8 s) | <a href="runs/pr-148/b81fff07/procedural-village.png"><img src="runs/pr-148/b81fff07/procedural-village.png" width="320" alt="procedural-village"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (19 s) | <a href="runs/pr-148/b81fff07/season-spring.png"><img src="runs/pr-148/b81fff07/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (17 s) | <a href="runs/pr-148/b81fff07/season-summer.png"><img src="runs/pr-148/b81fff07/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (18 s) | <a href="runs/pr-148/b81fff07/season-autumn.png"><img src="runs/pr-148/b81fff07/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (20 s) | <a href="runs/pr-148/b81fff07/season-winter.png"><img src="runs/pr-148/b81fff07/season-winter.png" width="320" alt="season-winter"></a> |

## pr-150 @ `58f20ffa` — 2026-11-29 07:44 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46230615252) · ref `feat/terrain-materials` · commit [`58f20ffa`](https://github.com/tomerab1/quat-3d/commit/58f20ffa9f3009bb9f7bc856f4596f38c54a95ba)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-150/58f20ffa/showcase-editor.png"><img src="runs/pr-150/58f20ffa/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-150/58f20ffa/editor-inspector.png"><img src="runs/pr-150/58f20ffa/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-150/58f20ffa/showcase.png"><img src="runs/pr-150/58f20ffa/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (129 s) | <a href="runs/pr-150/58f20ffa/terrain.png"><img src="runs/pr-150/58f20ffa/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-150/58f20ffa/physics.png"><img src="runs/pr-150/58f20ffa/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/pr-150/58f20ffa/cinematic.png"><img src="runs/pr-150/58f20ffa/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-150/58f20ffa/sunrise.png"><img src="runs/pr-150/58f20ffa/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-150/58f20ffa/noon.png"><img src="runs/pr-150/58f20ffa/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-150/58f20ffa/sunset.png"><img src="runs/pr-150/58f20ffa/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-150/58f20ffa/twilight.png"><img src="runs/pr-150/58f20ffa/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (64 s) | <a href="runs/pr-150/58f20ffa/night.png"><img src="runs/pr-150/58f20ffa/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-150/58f20ffa/editor-time-of-day.png"><img src="runs/pr-150/58f20ffa/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-150/58f20ffa/showcase-hdri.png"><img src="runs/pr-150/58f20ffa/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (64 s) | <a href="runs/pr-150/58f20ffa/mountain-forest.png"><img src="runs/pr-150/58f20ffa/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-materials` — Terrain materials (R26.1): meadow hill, rock ridges, dirt in gullies, GPU grass | ok (84 s) | <a href="runs/pr-150/58f20ffa/terrain-materials.png"><img src="runs/pr-150/58f20ffa/terrain-materials.png" width="320" alt="terrain-materials"></a> |
| `terrain-forest` — Fir forest on forest-floor terrain (R26.1 + hashed alpha foliage R26.3) | ok (184 s) | <a href="runs/pr-150/58f20ffa/terrain-forest.png"><img src="runs/pr-150/58f20ffa/terrain-forest.png" width="320" alt="terrain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (47 s) | <a href="runs/pr-150/58f20ffa/season-spring.png"><img src="runs/pr-150/58f20ffa/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (45 s) | <a href="runs/pr-150/58f20ffa/season-summer.png"><img src="runs/pr-150/58f20ffa/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (46 s) | <a href="runs/pr-150/58f20ffa/season-autumn.png"><img src="runs/pr-150/58f20ffa/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (49 s) | <a href="runs/pr-150/58f20ffa/season-winter.png"><img src="runs/pr-150/58f20ffa/season-winter.png" width="320" alt="season-winter"></a> |

## pr-178 @ `f30f580c` — 2026-11-29 07:26 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46227024337) · ref `feat/r26-4-aerial-perspective` · commit [`f30f580c`](https://github.com/tomerab1/quat-3d/commit/f30f580cbdec8c3f1428069d6652b8335a4b6f1a)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/pr-178/f30f580c/showcase-editor.png"><img src="runs/pr-178/f30f580c/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (13 s) | <a href="runs/pr-178/f30f580c/editor-inspector.png"><img src="runs/pr-178/f30f580c/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-178/f30f580c/showcase.png"><img src="runs/pr-178/f30f580c/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (65 s) | <a href="runs/pr-178/f30f580c/terrain.png"><img src="runs/pr-178/f30f580c/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (57 s) | <a href="runs/pr-178/f30f580c/physics.png"><img src="runs/pr-178/f30f580c/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (165 s) | <a href="runs/pr-178/f30f580c/cinematic.png"><img src="runs/pr-178/f30f580c/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (19 s) | <a href="runs/pr-178/f30f580c/sunrise.png"><img src="runs/pr-178/f30f580c/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (22 s) | <a href="runs/pr-178/f30f580c/noon.png"><img src="runs/pr-178/f30f580c/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (22 s) | <a href="runs/pr-178/f30f580c/sunset.png"><img src="runs/pr-178/f30f580c/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (18 s) | <a href="runs/pr-178/f30f580c/twilight.png"><img src="runs/pr-178/f30f580c/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (27 s) | <a href="runs/pr-178/f30f580c/night.png"><img src="runs/pr-178/f30f580c/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (16 s) | <a href="runs/pr-178/f30f580c/editor-time-of-day.png"><img src="runs/pr-178/f30f580c/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (20 s) | <a href="runs/pr-178/f30f580c/showcase-hdri.png"><img src="runs/pr-178/f30f580c/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (32 s) | <a href="runs/pr-178/f30f580c/mountain-forest.png"><img src="runs/pr-178/f30f580c/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `clouds-clear` — Clouds v2: clear sky, fair-weather cumuli under cirrus | ok (25 s) | <a href="runs/pr-178/f30f580c/clouds-clear.png"><img src="runs/pr-178/f30f580c/clouds-clear.png" width="320" alt="clouds-clear"></a> |
| `clouds-cumulus` — Clouds v2: a cumulus field | ok (29 s) | <a href="runs/pr-178/f30f580c/clouds-cumulus.png"><img src="runs/pr-178/f30f580c/clouds-cumulus.png" width="320" alt="clouds-cumulus"></a> |
| `clouds-overcast` — Clouds v2: overcast stratocumulus deck | ok (36 s) | <a href="runs/pr-178/f30f580c/clouds-overcast.png"><img src="runs/pr-178/f30f580c/clouds-overcast.png" width="320" alt="clouds-overcast"></a> |
| `clouds-sunset` — Clouds v2: cumulus at sunset (world clock) | ok (35 s) | <a href="runs/pr-178/f30f580c/clouds-sunset.png"><img src="runs/pr-178/f30f580c/clouds-sunset.png" width="320" alt="clouds-sunset"></a> |
| `foggy-valley` — Volumetric fog: a foggy valley in the mountain scene at sunrise | ok (30 s) | <a href="runs/pr-178/f30f580c/foggy-valley.png"><img src="runs/pr-178/f30f580c/foggy-valley.png" width="320" alt="foggy-valley"></a> |
| `vista-haze-noon` — Aerial perspective: ranges receding into blue haze at midday, valley mist | ok (36 s) | <a href="runs/pr-178/f30f580c/vista-haze-noon.png"><img src="runs/pr-178/f30f580c/vista-haze-noon.png" width="320" alt="vista-haze-noon"></a> |
| `vista-haze-sunset` — Aerial perspective at sunset: warm haze toward the sun, layered ridges | ok (38 s) | <a href="runs/pr-178/f30f580c/vista-haze-sunset.png"><img src="runs/pr-178/f30f580c/vista-haze-sunset.png" width="320" alt="vista-haze-sunset"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (28 s) | <a href="runs/pr-178/f30f580c/season-spring.png"><img src="runs/pr-178/f30f580c/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (21 s) | <a href="runs/pr-178/f30f580c/season-summer.png"><img src="runs/pr-178/f30f580c/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (34 s) | <a href="runs/pr-178/f30f580c/season-autumn.png"><img src="runs/pr-178/f30f580c/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (35 s) | <a href="runs/pr-178/f30f580c/season-winter.png"><img src="runs/pr-178/f30f580c/season-winter.png" width="320" alt="season-winter"></a> |

## pr-209 @ `0c8a789a` — 2026-11-29 06:54 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46229483263) · ref `feat/a11-2-1-season-transitions` · commit [`0c8a789a`](https://github.com/tomerab1/quat-3d/commit/0c8a789a7824f292ac5cad80e24801b59247944f)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/pr-209/0c8a789a/showcase-editor.png"><img src="runs/pr-209/0c8a789a/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-209/0c8a789a/editor-inspector.png"><img src="runs/pr-209/0c8a789a/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-209/0c8a789a/showcase.png"><img src="runs/pr-209/0c8a789a/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (71 s) | <a href="runs/pr-209/0c8a789a/terrain.png"><img src="runs/pr-209/0c8a789a/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (56 s) | <a href="runs/pr-209/0c8a789a/physics.png"><img src="runs/pr-209/0c8a789a/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (216 s) | <a href="runs/pr-209/0c8a789a/cinematic.png"><img src="runs/pr-209/0c8a789a/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-209/0c8a789a/sunrise.png"><img src="runs/pr-209/0c8a789a/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/pr-209/0c8a789a/noon.png"><img src="runs/pr-209/0c8a789a/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/pr-209/0c8a789a/sunset.png"><img src="runs/pr-209/0c8a789a/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (17 s) | <a href="runs/pr-209/0c8a789a/twilight.png"><img src="runs/pr-209/0c8a789a/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (33 s) | <a href="runs/pr-209/0c8a789a/night.png"><img src="runs/pr-209/0c8a789a/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-209/0c8a789a/editor-time-of-day.png"><img src="runs/pr-209/0c8a789a/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-209/0c8a789a/showcase-hdri.png"><img src="runs/pr-209/0c8a789a/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (34 s) | <a href="runs/pr-209/0c8a789a/mountain-forest.png"><img src="runs/pr-209/0c8a789a/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (30 s) | <a href="runs/pr-209/0c8a789a/season-spring.png"><img src="runs/pr-209/0c8a789a/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (27 s) | <a href="runs/pr-209/0c8a789a/season-summer.png"><img src="runs/pr-209/0c8a789a/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (27 s) | <a href="runs/pr-209/0c8a789a/season-autumn.png"><img src="runs/pr-209/0c8a789a/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (30 s) | <a href="runs/pr-209/0c8a789a/season-winter.png"><img src="runs/pr-209/0c8a789a/season-winter.png" width="320" alt="season-winter"></a> |

## pr-183 @ `ec3554d6` — 2026-11-29 06:48 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46225966963) · ref `feat/r26-2-terrain-cdlod` · commit [`ec3554d6`](https://github.com/tomerab1/quat-3d/commit/ec3554d6ce29e0187bf2b86386fe00be7f56bab3)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-183/ec3554d6/showcase-editor.png"><img src="runs/pr-183/ec3554d6/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-183/ec3554d6/editor-inspector.png"><img src="runs/pr-183/ec3554d6/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-183/ec3554d6/showcase.png"><img src="runs/pr-183/ec3554d6/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-183/ec3554d6/terrain.png"><img src="runs/pr-183/ec3554d6/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-183/ec3554d6/physics.png"><img src="runs/pr-183/ec3554d6/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (164 s) | <a href="runs/pr-183/ec3554d6/cinematic.png"><img src="runs/pr-183/ec3554d6/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-183/ec3554d6/sunrise.png"><img src="runs/pr-183/ec3554d6/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-183/ec3554d6/noon.png"><img src="runs/pr-183/ec3554d6/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-183/ec3554d6/sunset.png"><img src="runs/pr-183/ec3554d6/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-183/ec3554d6/twilight.png"><img src="runs/pr-183/ec3554d6/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (26 s) | <a href="runs/pr-183/ec3554d6/night.png"><img src="runs/pr-183/ec3554d6/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-183/ec3554d6/editor-time-of-day.png"><img src="runs/pr-183/ec3554d6/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-183/ec3554d6/showcase-hdri.png"><img src="runs/pr-183/ec3554d6/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (25 s) | <a href="runs/pr-183/ec3554d6/mountain-forest.png"><img src="runs/pr-183/ec3554d6/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `horizon` — Streamed terrain with the CDLOD far field to a 40 km horizon, from 1.7 km up (R27.2) | ok (59 s) | <a href="runs/pr-183/ec3554d6/horizon.png"><img src="runs/pr-183/ec3554d6/horizon.png" width="320" alt="horizon"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (22 s) | <a href="runs/pr-183/ec3554d6/season-spring.png"><img src="runs/pr-183/ec3554d6/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (21 s) | <a href="runs/pr-183/ec3554d6/season-summer.png"><img src="runs/pr-183/ec3554d6/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (22 s) | <a href="runs/pr-183/ec3554d6/season-autumn.png"><img src="runs/pr-183/ec3554d6/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (24 s) | <a href="runs/pr-183/ec3554d6/season-winter.png"><img src="runs/pr-183/ec3554d6/season-winter.png" width="320" alt="season-winter"></a> |

## pr-148 @ `d92a4ec7` — 2026-11-29 06:47 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46226538500) · ref `feat/r23-2-dynamic-meshes` · commit [`d92a4ec7`](https://github.com/tomerab1/quat-3d/commit/d92a4ec7c455876ad96b7e2831a20435b07d3fd3)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-148/d92a4ec7/showcase-editor.png"><img src="runs/pr-148/d92a4ec7/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-148/d92a4ec7/editor-inspector.png"><img src="runs/pr-148/d92a4ec7/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-148/d92a4ec7/showcase.png"><img src="runs/pr-148/d92a4ec7/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (74 s) | <a href="runs/pr-148/d92a4ec7/terrain.png"><img src="runs/pr-148/d92a4ec7/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (51 s) | <a href="runs/pr-148/d92a4ec7/physics.png"><img src="runs/pr-148/d92a4ec7/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (232 s) | <a href="runs/pr-148/d92a4ec7/cinematic.png"><img src="runs/pr-148/d92a4ec7/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-148/d92a4ec7/sunrise.png"><img src="runs/pr-148/d92a4ec7/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-148/d92a4ec7/noon.png"><img src="runs/pr-148/d92a4ec7/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-148/d92a4ec7/sunset.png"><img src="runs/pr-148/d92a4ec7/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (16 s) | <a href="runs/pr-148/d92a4ec7/twilight.png"><img src="runs/pr-148/d92a4ec7/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (34 s) | <a href="runs/pr-148/d92a4ec7/night.png"><img src="runs/pr-148/d92a4ec7/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-148/d92a4ec7/editor-time-of-day.png"><img src="runs/pr-148/d92a4ec7/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-148/d92a4ec7/showcase-hdri.png"><img src="runs/pr-148/d92a4ec7/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (36 s) | <a href="runs/pr-148/d92a4ec7/mountain-forest.png"><img src="runs/pr-148/d92a4ec7/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (14 s) | <a href="runs/pr-148/d92a4ec7/procedural-village.png"><img src="runs/pr-148/d92a4ec7/procedural-village.png" width="320" alt="procedural-village"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (32 s) | <a href="runs/pr-148/d92a4ec7/season-spring.png"><img src="runs/pr-148/d92a4ec7/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (29 s) | <a href="runs/pr-148/d92a4ec7/season-summer.png"><img src="runs/pr-148/d92a4ec7/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (30 s) | <a href="runs/pr-148/d92a4ec7/season-autumn.png"><img src="runs/pr-148/d92a4ec7/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (31 s) | <a href="runs/pr-148/d92a4ec7/season-winter.png"><img src="runs/pr-148/d92a4ec7/season-winter.png" width="320" alt="season-winter"></a> |

## pr-140 @ `4f062b77` — 2026-11-29 06:44 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46228831973) · ref `feat/g17-1-game-modules` · commit [`4f062b77`](https://github.com/tomerab1/quat-3d/commit/4f062b77a8ec002b49b8c5174e81bf9767f6712f)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-140/4f062b77/showcase-editor.png"><img src="runs/pr-140/4f062b77/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-140/4f062b77/editor-inspector.png"><img src="runs/pr-140/4f062b77/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-140/4f062b77/showcase.png"><img src="runs/pr-140/4f062b77/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-140/4f062b77/terrain.png"><img src="runs/pr-140/4f062b77/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-140/4f062b77/physics.png"><img src="runs/pr-140/4f062b77/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (164 s) | <a href="runs/pr-140/4f062b77/cinematic.png"><img src="runs/pr-140/4f062b77/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-140/4f062b77/sunrise.png"><img src="runs/pr-140/4f062b77/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-140/4f062b77/noon.png"><img src="runs/pr-140/4f062b77/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-140/4f062b77/sunset.png"><img src="runs/pr-140/4f062b77/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-140/4f062b77/twilight.png"><img src="runs/pr-140/4f062b77/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-140/4f062b77/night.png"><img src="runs/pr-140/4f062b77/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-140/4f062b77/editor-time-of-day.png"><img src="runs/pr-140/4f062b77/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-140/4f062b77/showcase-hdri.png"><img src="runs/pr-140/4f062b77/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-140/4f062b77/mountain-forest.png"><img src="runs/pr-140/4f062b77/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (24 s) | <a href="runs/pr-140/4f062b77/season-spring.png"><img src="runs/pr-140/4f062b77/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (21 s) | <a href="runs/pr-140/4f062b77/season-summer.png"><img src="runs/pr-140/4f062b77/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (21 s) | <a href="runs/pr-140/4f062b77/season-autumn.png"><img src="runs/pr-140/4f062b77/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (24 s) | <a href="runs/pr-140/4f062b77/season-winter.png"><img src="runs/pr-140/4f062b77/season-winter.png" width="320" alt="season-winter"></a> |

## pr-169 @ `48089491` — 2026-11-29 06:44 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46231221277) · ref `feat/r13-2-precipitation` · commit [`48089491`](https://github.com/tomerab1/quat-3d/commit/4808949110aa922dd3ab257d5fb62daa51cd0517)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-169/48089491/showcase-editor.png"><img src="runs/pr-169/48089491/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-169/48089491/editor-inspector.png"><img src="runs/pr-169/48089491/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-169/48089491/showcase.png"><img src="runs/pr-169/48089491/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-169/48089491/terrain.png"><img src="runs/pr-169/48089491/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (42 s) | <a href="runs/pr-169/48089491/physics.png"><img src="runs/pr-169/48089491/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (161 s) | <a href="runs/pr-169/48089491/cinematic.png"><img src="runs/pr-169/48089491/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-169/48089491/sunrise.png"><img src="runs/pr-169/48089491/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-169/48089491/noon.png"><img src="runs/pr-169/48089491/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-169/48089491/sunset.png"><img src="runs/pr-169/48089491/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-169/48089491/twilight.png"><img src="runs/pr-169/48089491/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-169/48089491/night.png"><img src="runs/pr-169/48089491/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-169/48089491/editor-time-of-day.png"><img src="runs/pr-169/48089491/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-169/48089491/showcase-hdri.png"><img src="runs/pr-169/48089491/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-169/48089491/mountain-forest.png"><img src="runs/pr-169/48089491/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | crashed (exit 1) (1 s) | — |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | crashed (exit 1) (1 s) | — |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | crashed (exit 1) (1 s) | — |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (21 s) | <a href="runs/pr-169/48089491/season-spring.png"><img src="runs/pr-169/48089491/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (19 s) | <a href="runs/pr-169/48089491/season-summer.png"><img src="runs/pr-169/48089491/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (21 s) | <a href="runs/pr-169/48089491/season-autumn.png"><img src="runs/pr-169/48089491/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (23 s) | <a href="runs/pr-169/48089491/season-winter.png"><img src="runs/pr-169/48089491/season-winter.png" width="320" alt="season-winter"></a> |

## pr-163 @ `4d3b2fef` — 2026-11-29 06:43 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46226250307) · ref `feat/r9-5-curve-placement` · commit [`4d3b2fef`](https://github.com/tomerab1/quat-3d/commit/4d3b2fef416b0448cdf948cf2cb79cfab797572a)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (8 s) | <a href="runs/pr-163/4d3b2fef/showcase-editor.png"><img src="runs/pr-163/4d3b2fef/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (7 s) | <a href="runs/pr-163/4d3b2fef/editor-inspector.png"><img src="runs/pr-163/4d3b2fef/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-163/4d3b2fef/showcase.png"><img src="runs/pr-163/4d3b2fef/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (46 s) | <a href="runs/pr-163/4d3b2fef/terrain.png"><img src="runs/pr-163/4d3b2fef/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (33 s) | <a href="runs/pr-163/4d3b2fef/physics.png"><img src="runs/pr-163/4d3b2fef/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (126 s) | <a href="runs/pr-163/4d3b2fef/cinematic.png"><img src="runs/pr-163/4d3b2fef/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (11 s) | <a href="runs/pr-163/4d3b2fef/sunrise.png"><img src="runs/pr-163/4d3b2fef/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (10 s) | <a href="runs/pr-163/4d3b2fef/noon.png"><img src="runs/pr-163/4d3b2fef/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (10 s) | <a href="runs/pr-163/4d3b2fef/sunset.png"><img src="runs/pr-163/4d3b2fef/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (9 s) | <a href="runs/pr-163/4d3b2fef/twilight.png"><img src="runs/pr-163/4d3b2fef/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (21 s) | <a href="runs/pr-163/4d3b2fef/night.png"><img src="runs/pr-163/4d3b2fef/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (8 s) | <a href="runs/pr-163/4d3b2fef/editor-time-of-day.png"><img src="runs/pr-163/4d3b2fef/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (14 s) | <a href="runs/pr-163/4d3b2fef/showcase-hdri.png"><img src="runs/pr-163/4d3b2fef/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (21 s) | <a href="runs/pr-163/4d3b2fef/mountain-forest.png"><img src="runs/pr-163/4d3b2fef/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (20 s) | <a href="runs/pr-163/4d3b2fef/season-spring.png"><img src="runs/pr-163/4d3b2fef/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (18 s) | <a href="runs/pr-163/4d3b2fef/season-summer.png"><img src="runs/pr-163/4d3b2fef/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (18 s) | <a href="runs/pr-163/4d3b2fef/season-autumn.png"><img src="runs/pr-163/4d3b2fef/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (20 s) | <a href="runs/pr-163/4d3b2fef/season-winter.png"><img src="runs/pr-163/4d3b2fef/season-winter.png" width="320" alt="season-winter"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (21 s) | <a href="runs/pr-163/4d3b2fef/scatter-curves.png"><img src="runs/pr-163/4d3b2fef/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-123 @ `b93b030b` — 2026-11-29 06:40 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46227148849) · ref `feat/device-lost` · commit [`b93b030b`](https://github.com/tomerab1/quat-3d/commit/b93b030b26d2b07be5081a2d42d77c34d915373a)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-123/b93b030b/showcase-editor.png"><img src="runs/pr-123/b93b030b/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-123/b93b030b/editor-inspector.png"><img src="runs/pr-123/b93b030b/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-123/b93b030b/showcase.png"><img src="runs/pr-123/b93b030b/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (60 s) | <a href="runs/pr-123/b93b030b/terrain.png"><img src="runs/pr-123/b93b030b/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (42 s) | <a href="runs/pr-123/b93b030b/physics.png"><img src="runs/pr-123/b93b030b/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (179 s) | <a href="runs/pr-123/b93b030b/cinematic.png"><img src="runs/pr-123/b93b030b/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-123/b93b030b/sunrise.png"><img src="runs/pr-123/b93b030b/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-123/b93b030b/noon.png"><img src="runs/pr-123/b93b030b/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-123/b93b030b/sunset.png"><img src="runs/pr-123/b93b030b/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-123/b93b030b/twilight.png"><img src="runs/pr-123/b93b030b/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (27 s) | <a href="runs/pr-123/b93b030b/night.png"><img src="runs/pr-123/b93b030b/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-123/b93b030b/editor-time-of-day.png"><img src="runs/pr-123/b93b030b/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (20 s) | <a href="runs/pr-123/b93b030b/showcase-hdri.png"><img src="runs/pr-123/b93b030b/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-123/b93b030b/mountain-forest.png"><img src="runs/pr-123/b93b030b/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (26 s) | <a href="runs/pr-123/b93b030b/season-spring.png"><img src="runs/pr-123/b93b030b/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (23 s) | <a href="runs/pr-123/b93b030b/season-summer.png"><img src="runs/pr-123/b93b030b/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (25 s) | <a href="runs/pr-123/b93b030b/season-autumn.png"><img src="runs/pr-123/b93b030b/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (26 s) | <a href="runs/pr-123/b93b030b/season-winter.png"><img src="runs/pr-123/b93b030b/season-winter.png" width="320" alt="season-winter"></a> |

## master @ `dfcdaf61` — 2026-11-29 06:33 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46226237848) · ref `master` · commit [`dfcdaf61`](https://github.com/tomerab1/quat-3d/commit/dfcdaf61ede6ab577859378ed5f28b838d5a5364)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/master/dfcdaf61/showcase-editor.png"><img src="runs/master/dfcdaf61/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/master/dfcdaf61/editor-inspector.png"><img src="runs/master/dfcdaf61/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/master/dfcdaf61/showcase.png"><img src="runs/master/dfcdaf61/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/master/dfcdaf61/terrain.png"><img src="runs/master/dfcdaf61/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/master/dfcdaf61/physics.png"><img src="runs/master/dfcdaf61/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (161 s) | <a href="runs/master/dfcdaf61/cinematic.png"><img src="runs/master/dfcdaf61/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/master/dfcdaf61/sunrise.png"><img src="runs/master/dfcdaf61/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/master/dfcdaf61/noon.png"><img src="runs/master/dfcdaf61/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/master/dfcdaf61/sunset.png"><img src="runs/master/dfcdaf61/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (12 s) | <a href="runs/master/dfcdaf61/twilight.png"><img src="runs/master/dfcdaf61/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (26 s) | <a href="runs/master/dfcdaf61/night.png"><img src="runs/master/dfcdaf61/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/master/dfcdaf61/editor-time-of-day.png"><img src="runs/master/dfcdaf61/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/master/dfcdaf61/showcase-hdri.png"><img src="runs/master/dfcdaf61/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/master/dfcdaf61/mountain-forest.png"><img src="runs/master/dfcdaf61/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (22 s) | <a href="runs/master/dfcdaf61/season-spring.png"><img src="runs/master/dfcdaf61/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (20 s) | <a href="runs/master/dfcdaf61/season-summer.png"><img src="runs/master/dfcdaf61/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (22 s) | <a href="runs/master/dfcdaf61/season-autumn.png"><img src="runs/master/dfcdaf61/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (23 s) | <a href="runs/master/dfcdaf61/season-winter.png"><img src="runs/master/dfcdaf61/season-winter.png" width="320" alt="season-winter"></a> |

## pr-167 @ `db4bd6fb` — 2026-11-29 06:07 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46225988780) · ref `feat/r9-4-2-lod` · commit [`db4bd6fb`](https://github.com/tomerab1/quat-3d/commit/db4bd6fbd59c1ea84da3db9b525744ef7d672b15)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-167/db4bd6fb/showcase-editor.png"><img src="runs/pr-167/db4bd6fb/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-167/db4bd6fb/editor-inspector.png"><img src="runs/pr-167/db4bd6fb/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-167/db4bd6fb/showcase.png"><img src="runs/pr-167/db4bd6fb/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-167/db4bd6fb/terrain.png"><img src="runs/pr-167/db4bd6fb/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-167/db4bd6fb/physics.png"><img src="runs/pr-167/db4bd6fb/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (164 s) | <a href="runs/pr-167/db4bd6fb/cinematic.png"><img src="runs/pr-167/db4bd6fb/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-167/db4bd6fb/sunrise.png"><img src="runs/pr-167/db4bd6fb/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-167/db4bd6fb/noon.png"><img src="runs/pr-167/db4bd6fb/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-167/db4bd6fb/sunset.png"><img src="runs/pr-167/db4bd6fb/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-167/db4bd6fb/twilight.png"><img src="runs/pr-167/db4bd6fb/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-167/db4bd6fb/night.png"><img src="runs/pr-167/db4bd6fb/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-167/db4bd6fb/editor-time-of-day.png"><img src="runs/pr-167/db4bd6fb/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-167/db4bd6fb/showcase-hdri.png"><img src="runs/pr-167/db4bd6fb/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-167/db4bd6fb/mountain-forest.png"><img src="runs/pr-167/db4bd6fb/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (22 s) | <a href="runs/pr-167/db4bd6fb/season-spring.png"><img src="runs/pr-167/db4bd6fb/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (20 s) | <a href="runs/pr-167/db4bd6fb/season-summer.png"><img src="runs/pr-167/db4bd6fb/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (22 s) | <a href="runs/pr-167/db4bd6fb/season-autumn.png"><img src="runs/pr-167/db4bd6fb/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (24 s) | <a href="runs/pr-167/db4bd6fb/season-winter.png"><img src="runs/pr-167/db4bd6fb/season-winter.png" width="320" alt="season-winter"></a> |

## pr-181 @ `6bd0f740` — 2026-11-29 05:58 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46227015829) · ref `feat/r26-1-terrain-synthesis` · commit [`6bd0f740`](https://github.com/tomerab1/quat-3d/commit/6bd0f740384e60817ab5fb87e2a46eb3192ce0ef)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-181/6bd0f740/showcase-editor.png"><img src="runs/pr-181/6bd0f740/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/pr-181/6bd0f740/editor-inspector.png"><img src="runs/pr-181/6bd0f740/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-181/6bd0f740/showcase.png"><img src="runs/pr-181/6bd0f740/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (47 s) | <a href="runs/pr-181/6bd0f740/terrain.png"><img src="runs/pr-181/6bd0f740/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (34 s) | <a href="runs/pr-181/6bd0f740/physics.png"><img src="runs/pr-181/6bd0f740/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (133 s) | <a href="runs/pr-181/6bd0f740/cinematic.png"><img src="runs/pr-181/6bd0f740/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (12 s) | <a href="runs/pr-181/6bd0f740/sunrise.png"><img src="runs/pr-181/6bd0f740/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (11 s) | <a href="runs/pr-181/6bd0f740/noon.png"><img src="runs/pr-181/6bd0f740/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (11 s) | <a href="runs/pr-181/6bd0f740/sunset.png"><img src="runs/pr-181/6bd0f740/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (11 s) | <a href="runs/pr-181/6bd0f740/twilight.png"><img src="runs/pr-181/6bd0f740/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (22 s) | <a href="runs/pr-181/6bd0f740/night.png"><img src="runs/pr-181/6bd0f740/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (8 s) | <a href="runs/pr-181/6bd0f740/editor-time-of-day.png"><img src="runs/pr-181/6bd0f740/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (16 s) | <a href="runs/pr-181/6bd0f740/showcase-hdri.png"><img src="runs/pr-181/6bd0f740/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (23 s) | <a href="runs/pr-181/6bd0f740/mountain-forest.png"><img src="runs/pr-181/6bd0f740/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (19 s) | <a href="runs/pr-181/6bd0f740/season-spring.png"><img src="runs/pr-181/6bd0f740/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (18 s) | <a href="runs/pr-181/6bd0f740/season-summer.png"><img src="runs/pr-181/6bd0f740/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (18 s) | <a href="runs/pr-181/6bd0f740/season-autumn.png"><img src="runs/pr-181/6bd0f740/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (19 s) | <a href="runs/pr-181/6bd0f740/season-winter.png"><img src="runs/pr-181/6bd0f740/season-winter.png" width="320" alt="season-winter"></a> |
| `vista` — Vista terrain (R27): aerial, ~1500 m above a valley, looking at an eroded range | ok (153 s) | <a href="runs/pr-181/6bd0f740/vista.png"><img src="runs/pr-181/6bd0f740/vista.png" width="320" alt="vista"></a> |
| `vista-valley` — Vista terrain (R27): from the valley floor toward the range | ok (145 s) | <a href="runs/pr-181/6bd0f740/vista-valley.png"><img src="runs/pr-181/6bd0f740/vista-valley.png" width="320" alt="vista-valley"></a> |

## pr-145 @ `992012a8` — 2026-11-29 05:53 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46224974491) · ref `feat/r13-3-clouds-v2` · commit [`992012a8`](https://github.com/tomerab1/quat-3d/commit/992012a8aa7b571b0cd9699a200813babd13618c)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/pr-145/992012a8/showcase-editor.png"><img src="runs/pr-145/992012a8/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (13 s) | <a href="runs/pr-145/992012a8/editor-inspector.png"><img src="runs/pr-145/992012a8/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (19 s) | <a href="runs/pr-145/992012a8/showcase.png"><img src="runs/pr-145/992012a8/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (64 s) | <a href="runs/pr-145/992012a8/terrain.png"><img src="runs/pr-145/992012a8/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (57 s) | <a href="runs/pr-145/992012a8/physics.png"><img src="runs/pr-145/992012a8/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (164 s) | <a href="runs/pr-145/992012a8/cinematic.png"><img src="runs/pr-145/992012a8/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (20 s) | <a href="runs/pr-145/992012a8/sunrise.png"><img src="runs/pr-145/992012a8/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (22 s) | <a href="runs/pr-145/992012a8/noon.png"><img src="runs/pr-145/992012a8/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (22 s) | <a href="runs/pr-145/992012a8/sunset.png"><img src="runs/pr-145/992012a8/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (18 s) | <a href="runs/pr-145/992012a8/twilight.png"><img src="runs/pr-145/992012a8/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (26 s) | <a href="runs/pr-145/992012a8/night.png"><img src="runs/pr-145/992012a8/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (15 s) | <a href="runs/pr-145/992012a8/editor-time-of-day.png"><img src="runs/pr-145/992012a8/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-145/992012a8/showcase-hdri.png"><img src="runs/pr-145/992012a8/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (33 s) | <a href="runs/pr-145/992012a8/mountain-forest.png"><img src="runs/pr-145/992012a8/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `clouds-clear` — Clouds v2: clear sky, fair-weather cumuli under cirrus | ok (25 s) | <a href="runs/pr-145/992012a8/clouds-clear.png"><img src="runs/pr-145/992012a8/clouds-clear.png" width="320" alt="clouds-clear"></a> |
| `clouds-cumulus` — Clouds v2: a cumulus field | ok (28 s) | <a href="runs/pr-145/992012a8/clouds-cumulus.png"><img src="runs/pr-145/992012a8/clouds-cumulus.png" width="320" alt="clouds-cumulus"></a> |
| `clouds-overcast` — Clouds v2: overcast stratocumulus deck | ok (36 s) | <a href="runs/pr-145/992012a8/clouds-overcast.png"><img src="runs/pr-145/992012a8/clouds-overcast.png" width="320" alt="clouds-overcast"></a> |
| `clouds-sunset` — Clouds v2: cumulus at sunset (world clock) | ok (35 s) | <a href="runs/pr-145/992012a8/clouds-sunset.png"><img src="runs/pr-145/992012a8/clouds-sunset.png" width="320" alt="clouds-sunset"></a> |
| `foggy-valley` — Volumetric fog: a foggy valley in the mountain scene at sunrise | ok (30 s) | <a href="runs/pr-145/992012a8/foggy-valley.png"><img src="runs/pr-145/992012a8/foggy-valley.png" width="320" alt="foggy-valley"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (27 s) | <a href="runs/pr-145/992012a8/season-spring.png"><img src="runs/pr-145/992012a8/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (21 s) | <a href="runs/pr-145/992012a8/season-summer.png"><img src="runs/pr-145/992012a8/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (32 s) | <a href="runs/pr-145/992012a8/season-autumn.png"><img src="runs/pr-145/992012a8/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (35 s) | <a href="runs/pr-145/992012a8/season-winter.png"><img src="runs/pr-145/992012a8/season-winter.png" width="320" alt="season-winter"></a> |

## pr-150 @ `9ff82615` — 2026-11-29 05:52 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46221783353) · ref `feat/terrain-materials` · commit [`9ff82615`](https://github.com/tomerab1/quat-3d/commit/9ff82615d5d8aeb661f88e6938063cdc5eb6bdd1)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-150/9ff82615/showcase-editor.png"><img src="runs/pr-150/9ff82615/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-150/9ff82615/editor-inspector.png"><img src="runs/pr-150/9ff82615/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-150/9ff82615/showcase.png"><img src="runs/pr-150/9ff82615/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (139 s) | <a href="runs/pr-150/9ff82615/terrain.png"><img src="runs/pr-150/9ff82615/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (41 s) | <a href="runs/pr-150/9ff82615/physics.png"><img src="runs/pr-150/9ff82615/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (180 s) | <a href="runs/pr-150/9ff82615/cinematic.png"><img src="runs/pr-150/9ff82615/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-150/9ff82615/sunrise.png"><img src="runs/pr-150/9ff82615/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-150/9ff82615/noon.png"><img src="runs/pr-150/9ff82615/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-150/9ff82615/sunset.png"><img src="runs/pr-150/9ff82615/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-150/9ff82615/editor-time-of-day.png"><img src="runs/pr-150/9ff82615/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-150/9ff82615/showcase-hdri.png"><img src="runs/pr-150/9ff82615/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (70 s) | <a href="runs/pr-150/9ff82615/mountain-forest.png"><img src="runs/pr-150/9ff82615/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-materials` — Terrain materials (R26.1): meadow hill, rock ridges, dirt in gullies, GPU grass | ok (90 s) | <a href="runs/pr-150/9ff82615/terrain-materials.png"><img src="runs/pr-150/9ff82615/terrain-materials.png" width="320" alt="terrain-materials"></a> |
| `terrain-forest` — Fir forest on forest-floor terrain (R26.1 + hashed alpha foliage R26.3) | ok (201 s) | <a href="runs/pr-150/9ff82615/terrain-forest.png"><img src="runs/pr-150/9ff82615/terrain-forest.png" width="320" alt="terrain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (52 s) | <a href="runs/pr-150/9ff82615/season-spring.png"><img src="runs/pr-150/9ff82615/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (49 s) | <a href="runs/pr-150/9ff82615/season-summer.png"><img src="runs/pr-150/9ff82615/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (51 s) | <a href="runs/pr-150/9ff82615/season-autumn.png"><img src="runs/pr-150/9ff82615/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (53 s) | <a href="runs/pr-150/9ff82615/season-winter.png"><img src="runs/pr-150/9ff82615/season-winter.png" width="320" alt="season-winter"></a> |

## pr-154 @ `ec468a44` — 2026-11-29 05:51 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46223928336) · ref `feat/a11-2-subscriptions` · commit [`ec468a44`](https://github.com/tomerab1/quat-3d/commit/ec468a446a965c1b706abe6a97e435c5b28bb82c)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-154/ec468a44/showcase-editor.png"><img src="runs/pr-154/ec468a44/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-154/ec468a44/editor-inspector.png"><img src="runs/pr-154/ec468a44/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-154/ec468a44/showcase.png"><img src="runs/pr-154/ec468a44/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-154/ec468a44/terrain.png"><img src="runs/pr-154/ec468a44/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-154/ec468a44/physics.png"><img src="runs/pr-154/ec468a44/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/pr-154/ec468a44/cinematic.png"><img src="runs/pr-154/ec468a44/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-154/ec468a44/sunrise.png"><img src="runs/pr-154/ec468a44/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-154/ec468a44/noon.png"><img src="runs/pr-154/ec468a44/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-154/ec468a44/sunset.png"><img src="runs/pr-154/ec468a44/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-154/ec468a44/editor-time-of-day.png"><img src="runs/pr-154/ec468a44/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-154/ec468a44/showcase-hdri.png"><img src="runs/pr-154/ec468a44/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-154/ec468a44/mountain-forest.png"><img src="runs/pr-154/ec468a44/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-154/ec468a44/season-spring.png"><img src="runs/pr-154/ec468a44/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (20 s) | <a href="runs/pr-154/ec468a44/season-summer.png"><img src="runs/pr-154/ec468a44/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (23 s) | <a href="runs/pr-154/ec468a44/season-autumn.png"><img src="runs/pr-154/ec468a44/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (24 s) | <a href="runs/pr-154/ec468a44/season-winter.png"><img src="runs/pr-154/ec468a44/season-winter.png" width="320" alt="season-winter"></a> |

## pr-141 @ `4e008ca8` — 2026-11-29 05:37 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46224735057) · ref `fix/slang-spirv-layout` · commit [`4e008ca8`](https://github.com/tomerab1/quat-3d/commit/4e008ca8da32ee67d75d7a221ba0277399e17847)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-141/4e008ca8/showcase-editor.png"><img src="runs/pr-141/4e008ca8/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-141/4e008ca8/editor-inspector.png"><img src="runs/pr-141/4e008ca8/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-141/4e008ca8/showcase.png"><img src="runs/pr-141/4e008ca8/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-141/4e008ca8/terrain.png"><img src="runs/pr-141/4e008ca8/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-141/4e008ca8/physics.png"><img src="runs/pr-141/4e008ca8/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (162 s) | <a href="runs/pr-141/4e008ca8/cinematic.png"><img src="runs/pr-141/4e008ca8/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-141/4e008ca8/sunrise.png"><img src="runs/pr-141/4e008ca8/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-141/4e008ca8/noon.png"><img src="runs/pr-141/4e008ca8/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-141/4e008ca8/sunset.png"><img src="runs/pr-141/4e008ca8/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-141/4e008ca8/twilight.png"><img src="runs/pr-141/4e008ca8/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (26 s) | <a href="runs/pr-141/4e008ca8/night.png"><img src="runs/pr-141/4e008ca8/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-141/4e008ca8/editor-time-of-day.png"><img src="runs/pr-141/4e008ca8/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-141/4e008ca8/showcase-hdri.png"><img src="runs/pr-141/4e008ca8/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-141/4e008ca8/mountain-forest.png"><img src="runs/pr-141/4e008ca8/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-141/4e008ca8/season-spring.png"><img src="runs/pr-141/4e008ca8/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (21 s) | <a href="runs/pr-141/4e008ca8/season-summer.png"><img src="runs/pr-141/4e008ca8/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (23 s) | <a href="runs/pr-141/4e008ca8/season-autumn.png"><img src="runs/pr-141/4e008ca8/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (23 s) | <a href="runs/pr-141/4e008ca8/season-winter.png"><img src="runs/pr-141/4e008ca8/season-winter.png" width="320" alt="season-winter"></a> |

## pr-183 @ `deab6afb` — 2026-11-29 05:21 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46225139101) · ref `feat/r26-2-terrain-cdlod` · commit [`deab6afb`](https://github.com/tomerab1/quat-3d/commit/deab6afb8f0ee38416fbd5cfb7aadb1f2ad3e49a)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-183/deab6afb/showcase-editor.png"><img src="runs/pr-183/deab6afb/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-183/deab6afb/editor-inspector.png"><img src="runs/pr-183/deab6afb/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-183/deab6afb/showcase.png"><img src="runs/pr-183/deab6afb/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-183/deab6afb/terrain.png"><img src="runs/pr-183/deab6afb/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-183/deab6afb/physics.png"><img src="runs/pr-183/deab6afb/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/pr-183/deab6afb/cinematic.png"><img src="runs/pr-183/deab6afb/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-183/deab6afb/sunrise.png"><img src="runs/pr-183/deab6afb/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-183/deab6afb/noon.png"><img src="runs/pr-183/deab6afb/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-183/deab6afb/sunset.png"><img src="runs/pr-183/deab6afb/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-183/deab6afb/twilight.png"><img src="runs/pr-183/deab6afb/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-183/deab6afb/night.png"><img src="runs/pr-183/deab6afb/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-183/deab6afb/editor-time-of-day.png"><img src="runs/pr-183/deab6afb/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-183/deab6afb/showcase-hdri.png"><img src="runs/pr-183/deab6afb/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (25 s) | <a href="runs/pr-183/deab6afb/mountain-forest.png"><img src="runs/pr-183/deab6afb/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `horizon` — Streamed terrain with the CDLOD far field to a 40 km horizon, from 1.7 km up (R27.2) | ok (59 s) | <a href="runs/pr-183/deab6afb/horizon.png"><img src="runs/pr-183/deab6afb/horizon.png" width="320" alt="horizon"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-183/deab6afb/season-spring.png"><img src="runs/pr-183/deab6afb/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (20 s) | <a href="runs/pr-183/deab6afb/season-summer.png"><img src="runs/pr-183/deab6afb/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (21 s) | <a href="runs/pr-183/deab6afb/season-autumn.png"><img src="runs/pr-183/deab6afb/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (24 s) | <a href="runs/pr-183/deab6afb/season-winter.png"><img src="runs/pr-183/deab6afb/season-winter.png" width="320" alt="season-winter"></a> |

## master @ `dca5a19b` — 2026-11-29 05:12 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46224328635) · ref `master` · commit [`dca5a19b`](https://github.com/tomerab1/quat-3d/commit/dca5a19bacf38fab3d38237f8f167c62e8000bfe)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/master/dca5a19b/showcase-editor.png"><img src="runs/master/dca5a19b/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/master/dca5a19b/editor-inspector.png"><img src="runs/master/dca5a19b/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/master/dca5a19b/showcase.png"><img src="runs/master/dca5a19b/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/master/dca5a19b/terrain.png"><img src="runs/master/dca5a19b/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/master/dca5a19b/physics.png"><img src="runs/master/dca5a19b/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/master/dca5a19b/cinematic.png"><img src="runs/master/dca5a19b/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/master/dca5a19b/sunrise.png"><img src="runs/master/dca5a19b/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/master/dca5a19b/noon.png"><img src="runs/master/dca5a19b/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/master/dca5a19b/sunset.png"><img src="runs/master/dca5a19b/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/master/dca5a19b/twilight.png"><img src="runs/master/dca5a19b/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (24 s) | <a href="runs/master/dca5a19b/night.png"><img src="runs/master/dca5a19b/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/master/dca5a19b/editor-time-of-day.png"><img src="runs/master/dca5a19b/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/master/dca5a19b/showcase-hdri.png"><img src="runs/master/dca5a19b/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/master/dca5a19b/mountain-forest.png"><img src="runs/master/dca5a19b/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (24 s) | <a href="runs/master/dca5a19b/season-spring.png"><img src="runs/master/dca5a19b/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (21 s) | <a href="runs/master/dca5a19b/season-summer.png"><img src="runs/master/dca5a19b/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (22 s) | <a href="runs/master/dca5a19b/season-autumn.png"><img src="runs/master/dca5a19b/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (23 s) | <a href="runs/master/dca5a19b/season-winter.png"><img src="runs/master/dca5a19b/season-winter.png" width="320" alt="season-winter"></a> |

## pr-123 @ `0106eeda` — 2026-11-29 05:10 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46222403017) · ref `feat/device-lost` · commit [`0106eeda`](https://github.com/tomerab1/quat-3d/commit/0106eeda20b02ee770221a466c7174584b4f9303)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-123/0106eeda/showcase-editor.png"><img src="runs/pr-123/0106eeda/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/pr-123/0106eeda/editor-inspector.png"><img src="runs/pr-123/0106eeda/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-123/0106eeda/showcase.png"><img src="runs/pr-123/0106eeda/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (47 s) | <a href="runs/pr-123/0106eeda/terrain.png"><img src="runs/pr-123/0106eeda/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (34 s) | <a href="runs/pr-123/0106eeda/physics.png"><img src="runs/pr-123/0106eeda/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (127 s) | <a href="runs/pr-123/0106eeda/cinematic.png"><img src="runs/pr-123/0106eeda/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (10 s) | <a href="runs/pr-123/0106eeda/sunrise.png"><img src="runs/pr-123/0106eeda/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (10 s) | <a href="runs/pr-123/0106eeda/noon.png"><img src="runs/pr-123/0106eeda/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (10 s) | <a href="runs/pr-123/0106eeda/sunset.png"><img src="runs/pr-123/0106eeda/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (7 s) | <a href="runs/pr-123/0106eeda/editor-time-of-day.png"><img src="runs/pr-123/0106eeda/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (14 s) | <a href="runs/pr-123/0106eeda/showcase-hdri.png"><img src="runs/pr-123/0106eeda/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (22 s) | <a href="runs/pr-123/0106eeda/mountain-forest.png"><img src="runs/pr-123/0106eeda/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (19 s) | <a href="runs/pr-123/0106eeda/season-spring.png"><img src="runs/pr-123/0106eeda/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (19 s) | <a href="runs/pr-123/0106eeda/season-summer.png"><img src="runs/pr-123/0106eeda/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (19 s) | <a href="runs/pr-123/0106eeda/season-autumn.png"><img src="runs/pr-123/0106eeda/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (19 s) | <a href="runs/pr-123/0106eeda/season-winter.png"><img src="runs/pr-123/0106eeda/season-winter.png" width="320" alt="season-winter"></a> |

## pr-181 @ `8401720c` — 2026-11-29 05:04 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46219184891) · ref `feat/r26-1-terrain-synthesis` · commit [`8401720c`](https://github.com/tomerab1/quat-3d/commit/8401720c7c62c978d0466956657a196b762742cb)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-181/8401720c/showcase-editor.png"><img src="runs/pr-181/8401720c/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-181/8401720c/editor-inspector.png"><img src="runs/pr-181/8401720c/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-181/8401720c/showcase.png"><img src="runs/pr-181/8401720c/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-181/8401720c/terrain.png"><img src="runs/pr-181/8401720c/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-181/8401720c/physics.png"><img src="runs/pr-181/8401720c/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (162 s) | <a href="runs/pr-181/8401720c/cinematic.png"><img src="runs/pr-181/8401720c/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-181/8401720c/sunrise.png"><img src="runs/pr-181/8401720c/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-181/8401720c/noon.png"><img src="runs/pr-181/8401720c/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-181/8401720c/sunset.png"><img src="runs/pr-181/8401720c/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-181/8401720c/editor-time-of-day.png"><img src="runs/pr-181/8401720c/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-181/8401720c/showcase-hdri.png"><img src="runs/pr-181/8401720c/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-181/8401720c/mountain-forest.png"><img src="runs/pr-181/8401720c/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `vista` — Vista terrain (R27): aerial, ~1500 m above a valley, looking at an eroded range | ok (181 s) | <a href="runs/pr-181/8401720c/vista.png"><img src="runs/pr-181/8401720c/vista.png" width="320" alt="vista"></a> |
| `vista-valley` — Vista terrain (R27): from the valley floor toward the range | ok (177 s) | <a href="runs/pr-181/8401720c/vista-valley.png"><img src="runs/pr-181/8401720c/vista-valley.png" width="320" alt="vista-valley"></a> |

## pr-163 @ `503421e4` — 2026-11-29 05:04 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46220664052) · ref `feat/r9-5-curve-placement` · commit [`503421e4`](https://github.com/tomerab1/quat-3d/commit/503421e481284923189ce93f85c21ac43ae979fc)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-163/503421e4/showcase-editor.png"><img src="runs/pr-163/503421e4/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-163/503421e4/editor-inspector.png"><img src="runs/pr-163/503421e4/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-163/503421e4/showcase.png"><img src="runs/pr-163/503421e4/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (73 s) | <a href="runs/pr-163/503421e4/terrain.png"><img src="runs/pr-163/503421e4/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (51 s) | <a href="runs/pr-163/503421e4/physics.png"><img src="runs/pr-163/503421e4/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (233 s) | <a href="runs/pr-163/503421e4/cinematic.png"><img src="runs/pr-163/503421e4/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (17 s) | <a href="runs/pr-163/503421e4/sunrise.png"><img src="runs/pr-163/503421e4/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-163/503421e4/noon.png"><img src="runs/pr-163/503421e4/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-163/503421e4/sunset.png"><img src="runs/pr-163/503421e4/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-163/503421e4/editor-time-of-day.png"><img src="runs/pr-163/503421e4/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-163/503421e4/showcase-hdri.png"><img src="runs/pr-163/503421e4/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (34 s) | <a href="runs/pr-163/503421e4/mountain-forest.png"><img src="runs/pr-163/503421e4/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (35 s) | <a href="runs/pr-163/503421e4/scatter-curves.png"><img src="runs/pr-163/503421e4/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-148 @ `4ff1c6fd` — 2026-11-29 05:03 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46220043827) · ref `feat/r23-2-dynamic-meshes` · commit [`4ff1c6fd`](https://github.com/tomerab1/quat-3d/commit/4ff1c6fdd6341c615f31f1c088c612c0205a1129)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-148/4ff1c6fd/showcase-editor.png"><img src="runs/pr-148/4ff1c6fd/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-148/4ff1c6fd/editor-inspector.png"><img src="runs/pr-148/4ff1c6fd/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-148/4ff1c6fd/showcase.png"><img src="runs/pr-148/4ff1c6fd/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (74 s) | <a href="runs/pr-148/4ff1c6fd/terrain.png"><img src="runs/pr-148/4ff1c6fd/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (51 s) | <a href="runs/pr-148/4ff1c6fd/physics.png"><img src="runs/pr-148/4ff1c6fd/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (232 s) | <a href="runs/pr-148/4ff1c6fd/cinematic.png"><img src="runs/pr-148/4ff1c6fd/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (17 s) | <a href="runs/pr-148/4ff1c6fd/sunrise.png"><img src="runs/pr-148/4ff1c6fd/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-148/4ff1c6fd/noon.png"><img src="runs/pr-148/4ff1c6fd/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-148/4ff1c6fd/sunset.png"><img src="runs/pr-148/4ff1c6fd/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-148/4ff1c6fd/editor-time-of-day.png"><img src="runs/pr-148/4ff1c6fd/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-148/4ff1c6fd/showcase-hdri.png"><img src="runs/pr-148/4ff1c6fd/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (35 s) | <a href="runs/pr-148/4ff1c6fd/mountain-forest.png"><img src="runs/pr-148/4ff1c6fd/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (14 s) | <a href="runs/pr-148/4ff1c6fd/procedural-village.png"><img src="runs/pr-148/4ff1c6fd/procedural-village.png" width="320" alt="procedural-village"></a> |

## pr-135 @ `5f307804` — 2026-11-29 04:57 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46216909011) · ref `feat/g19-terrain-edits` · commit [`5f307804`](https://github.com/tomerab1/quat-3d/commit/5f3078045a3303cae1c32f3e6e39be7809d11e0b)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (13 s) | <a href="runs/pr-135/5f307804/showcase-editor.png"><img src="runs/pr-135/5f307804/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-135/5f307804/editor-inspector.png"><img src="runs/pr-135/5f307804/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-135/5f307804/showcase.png"><img src="runs/pr-135/5f307804/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (71 s) | <a href="runs/pr-135/5f307804/terrain.png"><img src="runs/pr-135/5f307804/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (56 s) | <a href="runs/pr-135/5f307804/physics.png"><img src="runs/pr-135/5f307804/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (215 s) | <a href="runs/pr-135/5f307804/cinematic.png"><img src="runs/pr-135/5f307804/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (17 s) | <a href="runs/pr-135/5f307804/sunrise.png"><img src="runs/pr-135/5f307804/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-135/5f307804/noon.png"><img src="runs/pr-135/5f307804/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-135/5f307804/sunset.png"><img src="runs/pr-135/5f307804/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-135/5f307804/editor-time-of-day.png"><img src="runs/pr-135/5f307804/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-135/5f307804/showcase-hdri.png"><img src="runs/pr-135/5f307804/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (33 s) | <a href="runs/pr-135/5f307804/mountain-forest.png"><img src="runs/pr-135/5f307804/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (34 s) | <a href="runs/pr-135/5f307804/terrain-edits.png"><img src="runs/pr-135/5f307804/terrain-edits.png" width="320" alt="terrain-edits"></a> |

## pr-171 @ `ae57ae1b` — 2026-11-29 04:53 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46221345973) · ref `feat/r25-2-seasonal-materials` · commit [`ae57ae1b`](https://github.com/tomerab1/quat-3d/commit/ae57ae1b31c38937c5accfc16bf396737da3e08d)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-171/ae57ae1b/showcase-editor.png"><img src="runs/pr-171/ae57ae1b/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-171/ae57ae1b/editor-inspector.png"><img src="runs/pr-171/ae57ae1b/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-171/ae57ae1b/showcase.png"><img src="runs/pr-171/ae57ae1b/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-171/ae57ae1b/terrain.png"><img src="runs/pr-171/ae57ae1b/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-171/ae57ae1b/physics.png"><img src="runs/pr-171/ae57ae1b/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (162 s) | <a href="runs/pr-171/ae57ae1b/cinematic.png"><img src="runs/pr-171/ae57ae1b/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-171/ae57ae1b/sunrise.png"><img src="runs/pr-171/ae57ae1b/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-171/ae57ae1b/noon.png"><img src="runs/pr-171/ae57ae1b/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-171/ae57ae1b/sunset.png"><img src="runs/pr-171/ae57ae1b/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-171/ae57ae1b/editor-time-of-day.png"><img src="runs/pr-171/ae57ae1b/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (17 s) | <a href="runs/pr-171/ae57ae1b/showcase-hdri.png"><img src="runs/pr-171/ae57ae1b/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-171/ae57ae1b/mountain-forest.png"><img src="runs/pr-171/ae57ae1b/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east): fresh green grass and leaves, wet ground and puddles after rain | ok (22 s) | <a href="runs/pr-171/ae57ae1b/season-spring.png"><img src="runs/pr-171/ae57ae1b/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east): full green canopies, dry ground | ok (20 s) | <a href="runs/pr-171/ae57ae1b/season-summer.png"><img src="runs/pr-171/ae57ae1b/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, straw-coloured grass, wet ground after showers | ok (21 s) | <a href="runs/pr-171/ae57ae1b/season-autumn.png"><img src="runs/pr-171/ae57ae1b/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, snow lying | ok (23 s) | <a href="runs/pr-171/ae57ae1b/season-winter.png"><img src="runs/pr-171/ae57ae1b/season-winter.png" width="320" alt="season-winter"></a> |

## pr-180 @ `8553c03b` — 2026-11-29 04:52 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46221939692) · ref `fix/player-fly-camera` · commit [`8553c03b`](https://github.com/tomerab1/quat-3d/commit/8553c03b586de3e391750c4ab8868076c1be9068)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-180/8553c03b/showcase-editor.png"><img src="runs/pr-180/8553c03b/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-180/8553c03b/editor-inspector.png"><img src="runs/pr-180/8553c03b/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-180/8553c03b/showcase.png"><img src="runs/pr-180/8553c03b/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-180/8553c03b/terrain.png"><img src="runs/pr-180/8553c03b/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-180/8553c03b/physics.png"><img src="runs/pr-180/8553c03b/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/pr-180/8553c03b/cinematic.png"><img src="runs/pr-180/8553c03b/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-180/8553c03b/sunrise.png"><img src="runs/pr-180/8553c03b/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-180/8553c03b/noon.png"><img src="runs/pr-180/8553c03b/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-180/8553c03b/sunset.png"><img src="runs/pr-180/8553c03b/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-180/8553c03b/editor-time-of-day.png"><img src="runs/pr-180/8553c03b/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-180/8553c03b/showcase-hdri.png"><img src="runs/pr-180/8553c03b/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-180/8553c03b/mountain-forest.png"><img src="runs/pr-180/8553c03b/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-180/8553c03b/season-spring.png"><img src="runs/pr-180/8553c03b/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (21 s) | <a href="runs/pr-180/8553c03b/season-summer.png"><img src="runs/pr-180/8553c03b/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (22 s) | <a href="runs/pr-180/8553c03b/season-autumn.png"><img src="runs/pr-180/8553c03b/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (23 s) | <a href="runs/pr-180/8553c03b/season-winter.png"><img src="runs/pr-180/8553c03b/season-winter.png" width="320" alt="season-winter"></a> |

## pr-183 @ `70969636` — 2026-11-29 04:33 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46219211376) · ref `feat/r26-2-terrain-cdlod` · commit [`70969636`](https://github.com/tomerab1/quat-3d/commit/709696362a063ba375614a48f2ff6b10ded225c8)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-183/70969636/showcase-editor.png"><img src="runs/pr-183/70969636/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-183/70969636/editor-inspector.png"><img src="runs/pr-183/70969636/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-183/70969636/showcase.png"><img src="runs/pr-183/70969636/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-183/70969636/terrain.png"><img src="runs/pr-183/70969636/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (45 s) | <a href="runs/pr-183/70969636/physics.png"><img src="runs/pr-183/70969636/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/pr-183/70969636/cinematic.png"><img src="runs/pr-183/70969636/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-183/70969636/sunrise.png"><img src="runs/pr-183/70969636/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-183/70969636/noon.png"><img src="runs/pr-183/70969636/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-183/70969636/sunset.png"><img src="runs/pr-183/70969636/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-183/70969636/editor-time-of-day.png"><img src="runs/pr-183/70969636/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-183/70969636/showcase-hdri.png"><img src="runs/pr-183/70969636/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-183/70969636/mountain-forest.png"><img src="runs/pr-183/70969636/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `horizon` — Streamed terrain with the CDLOD far field to a 40 km horizon, from 1.7 km up (R27.2) | ok (60 s) | <a href="runs/pr-183/70969636/horizon.png"><img src="runs/pr-183/70969636/horizon.png" width="320" alt="horizon"></a> |

## pr-167 @ `bf7761c0` — 2026-11-29 04:26 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46214405386) · ref `feat/r9-4-2-lod` · commit [`bf7761c0`](https://github.com/tomerab1/quat-3d/commit/bf7761c0e575e5bab873d894ff2b3d6cedf5a9ba)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-167/bf7761c0/showcase-editor.png"><img src="runs/pr-167/bf7761c0/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-167/bf7761c0/editor-inspector.png"><img src="runs/pr-167/bf7761c0/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-167/bf7761c0/showcase.png"><img src="runs/pr-167/bf7761c0/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (71 s) | <a href="runs/pr-167/bf7761c0/terrain.png"><img src="runs/pr-167/bf7761c0/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (57 s) | <a href="runs/pr-167/bf7761c0/physics.png"><img src="runs/pr-167/bf7761c0/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (220 s) | <a href="runs/pr-167/bf7761c0/cinematic.png"><img src="runs/pr-167/bf7761c0/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (17 s) | <a href="runs/pr-167/bf7761c0/sunrise.png"><img src="runs/pr-167/bf7761c0/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-167/bf7761c0/noon.png"><img src="runs/pr-167/bf7761c0/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-167/bf7761c0/sunset.png"><img src="runs/pr-167/bf7761c0/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-167/bf7761c0/editor-time-of-day.png"><img src="runs/pr-167/bf7761c0/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-167/bf7761c0/showcase-hdri.png"><img src="runs/pr-167/bf7761c0/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (35 s) | <a href="runs/pr-167/bf7761c0/mountain-forest.png"><img src="runs/pr-167/bf7761c0/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-154 @ `8671a680` — 2026-11-29 04:25 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46218473535) · ref `feat/a11-2-subscriptions` · commit [`8671a680`](https://github.com/tomerab1/quat-3d/commit/8671a6805fe72033af5cbc8d23c4ae82cec22fbd)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (13 s) | <a href="runs/pr-154/8671a680/showcase-editor.png"><img src="runs/pr-154/8671a680/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-154/8671a680/editor-inspector.png"><img src="runs/pr-154/8671a680/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-154/8671a680/showcase.png"><img src="runs/pr-154/8671a680/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (73 s) | <a href="runs/pr-154/8671a680/terrain.png"><img src="runs/pr-154/8671a680/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (50 s) | <a href="runs/pr-154/8671a680/physics.png"><img src="runs/pr-154/8671a680/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (232 s) | <a href="runs/pr-154/8671a680/cinematic.png"><img src="runs/pr-154/8671a680/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-154/8671a680/sunrise.png"><img src="runs/pr-154/8671a680/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-154/8671a680/noon.png"><img src="runs/pr-154/8671a680/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-154/8671a680/sunset.png"><img src="runs/pr-154/8671a680/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-154/8671a680/editor-time-of-day.png"><img src="runs/pr-154/8671a680/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-154/8671a680/showcase-hdri.png"><img src="runs/pr-154/8671a680/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (35 s) | <a href="runs/pr-154/8671a680/mountain-forest.png"><img src="runs/pr-154/8671a680/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## master @ `725a4fb1` — 2026-11-29 04:24 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46216951737) · ref `master` · commit [`725a4fb1`](https://github.com/tomerab1/quat-3d/commit/725a4fb11cec24503dc084490976c8a8a5184ca7)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (13 s) | <a href="runs/master/725a4fb1/showcase-editor.png"><img src="runs/master/725a4fb1/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/master/725a4fb1/editor-inspector.png"><img src="runs/master/725a4fb1/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/master/725a4fb1/showcase.png"><img src="runs/master/725a4fb1/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (71 s) | <a href="runs/master/725a4fb1/terrain.png"><img src="runs/master/725a4fb1/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (56 s) | <a href="runs/master/725a4fb1/physics.png"><img src="runs/master/725a4fb1/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (218 s) | <a href="runs/master/725a4fb1/cinematic.png"><img src="runs/master/725a4fb1/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/master/725a4fb1/sunrise.png"><img src="runs/master/725a4fb1/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/master/725a4fb1/noon.png"><img src="runs/master/725a4fb1/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/master/725a4fb1/sunset.png"><img src="runs/master/725a4fb1/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/master/725a4fb1/editor-time-of-day.png"><img src="runs/master/725a4fb1/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/master/725a4fb1/showcase-hdri.png"><img src="runs/master/725a4fb1/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (34 s) | <a href="runs/master/725a4fb1/mountain-forest.png"><img src="runs/master/725a4fb1/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-141 @ `a4371a06` — 2026-11-29 04:23 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46215895029) · ref `fix/slang-spirv-layout` · commit [`a4371a06`](https://github.com/tomerab1/quat-3d/commit/a4371a0665d88ebc901f77c852a6368accc91451)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-141/a4371a06/showcase-editor.png"><img src="runs/pr-141/a4371a06/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-141/a4371a06/editor-inspector.png"><img src="runs/pr-141/a4371a06/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-141/a4371a06/showcase.png"><img src="runs/pr-141/a4371a06/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (73 s) | <a href="runs/pr-141/a4371a06/terrain.png"><img src="runs/pr-141/a4371a06/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (51 s) | <a href="runs/pr-141/a4371a06/physics.png"><img src="runs/pr-141/a4371a06/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (232 s) | <a href="runs/pr-141/a4371a06/cinematic.png"><img src="runs/pr-141/a4371a06/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (17 s) | <a href="runs/pr-141/a4371a06/sunrise.png"><img src="runs/pr-141/a4371a06/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-141/a4371a06/noon.png"><img src="runs/pr-141/a4371a06/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-141/a4371a06/sunset.png"><img src="runs/pr-141/a4371a06/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-141/a4371a06/editor-time-of-day.png"><img src="runs/pr-141/a4371a06/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-141/a4371a06/showcase-hdri.png"><img src="runs/pr-141/a4371a06/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (34 s) | <a href="runs/pr-141/a4371a06/mountain-forest.png"><img src="runs/pr-141/a4371a06/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-140 @ `7b319186` — 2026-11-29 04:22 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46215463112) · ref `feat/g17-1-game-modules` · commit [`7b319186`](https://github.com/tomerab1/quat-3d/commit/7b3191861dd9b779d92b8de719af5490beb4b670)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-140/7b319186/showcase-editor.png"><img src="runs/pr-140/7b319186/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-140/7b319186/editor-inspector.png"><img src="runs/pr-140/7b319186/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-140/7b319186/showcase.png"><img src="runs/pr-140/7b319186/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-140/7b319186/terrain.png"><img src="runs/pr-140/7b319186/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-140/7b319186/physics.png"><img src="runs/pr-140/7b319186/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (162 s) | <a href="runs/pr-140/7b319186/cinematic.png"><img src="runs/pr-140/7b319186/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-140/7b319186/sunrise.png"><img src="runs/pr-140/7b319186/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-140/7b319186/noon.png"><img src="runs/pr-140/7b319186/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-140/7b319186/sunset.png"><img src="runs/pr-140/7b319186/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-140/7b319186/editor-time-of-day.png"><img src="runs/pr-140/7b319186/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (17 s) | <a href="runs/pr-140/7b319186/showcase-hdri.png"><img src="runs/pr-140/7b319186/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (25 s) | <a href="runs/pr-140/7b319186/mountain-forest.png"><img src="runs/pr-140/7b319186/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-127 @ `49708069` — 2026-11-29 04:21 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46218863085) · ref `feat/r22-2-night-sky` · commit [`49708069`](https://github.com/tomerab1/quat-3d/commit/49708069217a685c972543cb8d07253a66065654)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/pr-127/49708069/showcase-editor.png"><img src="runs/pr-127/49708069/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-127/49708069/editor-inspector.png"><img src="runs/pr-127/49708069/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-127/49708069/showcase.png"><img src="runs/pr-127/49708069/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (77 s) | <a href="runs/pr-127/49708069/terrain.png"><img src="runs/pr-127/49708069/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (53 s) | <a href="runs/pr-127/49708069/physics.png"><img src="runs/pr-127/49708069/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (230 s) | <a href="runs/pr-127/49708069/cinematic.png"><img src="runs/pr-127/49708069/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-127/49708069/sunrise.png"><img src="runs/pr-127/49708069/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/pr-127/49708069/noon.png"><img src="runs/pr-127/49708069/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-127/49708069/sunset.png"><img src="runs/pr-127/49708069/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (17 s) | <a href="runs/pr-127/49708069/twilight.png"><img src="runs/pr-127/49708069/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (36 s) | <a href="runs/pr-127/49708069/night.png"><img src="runs/pr-127/49708069/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-127/49708069/editor-time-of-day.png"><img src="runs/pr-127/49708069/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-127/49708069/showcase-hdri.png"><img src="runs/pr-127/49708069/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (36 s) | <a href="runs/pr-127/49708069/mountain-forest.png"><img src="runs/pr-127/49708069/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-134 @ `08859ddc` — 2026-11-29 04:15 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46209649039) · ref `feat/r25-1-seasons` · commit [`08859ddc`](https://github.com/tomerab1/quat-3d/commit/08859ddcba37caf4d2687e90107b5aff402be433)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-134/08859ddc/showcase-editor.png"><img src="runs/pr-134/08859ddc/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-134/08859ddc/editor-inspector.png"><img src="runs/pr-134/08859ddc/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-134/08859ddc/showcase.png"><img src="runs/pr-134/08859ddc/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-134/08859ddc/terrain.png"><img src="runs/pr-134/08859ddc/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-134/08859ddc/physics.png"><img src="runs/pr-134/08859ddc/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/pr-134/08859ddc/cinematic.png"><img src="runs/pr-134/08859ddc/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-134/08859ddc/sunrise.png"><img src="runs/pr-134/08859ddc/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-134/08859ddc/noon.png"><img src="runs/pr-134/08859ddc/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-134/08859ddc/sunset.png"><img src="runs/pr-134/08859ddc/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-134/08859ddc/editor-time-of-day.png"><img src="runs/pr-134/08859ddc/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-134/08859ddc/showcase-hdri.png"><img src="runs/pr-134/08859ddc/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-134/08859ddc/mountain-forest.png"><img src="runs/pr-134/08859ddc/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (23 s) | <a href="runs/pr-134/08859ddc/season-spring.png"><img src="runs/pr-134/08859ddc/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (20 s) | <a href="runs/pr-134/08859ddc/season-summer.png"><img src="runs/pr-134/08859ddc/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (22 s) | <a href="runs/pr-134/08859ddc/season-autumn.png"><img src="runs/pr-134/08859ddc/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (24 s) | <a href="runs/pr-134/08859ddc/season-winter.png"><img src="runs/pr-134/08859ddc/season-winter.png" width="320" alt="season-winter"></a> |

## pr-150 @ `3562f0e9` — 2026-11-29 04:12 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46209462241) · ref `feat/terrain-materials` · commit [`3562f0e9`](https://github.com/tomerab1/quat-3d/commit/3562f0e92c43c4015d905d3627dfb6e4401c21b1)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-150/3562f0e9/showcase-editor.png"><img src="runs/pr-150/3562f0e9/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-150/3562f0e9/editor-inspector.png"><img src="runs/pr-150/3562f0e9/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-150/3562f0e9/showcase.png"><img src="runs/pr-150/3562f0e9/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (129 s) | <a href="runs/pr-150/3562f0e9/terrain.png"><img src="runs/pr-150/3562f0e9/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-150/3562f0e9/physics.png"><img src="runs/pr-150/3562f0e9/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (165 s) | <a href="runs/pr-150/3562f0e9/cinematic.png"><img src="runs/pr-150/3562f0e9/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-150/3562f0e9/sunrise.png"><img src="runs/pr-150/3562f0e9/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-150/3562f0e9/noon.png"><img src="runs/pr-150/3562f0e9/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-150/3562f0e9/sunset.png"><img src="runs/pr-150/3562f0e9/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-150/3562f0e9/editor-time-of-day.png"><img src="runs/pr-150/3562f0e9/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-150/3562f0e9/showcase-hdri.png"><img src="runs/pr-150/3562f0e9/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (65 s) | <a href="runs/pr-150/3562f0e9/mountain-forest.png"><img src="runs/pr-150/3562f0e9/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-materials` — Terrain materials (R26.1): meadow hill, rock ridges, dirt in gullies, GPU grass | ok (85 s) | <a href="runs/pr-150/3562f0e9/terrain-materials.png"><img src="runs/pr-150/3562f0e9/terrain-materials.png" width="320" alt="terrain-materials"></a> |
| `terrain-forest` — Fir forest on forest-floor terrain (R26.1 + hashed alpha foliage R26.3) | ok (184 s) | <a href="runs/pr-150/3562f0e9/terrain-forest.png"><img src="runs/pr-150/3562f0e9/terrain-forest.png" width="320" alt="terrain-forest"></a> |

## pr-123 @ `34c90438` — 2026-11-29 04:12 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46209602139) · ref `feat/device-lost` · commit [`34c90438`](https://github.com/tomerab1/quat-3d/commit/34c90438179950319043ef02f674e053c24af163)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-123/34c90438/showcase-editor.png"><img src="runs/pr-123/34c90438/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-123/34c90438/editor-inspector.png"><img src="runs/pr-123/34c90438/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-123/34c90438/showcase.png"><img src="runs/pr-123/34c90438/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (74 s) | <a href="runs/pr-123/34c90438/terrain.png"><img src="runs/pr-123/34c90438/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (51 s) | <a href="runs/pr-123/34c90438/physics.png"><img src="runs/pr-123/34c90438/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (233 s) | <a href="runs/pr-123/34c90438/cinematic.png"><img src="runs/pr-123/34c90438/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-123/34c90438/sunrise.png"><img src="runs/pr-123/34c90438/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-123/34c90438/noon.png"><img src="runs/pr-123/34c90438/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-123/34c90438/sunset.png"><img src="runs/pr-123/34c90438/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-123/34c90438/editor-time-of-day.png"><img src="runs/pr-123/34c90438/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-123/34c90438/showcase-hdri.png"><img src="runs/pr-123/34c90438/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (35 s) | <a href="runs/pr-123/34c90438/mountain-forest.png"><img src="runs/pr-123/34c90438/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-145 @ `fdd208fc` — 2026-11-29 03:56 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46213417196) · ref `feat/r13-3-clouds-v2` · commit [`fdd208fc`](https://github.com/tomerab1/quat-3d/commit/fdd208fc080888a36c882082cccda80ea63260c1)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/pr-145/fdd208fc/showcase-editor.png"><img src="runs/pr-145/fdd208fc/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-145/fdd208fc/editor-inspector.png"><img src="runs/pr-145/fdd208fc/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-145/fdd208fc/showcase.png"><img src="runs/pr-145/fdd208fc/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (63 s) | <a href="runs/pr-145/fdd208fc/terrain.png"><img src="runs/pr-145/fdd208fc/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (57 s) | <a href="runs/pr-145/fdd208fc/physics.png"><img src="runs/pr-145/fdd208fc/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (164 s) | <a href="runs/pr-145/fdd208fc/cinematic.png"><img src="runs/pr-145/fdd208fc/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (19 s) | <a href="runs/pr-145/fdd208fc/sunrise.png"><img src="runs/pr-145/fdd208fc/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (21 s) | <a href="runs/pr-145/fdd208fc/noon.png"><img src="runs/pr-145/fdd208fc/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (22 s) | <a href="runs/pr-145/fdd208fc/sunset.png"><img src="runs/pr-145/fdd208fc/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (15 s) | <a href="runs/pr-145/fdd208fc/editor-time-of-day.png"><img src="runs/pr-145/fdd208fc/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-145/fdd208fc/showcase-hdri.png"><img src="runs/pr-145/fdd208fc/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (32 s) | <a href="runs/pr-145/fdd208fc/mountain-forest.png"><img src="runs/pr-145/fdd208fc/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `clouds-clear` — Clouds v2: clear sky, fair-weather cumuli under cirrus | ok (25 s) | <a href="runs/pr-145/fdd208fc/clouds-clear.png"><img src="runs/pr-145/fdd208fc/clouds-clear.png" width="320" alt="clouds-clear"></a> |
| `clouds-cumulus` — Clouds v2: a cumulus field | ok (29 s) | <a href="runs/pr-145/fdd208fc/clouds-cumulus.png"><img src="runs/pr-145/fdd208fc/clouds-cumulus.png" width="320" alt="clouds-cumulus"></a> |
| `clouds-overcast` — Clouds v2: overcast stratocumulus deck | ok (35 s) | <a href="runs/pr-145/fdd208fc/clouds-overcast.png"><img src="runs/pr-145/fdd208fc/clouds-overcast.png" width="320" alt="clouds-overcast"></a> |
| `clouds-sunset` — Clouds v2: cumulus at sunset (world clock) | ok (34 s) | <a href="runs/pr-145/fdd208fc/clouds-sunset.png"><img src="runs/pr-145/fdd208fc/clouds-sunset.png" width="320" alt="clouds-sunset"></a> |
| `foggy-valley` — Volumetric fog: a foggy valley in the mountain scene at sunrise | ok (29 s) | <a href="runs/pr-145/fdd208fc/foggy-valley.png"><img src="runs/pr-145/fdd208fc/foggy-valley.png" width="320" alt="foggy-valley"></a> |

## pr-135 @ `fb61add5` — 2026-11-29 03:55 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46209741895) · ref `feat/g19-terrain-edits` · commit [`fb61add5`](https://github.com/tomerab1/quat-3d/commit/fb61add5c0eec4d69f2fd1fc6386170973de89d1)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-135/fb61add5/showcase-editor.png"><img src="runs/pr-135/fb61add5/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-135/fb61add5/editor-inspector.png"><img src="runs/pr-135/fb61add5/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-135/fb61add5/showcase.png"><img src="runs/pr-135/fb61add5/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-135/fb61add5/terrain.png"><img src="runs/pr-135/fb61add5/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-135/fb61add5/physics.png"><img src="runs/pr-135/fb61add5/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (162 s) | <a href="runs/pr-135/fb61add5/cinematic.png"><img src="runs/pr-135/fb61add5/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-135/fb61add5/sunrise.png"><img src="runs/pr-135/fb61add5/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-135/fb61add5/noon.png"><img src="runs/pr-135/fb61add5/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-135/fb61add5/sunset.png"><img src="runs/pr-135/fb61add5/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-135/fb61add5/editor-time-of-day.png"><img src="runs/pr-135/fb61add5/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-135/fb61add5/showcase-hdri.png"><img src="runs/pr-135/fb61add5/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-135/fb61add5/mountain-forest.png"><img src="runs/pr-135/fb61add5/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (28 s) | <a href="runs/pr-135/fb61add5/terrain-edits.png"><img src="runs/pr-135/fb61add5/terrain-edits.png" width="320" alt="terrain-edits"></a> |

## pr-169 @ `1257f4ab` — 2026-11-29 03:52 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46212095984) · ref `feat/r13-2-precipitation` · commit [`1257f4ab`](https://github.com/tomerab1/quat-3d/commit/1257f4ab458d9b39077fadec76ec4f35c700d91a)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-169/1257f4ab/showcase-editor.png"><img src="runs/pr-169/1257f4ab/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-169/1257f4ab/editor-inspector.png"><img src="runs/pr-169/1257f4ab/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-169/1257f4ab/showcase.png"><img src="runs/pr-169/1257f4ab/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (74 s) | <a href="runs/pr-169/1257f4ab/terrain.png"><img src="runs/pr-169/1257f4ab/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (50 s) | <a href="runs/pr-169/1257f4ab/physics.png"><img src="runs/pr-169/1257f4ab/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (232 s) | <a href="runs/pr-169/1257f4ab/cinematic.png"><img src="runs/pr-169/1257f4ab/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-169/1257f4ab/sunrise.png"><img src="runs/pr-169/1257f4ab/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-169/1257f4ab/noon.png"><img src="runs/pr-169/1257f4ab/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-169/1257f4ab/sunset.png"><img src="runs/pr-169/1257f4ab/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-169/1257f4ab/editor-time-of-day.png"><img src="runs/pr-169/1257f4ab/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-169/1257f4ab/showcase-hdri.png"><img src="runs/pr-169/1257f4ab/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (35 s) | <a href="runs/pr-169/1257f4ab/mountain-forest.png"><img src="runs/pr-169/1257f4ab/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (23 s) | <a href="runs/pr-169/1257f4ab/rain-third-person.png"><img src="runs/pr-169/1257f4ab/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (22 s) | <a href="runs/pr-169/1257f4ab/snowfall.png"><img src="runs/pr-169/1257f4ab/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (22 s) | <a href="runs/pr-169/1257f4ab/storm-lightning.png"><img src="runs/pr-169/1257f4ab/storm-lightning.png" width="320" alt="storm-lightning"></a> |

## pr-178 @ `cc3cc7ed` — 2026-11-29 03:50 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46214442754) · ref `feat/r26-4-aerial-perspective` · commit [`cc3cc7ed`](https://github.com/tomerab1/quat-3d/commit/cc3cc7ed28537b74e6b01a13cc7cc09e872f6979)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (21 s) | <a href="runs/pr-178/cc3cc7ed/showcase-editor.png"><img src="runs/pr-178/cc3cc7ed/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (19 s) | <a href="runs/pr-178/cc3cc7ed/editor-inspector.png"><img src="runs/pr-178/cc3cc7ed/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (27 s) | <a href="runs/pr-178/cc3cc7ed/showcase.png"><img src="runs/pr-178/cc3cc7ed/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (94 s) | <a href="runs/pr-178/cc3cc7ed/terrain.png"><img src="runs/pr-178/cc3cc7ed/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (86 s) | <a href="runs/pr-178/cc3cc7ed/physics.png"><img src="runs/pr-178/cc3cc7ed/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (235 s) | <a href="runs/pr-178/cc3cc7ed/cinematic.png"><img src="runs/pr-178/cc3cc7ed/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (29 s) | <a href="runs/pr-178/cc3cc7ed/sunrise.png"><img src="runs/pr-178/cc3cc7ed/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (32 s) | <a href="runs/pr-178/cc3cc7ed/noon.png"><img src="runs/pr-178/cc3cc7ed/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (34 s) | <a href="runs/pr-178/cc3cc7ed/sunset.png"><img src="runs/pr-178/cc3cc7ed/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (23 s) | <a href="runs/pr-178/cc3cc7ed/editor-time-of-day.png"><img src="runs/pr-178/cc3cc7ed/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (25 s) | <a href="runs/pr-178/cc3cc7ed/showcase-hdri.png"><img src="runs/pr-178/cc3cc7ed/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (49 s) | <a href="runs/pr-178/cc3cc7ed/mountain-forest.png"><img src="runs/pr-178/cc3cc7ed/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `clouds-clear` — Clouds v2: clear sky, fair-weather cumuli under cirrus | ok (36 s) | <a href="runs/pr-178/cc3cc7ed/clouds-clear.png"><img src="runs/pr-178/cc3cc7ed/clouds-clear.png" width="320" alt="clouds-clear"></a> |
| `clouds-cumulus` — Clouds v2: a cumulus field | ok (42 s) | <a href="runs/pr-178/cc3cc7ed/clouds-cumulus.png"><img src="runs/pr-178/cc3cc7ed/clouds-cumulus.png" width="320" alt="clouds-cumulus"></a> |
| `clouds-overcast` — Clouds v2: overcast stratocumulus deck | ok (54 s) | <a href="runs/pr-178/cc3cc7ed/clouds-overcast.png"><img src="runs/pr-178/cc3cc7ed/clouds-overcast.png" width="320" alt="clouds-overcast"></a> |
| `clouds-sunset` — Clouds v2: cumulus at sunset (world clock) | ok (52 s) | <a href="runs/pr-178/cc3cc7ed/clouds-sunset.png"><img src="runs/pr-178/cc3cc7ed/clouds-sunset.png" width="320" alt="clouds-sunset"></a> |
| `foggy-valley` — Volumetric fog: a foggy valley in the mountain scene at sunrise | ok (44 s) | <a href="runs/pr-178/cc3cc7ed/foggy-valley.png"><img src="runs/pr-178/cc3cc7ed/foggy-valley.png" width="320" alt="foggy-valley"></a> |
| `vista-haze-noon` — Aerial perspective: ranges receding into blue haze at midday, valley mist | ok (57 s) | <a href="runs/pr-178/cc3cc7ed/vista-haze-noon.png"><img src="runs/pr-178/cc3cc7ed/vista-haze-noon.png" width="320" alt="vista-haze-noon"></a> |
| `vista-haze-sunset` — Aerial perspective at sunset: warm haze toward the sun, layered ridges | ok (59 s) | <a href="runs/pr-178/cc3cc7ed/vista-haze-sunset.png"><img src="runs/pr-178/cc3cc7ed/vista-haze-sunset.png" width="320" alt="vista-haze-sunset"></a> |

## pr-181 @ `f85d72ed` — 2026-11-29 03:44 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46212846991) · ref `feat/r26-1-terrain-synthesis` · commit [`f85d72ed`](https://github.com/tomerab1/quat-3d/commit/f85d72edaccc15f9ce7d88baa8e7f17a90e739c3)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-181/f85d72ed/showcase-editor.png"><img src="runs/pr-181/f85d72ed/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-181/f85d72ed/editor-inspector.png"><img src="runs/pr-181/f85d72ed/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-181/f85d72ed/showcase.png"><img src="runs/pr-181/f85d72ed/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (59 s) | <a href="runs/pr-181/f85d72ed/terrain.png"><img src="runs/pr-181/f85d72ed/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (41 s) | <a href="runs/pr-181/f85d72ed/physics.png"><img src="runs/pr-181/f85d72ed/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (178 s) | <a href="runs/pr-181/f85d72ed/cinematic.png"><img src="runs/pr-181/f85d72ed/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-181/f85d72ed/sunrise.png"><img src="runs/pr-181/f85d72ed/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-181/f85d72ed/noon.png"><img src="runs/pr-181/f85d72ed/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-181/f85d72ed/sunset.png"><img src="runs/pr-181/f85d72ed/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-181/f85d72ed/editor-time-of-day.png"><img src="runs/pr-181/f85d72ed/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-181/f85d72ed/showcase-hdri.png"><img src="runs/pr-181/f85d72ed/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-181/f85d72ed/mountain-forest.png"><img src="runs/pr-181/f85d72ed/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `vista` — Vista terrain (R27): aerial, ~1500 m above a valley, looking at an eroded range | ok (186 s) | <a href="runs/pr-181/f85d72ed/vista.png"><img src="runs/pr-181/f85d72ed/vista.png" width="320" alt="vista"></a> |
| `vista-valley` — Vista terrain (R27): from the valley floor toward the range | ok (184 s) | <a href="runs/pr-181/f85d72ed/vista-valley.png"><img src="runs/pr-181/f85d72ed/vista-valley.png" width="320" alt="vista-valley"></a> |

## pr-165 @ `013cdd0c` — 2026-11-29 03:31 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46209780164) · ref `feat/grass-look` · commit [`013cdd0c`](https://github.com/tomerab1/quat-3d/commit/013cdd0c14eea23722c6d100ccc2734376e02581)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-165/013cdd0c/showcase-editor.png"><img src="runs/pr-165/013cdd0c/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-165/013cdd0c/editor-inspector.png"><img src="runs/pr-165/013cdd0c/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-165/013cdd0c/showcase.png"><img src="runs/pr-165/013cdd0c/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (58 s) | <a href="runs/pr-165/013cdd0c/terrain.png"><img src="runs/pr-165/013cdd0c/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (41 s) | <a href="runs/pr-165/013cdd0c/physics.png"><img src="runs/pr-165/013cdd0c/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (179 s) | <a href="runs/pr-165/013cdd0c/cinematic.png"><img src="runs/pr-165/013cdd0c/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-165/013cdd0c/sunrise.png"><img src="runs/pr-165/013cdd0c/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-165/013cdd0c/noon.png"><img src="runs/pr-165/013cdd0c/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-165/013cdd0c/sunset.png"><img src="runs/pr-165/013cdd0c/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-165/013cdd0c/editor-time-of-day.png"><img src="runs/pr-165/013cdd0c/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-165/013cdd0c/showcase-hdri.png"><img src="runs/pr-165/013cdd0c/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-165/013cdd0c/mountain-forest.png"><img src="runs/pr-165/013cdd0c/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-180 @ `22eb8ed5` — 2026-11-29 03:18 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46209457559) · ref `fix/player-fly-camera` · commit [`22eb8ed5`](https://github.com/tomerab1/quat-3d/commit/22eb8ed5810dbf149165cd9af0fe80d9ee3ccf38)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-180/22eb8ed5/showcase-editor.png"><img src="runs/pr-180/22eb8ed5/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-180/22eb8ed5/editor-inspector.png"><img src="runs/pr-180/22eb8ed5/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-180/22eb8ed5/showcase.png"><img src="runs/pr-180/22eb8ed5/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (74 s) | <a href="runs/pr-180/22eb8ed5/terrain.png"><img src="runs/pr-180/22eb8ed5/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (51 s) | <a href="runs/pr-180/22eb8ed5/physics.png"><img src="runs/pr-180/22eb8ed5/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (233 s) | <a href="runs/pr-180/22eb8ed5/cinematic.png"><img src="runs/pr-180/22eb8ed5/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (17 s) | <a href="runs/pr-180/22eb8ed5/sunrise.png"><img src="runs/pr-180/22eb8ed5/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-180/22eb8ed5/noon.png"><img src="runs/pr-180/22eb8ed5/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-180/22eb8ed5/sunset.png"><img src="runs/pr-180/22eb8ed5/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-180/22eb8ed5/editor-time-of-day.png"><img src="runs/pr-180/22eb8ed5/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-180/22eb8ed5/showcase-hdri.png"><img src="runs/pr-180/22eb8ed5/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (35 s) | <a href="runs/pr-180/22eb8ed5/mountain-forest.png"><img src="runs/pr-180/22eb8ed5/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-163 @ `a8792188` — 2026-11-29 03:15 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46214509339) · ref `feat/r9-5-curve-placement` · commit [`a8792188`](https://github.com/tomerab1/quat-3d/commit/a87921883a17cfe82e5b85179873bb51becfcade)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-163/a8792188/showcase-editor.png"><img src="runs/pr-163/a8792188/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-163/a8792188/editor-inspector.png"><img src="runs/pr-163/a8792188/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-163/a8792188/showcase.png"><img src="runs/pr-163/a8792188/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-163/a8792188/terrain.png"><img src="runs/pr-163/a8792188/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-163/a8792188/physics.png"><img src="runs/pr-163/a8792188/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (162 s) | <a href="runs/pr-163/a8792188/cinematic.png"><img src="runs/pr-163/a8792188/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-163/a8792188/sunrise.png"><img src="runs/pr-163/a8792188/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-163/a8792188/noon.png"><img src="runs/pr-163/a8792188/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-163/a8792188/sunset.png"><img src="runs/pr-163/a8792188/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-163/a8792188/editor-time-of-day.png"><img src="runs/pr-163/a8792188/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-163/a8792188/showcase-hdri.png"><img src="runs/pr-163/a8792188/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-163/a8792188/mountain-forest.png"><img src="runs/pr-163/a8792188/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (25 s) | <a href="runs/pr-163/a8792188/scatter-curves.png"><img src="runs/pr-163/a8792188/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-144 @ `3170d1b6` — 2026-11-29 03:15 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46209608184) · ref `feat/r23-geometry` · commit [`3170d1b6`](https://github.com/tomerab1/quat-3d/commit/3170d1b6eebba60d5801ad756056d4242d88577a)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-144/3170d1b6/showcase-editor.png"><img src="runs/pr-144/3170d1b6/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-144/3170d1b6/editor-inspector.png"><img src="runs/pr-144/3170d1b6/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-144/3170d1b6/showcase.png"><img src="runs/pr-144/3170d1b6/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (60 s) | <a href="runs/pr-144/3170d1b6/terrain.png"><img src="runs/pr-144/3170d1b6/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (48 s) | <a href="runs/pr-144/3170d1b6/physics.png"><img src="runs/pr-144/3170d1b6/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (183 s) | <a href="runs/pr-144/3170d1b6/cinematic.png"><img src="runs/pr-144/3170d1b6/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (15 s) | <a href="runs/pr-144/3170d1b6/sunrise.png"><img src="runs/pr-144/3170d1b6/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (15 s) | <a href="runs/pr-144/3170d1b6/noon.png"><img src="runs/pr-144/3170d1b6/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (15 s) | <a href="runs/pr-144/3170d1b6/sunset.png"><img src="runs/pr-144/3170d1b6/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-144/3170d1b6/editor-time-of-day.png"><img src="runs/pr-144/3170d1b6/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (20 s) | <a href="runs/pr-144/3170d1b6/showcase-hdri.png"><img src="runs/pr-144/3170d1b6/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-144/3170d1b6/mountain-forest.png"><img src="runs/pr-144/3170d1b6/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-167 @ `cf08e3d3` — 2026-11-29 03:10 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46210542316) · ref `feat/r9-4-2-lod` · commit [`cf08e3d3`](https://github.com/tomerab1/quat-3d/commit/cf08e3d3759341a75a1d0b7e9d0944c4219c977e)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-167/cf08e3d3/showcase-editor.png"><img src="runs/pr-167/cf08e3d3/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-167/cf08e3d3/editor-inspector.png"><img src="runs/pr-167/cf08e3d3/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-167/cf08e3d3/showcase.png"><img src="runs/pr-167/cf08e3d3/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-167/cf08e3d3/terrain.png"><img src="runs/pr-167/cf08e3d3/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-167/cf08e3d3/physics.png"><img src="runs/pr-167/cf08e3d3/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (162 s) | <a href="runs/pr-167/cf08e3d3/cinematic.png"><img src="runs/pr-167/cf08e3d3/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-167/cf08e3d3/sunrise.png"><img src="runs/pr-167/cf08e3d3/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-167/cf08e3d3/noon.png"><img src="runs/pr-167/cf08e3d3/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-167/cf08e3d3/sunset.png"><img src="runs/pr-167/cf08e3d3/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-167/cf08e3d3/editor-time-of-day.png"><img src="runs/pr-167/cf08e3d3/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-167/cf08e3d3/showcase-hdri.png"><img src="runs/pr-167/cf08e3d3/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-167/cf08e3d3/mountain-forest.png"><img src="runs/pr-167/cf08e3d3/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## master @ `d94bacce` — 2026-11-29 03:07 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46209362969) · ref `master` · commit [`d94bacce`](https://github.com/tomerab1/quat-3d/commit/d94bacce69fdd7e42d67f19d0085314ee2659ba3)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/master/d94bacce/showcase-editor.png"><img src="runs/master/d94bacce/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/master/d94bacce/editor-inspector.png"><img src="runs/master/d94bacce/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/master/d94bacce/showcase.png"><img src="runs/master/d94bacce/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (74 s) | <a href="runs/master/d94bacce/terrain.png"><img src="runs/master/d94bacce/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (51 s) | <a href="runs/master/d94bacce/physics.png"><img src="runs/master/d94bacce/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (232 s) | <a href="runs/master/d94bacce/cinematic.png"><img src="runs/master/d94bacce/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (17 s) | <a href="runs/master/d94bacce/sunrise.png"><img src="runs/master/d94bacce/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/master/d94bacce/noon.png"><img src="runs/master/d94bacce/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/master/d94bacce/sunset.png"><img src="runs/master/d94bacce/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/master/d94bacce/editor-time-of-day.png"><img src="runs/master/d94bacce/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/master/d94bacce/showcase-hdri.png"><img src="runs/master/d94bacce/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (35 s) | <a href="runs/master/d94bacce/mountain-forest.png"><img src="runs/master/d94bacce/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-145 @ `907fe58e` — 2026-11-29 03:07 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46208886120) · ref `feat/r13-3-clouds-v2` · commit [`907fe58e`](https://github.com/tomerab1/quat-3d/commit/907fe58e30716cc206dd81496c3ad4650c516f79)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (16 s) | <a href="runs/pr-145/907fe58e/showcase-editor.png"><img src="runs/pr-145/907fe58e/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (14 s) | <a href="runs/pr-145/907fe58e/editor-inspector.png"><img src="runs/pr-145/907fe58e/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (21 s) | <a href="runs/pr-145/907fe58e/showcase.png"><img src="runs/pr-145/907fe58e/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (72 s) | <a href="runs/pr-145/907fe58e/terrain.png"><img src="runs/pr-145/907fe58e/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (66 s) | <a href="runs/pr-145/907fe58e/physics.png"><img src="runs/pr-145/907fe58e/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (182 s) | <a href="runs/pr-145/907fe58e/cinematic.png"><img src="runs/pr-145/907fe58e/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (22 s) | <a href="runs/pr-145/907fe58e/sunrise.png"><img src="runs/pr-145/907fe58e/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (25 s) | <a href="runs/pr-145/907fe58e/noon.png"><img src="runs/pr-145/907fe58e/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (26 s) | <a href="runs/pr-145/907fe58e/sunset.png"><img src="runs/pr-145/907fe58e/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (18 s) | <a href="runs/pr-145/907fe58e/editor-time-of-day.png"><img src="runs/pr-145/907fe58e/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-145/907fe58e/showcase-hdri.png"><img src="runs/pr-145/907fe58e/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (40 s) | <a href="runs/pr-145/907fe58e/mountain-forest.png"><img src="runs/pr-145/907fe58e/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `clouds-clear` — Clouds v2: clear sky, fair-weather cumuli under cirrus | ok (28 s) | <a href="runs/pr-145/907fe58e/clouds-clear.png"><img src="runs/pr-145/907fe58e/clouds-clear.png" width="320" alt="clouds-clear"></a> |
| `clouds-cumulus` — Clouds v2: a cumulus field | ok (33 s) | <a href="runs/pr-145/907fe58e/clouds-cumulus.png"><img src="runs/pr-145/907fe58e/clouds-cumulus.png" width="320" alt="clouds-cumulus"></a> |
| `clouds-overcast` — Clouds v2: overcast stratocumulus deck | ok (44 s) | <a href="runs/pr-145/907fe58e/clouds-overcast.png"><img src="runs/pr-145/907fe58e/clouds-overcast.png" width="320" alt="clouds-overcast"></a> |
| `clouds-sunset` — Clouds v2: cumulus at sunset (world clock) | ok (40 s) | <a href="runs/pr-145/907fe58e/clouds-sunset.png"><img src="runs/pr-145/907fe58e/clouds-sunset.png" width="320" alt="clouds-sunset"></a> |
| `foggy-valley` — Volumetric fog: a foggy valley in the mountain scene at sunrise | ok (35 s) | <a href="runs/pr-145/907fe58e/foggy-valley.png"><img src="runs/pr-145/907fe58e/foggy-valley.png" width="320" alt="foggy-valley"></a> |

## pr-141 @ `d58a364b` — 2026-11-29 03:06 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46204522669) · ref `fix/slang-spirv-layout` · commit [`d58a364b`](https://github.com/tomerab1/quat-3d/commit/d58a364be7369a045cefa741e05c5a0e6421e555)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (13 s) | <a href="runs/pr-141/d58a364b/showcase-editor.png"><img src="runs/pr-141/d58a364b/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-141/d58a364b/editor-inspector.png"><img src="runs/pr-141/d58a364b/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-141/d58a364b/showcase.png"><img src="runs/pr-141/d58a364b/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (74 s) | <a href="runs/pr-141/d58a364b/terrain.png"><img src="runs/pr-141/d58a364b/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (51 s) | <a href="runs/pr-141/d58a364b/physics.png"><img src="runs/pr-141/d58a364b/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (232 s) | <a href="runs/pr-141/d58a364b/cinematic.png"><img src="runs/pr-141/d58a364b/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (17 s) | <a href="runs/pr-141/d58a364b/sunrise.png"><img src="runs/pr-141/d58a364b/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-141/d58a364b/noon.png"><img src="runs/pr-141/d58a364b/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/pr-141/d58a364b/sunset.png"><img src="runs/pr-141/d58a364b/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-141/d58a364b/editor-time-of-day.png"><img src="runs/pr-141/d58a364b/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-141/d58a364b/showcase-hdri.png"><img src="runs/pr-141/d58a364b/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (35 s) | <a href="runs/pr-141/d58a364b/mountain-forest.png"><img src="runs/pr-141/d58a364b/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-154 @ `c46d3850` — 2026-11-29 03:06 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46204339856) · ref `feat/a11-2-subscriptions` · commit [`c46d3850`](https://github.com/tomerab1/quat-3d/commit/c46d3850909ac8985ffcf20835c890edc0489875)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-154/c46d3850/showcase-editor.png"><img src="runs/pr-154/c46d3850/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (11 s) | <a href="runs/pr-154/c46d3850/editor-inspector.png"><img src="runs/pr-154/c46d3850/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-154/c46d3850/showcase.png"><img src="runs/pr-154/c46d3850/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (72 s) | <a href="runs/pr-154/c46d3850/terrain.png"><img src="runs/pr-154/c46d3850/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (50 s) | <a href="runs/pr-154/c46d3850/physics.png"><img src="runs/pr-154/c46d3850/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (232 s) | <a href="runs/pr-154/c46d3850/cinematic.png"><img src="runs/pr-154/c46d3850/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-154/c46d3850/sunrise.png"><img src="runs/pr-154/c46d3850/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-154/c46d3850/noon.png"><img src="runs/pr-154/c46d3850/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-154/c46d3850/sunset.png"><img src="runs/pr-154/c46d3850/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-154/c46d3850/editor-time-of-day.png"><img src="runs/pr-154/c46d3850/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-154/c46d3850/showcase-hdri.png"><img src="runs/pr-154/c46d3850/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (35 s) | <a href="runs/pr-154/c46d3850/mountain-forest.png"><img src="runs/pr-154/c46d3850/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-195 @ `409a94f7` — 2026-11-29 02:59 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46207415274) · ref `feat/sdk-stable-headers-189` · commit [`409a94f7`](https://github.com/tomerab1/quat-3d/commit/409a94f7c71f28c9aa193be8f960c60409cea315)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-195/409a94f7/showcase-editor.png"><img src="runs/pr-195/409a94f7/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-195/409a94f7/editor-inspector.png"><img src="runs/pr-195/409a94f7/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-195/409a94f7/showcase.png"><img src="runs/pr-195/409a94f7/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (74 s) | <a href="runs/pr-195/409a94f7/terrain.png"><img src="runs/pr-195/409a94f7/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (51 s) | <a href="runs/pr-195/409a94f7/physics.png"><img src="runs/pr-195/409a94f7/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (232 s) | <a href="runs/pr-195/409a94f7/cinematic.png"><img src="runs/pr-195/409a94f7/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-195/409a94f7/sunrise.png"><img src="runs/pr-195/409a94f7/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-195/409a94f7/noon.png"><img src="runs/pr-195/409a94f7/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-195/409a94f7/sunset.png"><img src="runs/pr-195/409a94f7/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (11 s) | <a href="runs/pr-195/409a94f7/editor-time-of-day.png"><img src="runs/pr-195/409a94f7/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-195/409a94f7/showcase-hdri.png"><img src="runs/pr-195/409a94f7/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (34 s) | <a href="runs/pr-195/409a94f7/mountain-forest.png"><img src="runs/pr-195/409a94f7/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-127 @ `16f1d593` — 2026-11-29 02:56 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46207586990) · ref `feat/r22-2-night-sky` · commit [`16f1d593`](https://github.com/tomerab1/quat-3d/commit/16f1d5939aac4d32b198016a9b075006a5b5fb42)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-127/16f1d593/showcase-editor.png"><img src="runs/pr-127/16f1d593/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-127/16f1d593/editor-inspector.png"><img src="runs/pr-127/16f1d593/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-127/16f1d593/showcase.png"><img src="runs/pr-127/16f1d593/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-127/16f1d593/terrain.png"><img src="runs/pr-127/16f1d593/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-127/16f1d593/physics.png"><img src="runs/pr-127/16f1d593/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (162 s) | <a href="runs/pr-127/16f1d593/cinematic.png"><img src="runs/pr-127/16f1d593/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-127/16f1d593/sunrise.png"><img src="runs/pr-127/16f1d593/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-127/16f1d593/noon.png"><img src="runs/pr-127/16f1d593/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-127/16f1d593/sunset.png"><img src="runs/pr-127/16f1d593/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (12 s) | <a href="runs/pr-127/16f1d593/twilight.png"><img src="runs/pr-127/16f1d593/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (25 s) | <a href="runs/pr-127/16f1d593/night.png"><img src="runs/pr-127/16f1d593/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-127/16f1d593/editor-time-of-day.png"><img src="runs/pr-127/16f1d593/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-127/16f1d593/showcase-hdri.png"><img src="runs/pr-127/16f1d593/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-127/16f1d593/mountain-forest.png"><img src="runs/pr-127/16f1d593/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-148 @ `45a1105a` — 2026-11-29 02:55 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46205362905) · ref `feat/r23-2-dynamic-meshes` · commit [`45a1105a`](https://github.com/tomerab1/quat-3d/commit/45a1105a65b2a86546a41c900da6dd4ef0027b23)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/pr-148/45a1105a/showcase-editor.png"><img src="runs/pr-148/45a1105a/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (11 s) | <a href="runs/pr-148/45a1105a/editor-inspector.png"><img src="runs/pr-148/45a1105a/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-148/45a1105a/showcase.png"><img src="runs/pr-148/45a1105a/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (74 s) | <a href="runs/pr-148/45a1105a/terrain.png"><img src="runs/pr-148/45a1105a/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (50 s) | <a href="runs/pr-148/45a1105a/physics.png"><img src="runs/pr-148/45a1105a/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (232 s) | <a href="runs/pr-148/45a1105a/cinematic.png"><img src="runs/pr-148/45a1105a/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-148/45a1105a/sunrise.png"><img src="runs/pr-148/45a1105a/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-148/45a1105a/noon.png"><img src="runs/pr-148/45a1105a/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-148/45a1105a/sunset.png"><img src="runs/pr-148/45a1105a/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (11 s) | <a href="runs/pr-148/45a1105a/editor-time-of-day.png"><img src="runs/pr-148/45a1105a/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-148/45a1105a/showcase-hdri.png"><img src="runs/pr-148/45a1105a/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (35 s) | <a href="runs/pr-148/45a1105a/mountain-forest.png"><img src="runs/pr-148/45a1105a/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (14 s) | <a href="runs/pr-148/45a1105a/procedural-village.png"><img src="runs/pr-148/45a1105a/procedural-village.png" width="320" alt="procedural-village"></a> |

## pr-123 @ `53e9f33c` — 2026-11-29 02:49 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46206494919) · ref `feat/device-lost` · commit [`53e9f33c`](https://github.com/tomerab1/quat-3d/commit/53e9f33c88fb27c11b908c4dbc11325a5d64b507)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-123/53e9f33c/showcase-editor.png"><img src="runs/pr-123/53e9f33c/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-123/53e9f33c/editor-inspector.png"><img src="runs/pr-123/53e9f33c/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-123/53e9f33c/showcase.png"><img src="runs/pr-123/53e9f33c/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-123/53e9f33c/terrain.png"><img src="runs/pr-123/53e9f33c/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-123/53e9f33c/physics.png"><img src="runs/pr-123/53e9f33c/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (162 s) | <a href="runs/pr-123/53e9f33c/cinematic.png"><img src="runs/pr-123/53e9f33c/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-123/53e9f33c/sunrise.png"><img src="runs/pr-123/53e9f33c/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-123/53e9f33c/noon.png"><img src="runs/pr-123/53e9f33c/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-123/53e9f33c/sunset.png"><img src="runs/pr-123/53e9f33c/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-123/53e9f33c/editor-time-of-day.png"><img src="runs/pr-123/53e9f33c/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-123/53e9f33c/showcase-hdri.png"><img src="runs/pr-123/53e9f33c/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (25 s) | <a href="runs/pr-123/53e9f33c/mountain-forest.png"><img src="runs/pr-123/53e9f33c/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-149 @ `a8c814a0` — 2026-11-29 02:47 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46209619344) · ref `fix/hidpi-rendering` · commit [`a8c814a0`](https://github.com/tomerab1/quat-3d/commit/a8c814a0e21f3819d85f1b16e8ce02d6c22c0334)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-149/a8c814a0/showcase-editor.png"><img src="runs/pr-149/a8c814a0/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-149/a8c814a0/editor-inspector.png"><img src="runs/pr-149/a8c814a0/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-149/a8c814a0/showcase.png"><img src="runs/pr-149/a8c814a0/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (51 s) | <a href="runs/pr-149/a8c814a0/terrain.png"><img src="runs/pr-149/a8c814a0/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-149/a8c814a0/physics.png"><img src="runs/pr-149/a8c814a0/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (162 s) | <a href="runs/pr-149/a8c814a0/cinematic.png"><img src="runs/pr-149/a8c814a0/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-149/a8c814a0/sunrise.png"><img src="runs/pr-149/a8c814a0/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-149/a8c814a0/noon.png"><img src="runs/pr-149/a8c814a0/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-149/a8c814a0/sunset.png"><img src="runs/pr-149/a8c814a0/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-149/a8c814a0/editor-time-of-day.png"><img src="runs/pr-149/a8c814a0/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (17 s) | <a href="runs/pr-149/a8c814a0/showcase-hdri.png"><img src="runs/pr-149/a8c814a0/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (25 s) | <a href="runs/pr-149/a8c814a0/mountain-forest.png"><img src="runs/pr-149/a8c814a0/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-125 @ `45deaba8` — 2026-11-29 02:20 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46209519479) · ref `feat/ci-hardening` · commit [`45deaba8`](https://github.com/tomerab1/quat-3d/commit/45deaba8dcf76a82fbdee40976de3249d358f45c)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-125/45deaba8/showcase-editor.png"><img src="runs/pr-125/45deaba8/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-125/45deaba8/editor-inspector.png"><img src="runs/pr-125/45deaba8/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-125/45deaba8/showcase.png"><img src="runs/pr-125/45deaba8/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-125/45deaba8/terrain.png"><img src="runs/pr-125/45deaba8/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (42 s) | <a href="runs/pr-125/45deaba8/physics.png"><img src="runs/pr-125/45deaba8/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (162 s) | <a href="runs/pr-125/45deaba8/cinematic.png"><img src="runs/pr-125/45deaba8/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-125/45deaba8/sunrise.png"><img src="runs/pr-125/45deaba8/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-125/45deaba8/noon.png"><img src="runs/pr-125/45deaba8/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-125/45deaba8/sunset.png"><img src="runs/pr-125/45deaba8/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-125/45deaba8/editor-time-of-day.png"><img src="runs/pr-125/45deaba8/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-125/45deaba8/showcase-hdri.png"><img src="runs/pr-125/45deaba8/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-125/45deaba8/mountain-forest.png"><img src="runs/pr-125/45deaba8/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-163 @ `3694b7e7` — 2026-11-29 02:17 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46204937511) · ref `feat/r9-5-curve-placement` · commit [`3694b7e7`](https://github.com/tomerab1/quat-3d/commit/3694b7e7733d9b5301721fd2fc9d66014ed4c066)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-163/3694b7e7/showcase-editor.png"><img src="runs/pr-163/3694b7e7/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/pr-163/3694b7e7/editor-inspector.png"><img src="runs/pr-163/3694b7e7/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-163/3694b7e7/showcase.png"><img src="runs/pr-163/3694b7e7/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (44 s) | <a href="runs/pr-163/3694b7e7/terrain.png"><img src="runs/pr-163/3694b7e7/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (32 s) | <a href="runs/pr-163/3694b7e7/physics.png"><img src="runs/pr-163/3694b7e7/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (128 s) | <a href="runs/pr-163/3694b7e7/cinematic.png"><img src="runs/pr-163/3694b7e7/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (11 s) | <a href="runs/pr-163/3694b7e7/sunrise.png"><img src="runs/pr-163/3694b7e7/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (11 s) | <a href="runs/pr-163/3694b7e7/noon.png"><img src="runs/pr-163/3694b7e7/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (11 s) | <a href="runs/pr-163/3694b7e7/sunset.png"><img src="runs/pr-163/3694b7e7/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (8 s) | <a href="runs/pr-163/3694b7e7/editor-time-of-day.png"><img src="runs/pr-163/3694b7e7/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (14 s) | <a href="runs/pr-163/3694b7e7/showcase-hdri.png"><img src="runs/pr-163/3694b7e7/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (22 s) | <a href="runs/pr-163/3694b7e7/mountain-forest.png"><img src="runs/pr-163/3694b7e7/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (22 s) | <a href="runs/pr-163/3694b7e7/scatter-curves.png"><img src="runs/pr-163/3694b7e7/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-168 @ `b2eb02c6` — 2026-11-29 02:10 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46209653354) · ref `fix/r9-4-1-review` · commit [`b2eb02c6`](https://github.com/tomerab1/quat-3d/commit/b2eb02c60b1a3558ca99ccc7bed84f8ce59d0b2d)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-168/b2eb02c6/showcase-editor.png"><img src="runs/pr-168/b2eb02c6/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (7 s) | <a href="runs/pr-168/b2eb02c6/editor-inspector.png"><img src="runs/pr-168/b2eb02c6/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (10 s) | <a href="runs/pr-168/b2eb02c6/showcase.png"><img src="runs/pr-168/b2eb02c6/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (43 s) | <a href="runs/pr-168/b2eb02c6/terrain.png"><img src="runs/pr-168/b2eb02c6/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (30 s) | <a href="runs/pr-168/b2eb02c6/physics.png"><img src="runs/pr-168/b2eb02c6/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (122 s) | <a href="runs/pr-168/b2eb02c6/cinematic.png"><img src="runs/pr-168/b2eb02c6/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (10 s) | <a href="runs/pr-168/b2eb02c6/sunrise.png"><img src="runs/pr-168/b2eb02c6/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (9 s) | <a href="runs/pr-168/b2eb02c6/noon.png"><img src="runs/pr-168/b2eb02c6/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (10 s) | <a href="runs/pr-168/b2eb02c6/sunset.png"><img src="runs/pr-168/b2eb02c6/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (7 s) | <a href="runs/pr-168/b2eb02c6/editor-time-of-day.png"><img src="runs/pr-168/b2eb02c6/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (14 s) | <a href="runs/pr-168/b2eb02c6/showcase-hdri.png"><img src="runs/pr-168/b2eb02c6/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (21 s) | <a href="runs/pr-168/b2eb02c6/mountain-forest.png"><img src="runs/pr-168/b2eb02c6/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-167 @ `52aeb275` — 2026-11-29 01:58 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46203966165) · ref `feat/r9-4-2-lod` · commit [`52aeb275`](https://github.com/tomerab1/quat-3d/commit/52aeb2753d10ef594bf1ec7508b430ac8250937d)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-167/52aeb275/showcase-editor.png"><img src="runs/pr-167/52aeb275/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (11 s) | <a href="runs/pr-167/52aeb275/editor-inspector.png"><img src="runs/pr-167/52aeb275/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (16 s) | <a href="runs/pr-167/52aeb275/showcase.png"><img src="runs/pr-167/52aeb275/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (65 s) | <a href="runs/pr-167/52aeb275/terrain.png"><img src="runs/pr-167/52aeb275/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (52 s) | <a href="runs/pr-167/52aeb275/physics.png"><img src="runs/pr-167/52aeb275/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (192 s) | <a href="runs/pr-167/52aeb275/cinematic.png"><img src="runs/pr-167/52aeb275/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (16 s) | <a href="runs/pr-167/52aeb275/sunrise.png"><img src="runs/pr-167/52aeb275/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (15 s) | <a href="runs/pr-167/52aeb275/noon.png"><img src="runs/pr-167/52aeb275/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (16 s) | <a href="runs/pr-167/52aeb275/sunset.png"><img src="runs/pr-167/52aeb275/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (11 s) | <a href="runs/pr-167/52aeb275/editor-time-of-day.png"><img src="runs/pr-167/52aeb275/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (22 s) | <a href="runs/pr-167/52aeb275/showcase-hdri.png"><img src="runs/pr-167/52aeb275/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (32 s) | <a href="runs/pr-167/52aeb275/mountain-forest.png"><img src="runs/pr-167/52aeb275/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-144 @ `5e4efaf9` — 2026-11-29 01:51 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46205351691) · ref `feat/r23-geometry` · commit [`5e4efaf9`](https://github.com/tomerab1/quat-3d/commit/5e4efaf927a3e162edfc537341e991849fce29bb)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-144/5e4efaf9/showcase-editor.png"><img src="runs/pr-144/5e4efaf9/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-144/5e4efaf9/editor-inspector.png"><img src="runs/pr-144/5e4efaf9/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-144/5e4efaf9/showcase.png"><img src="runs/pr-144/5e4efaf9/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-144/5e4efaf9/terrain.png"><img src="runs/pr-144/5e4efaf9/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-144/5e4efaf9/physics.png"><img src="runs/pr-144/5e4efaf9/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/pr-144/5e4efaf9/cinematic.png"><img src="runs/pr-144/5e4efaf9/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-144/5e4efaf9/sunrise.png"><img src="runs/pr-144/5e4efaf9/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-144/5e4efaf9/noon.png"><img src="runs/pr-144/5e4efaf9/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-144/5e4efaf9/sunset.png"><img src="runs/pr-144/5e4efaf9/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-144/5e4efaf9/editor-time-of-day.png"><img src="runs/pr-144/5e4efaf9/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-144/5e4efaf9/showcase-hdri.png"><img src="runs/pr-144/5e4efaf9/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-144/5e4efaf9/mountain-forest.png"><img src="runs/pr-144/5e4efaf9/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-180 @ `7337ac25` — 2026-11-29 01:38 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46205823713) · ref `fix/player-fly-camera` · commit [`7337ac25`](https://github.com/tomerab1/quat-3d/commit/7337ac25afa4b1aa34cbb1bd1a9f0cc9260bf3d5)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-180/7337ac25/showcase-editor.png"><img src="runs/pr-180/7337ac25/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-180/7337ac25/editor-inspector.png"><img src="runs/pr-180/7337ac25/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-180/7337ac25/showcase.png"><img src="runs/pr-180/7337ac25/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (58 s) | <a href="runs/pr-180/7337ac25/terrain.png"><img src="runs/pr-180/7337ac25/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (42 s) | <a href="runs/pr-180/7337ac25/physics.png"><img src="runs/pr-180/7337ac25/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (179 s) | <a href="runs/pr-180/7337ac25/cinematic.png"><img src="runs/pr-180/7337ac25/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-180/7337ac25/sunrise.png"><img src="runs/pr-180/7337ac25/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-180/7337ac25/noon.png"><img src="runs/pr-180/7337ac25/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-180/7337ac25/sunset.png"><img src="runs/pr-180/7337ac25/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-180/7337ac25/editor-time-of-day.png"><img src="runs/pr-180/7337ac25/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-180/7337ac25/showcase-hdri.png"><img src="runs/pr-180/7337ac25/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-180/7337ac25/mountain-forest.png"><img src="runs/pr-180/7337ac25/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-127 @ `fa973e2c` — 2026-11-29 01:29 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46203339066) · ref `feat/r22-2-night-sky` · commit [`fa973e2c`](https://github.com/tomerab1/quat-3d/commit/fa973e2c318574de549e019d0036e04f6bbc2bd3)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-127/fa973e2c/showcase-editor.png"><img src="runs/pr-127/fa973e2c/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-127/fa973e2c/editor-inspector.png"><img src="runs/pr-127/fa973e2c/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-127/fa973e2c/showcase.png"><img src="runs/pr-127/fa973e2c/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-127/fa973e2c/terrain.png"><img src="runs/pr-127/fa973e2c/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (42 s) | <a href="runs/pr-127/fa973e2c/physics.png"><img src="runs/pr-127/fa973e2c/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (160 s) | <a href="runs/pr-127/fa973e2c/cinematic.png"><img src="runs/pr-127/fa973e2c/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-127/fa973e2c/sunrise.png"><img src="runs/pr-127/fa973e2c/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-127/fa973e2c/noon.png"><img src="runs/pr-127/fa973e2c/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-127/fa973e2c/sunset.png"><img src="runs/pr-127/fa973e2c/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-127/fa973e2c/twilight.png"><img src="runs/pr-127/fa973e2c/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (24 s) | <a href="runs/pr-127/fa973e2c/night.png"><img src="runs/pr-127/fa973e2c/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-127/fa973e2c/editor-time-of-day.png"><img src="runs/pr-127/fa973e2c/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-127/fa973e2c/showcase-hdri.png"><img src="runs/pr-127/fa973e2c/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-127/fa973e2c/mountain-forest.png"><img src="runs/pr-127/fa973e2c/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## master @ `cf94cd07` — 2026-11-29 01:28 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46203219898) · ref `master` · commit [`cf94cd07`](https://github.com/tomerab1/quat-3d/commit/cf94cd07ba83b375dd43e2756d3fc02a66c28b09)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/master/cf94cd07/showcase-editor.png"><img src="runs/master/cf94cd07/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (11 s) | <a href="runs/master/cf94cd07/editor-inspector.png"><img src="runs/master/cf94cd07/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/master/cf94cd07/showcase.png"><img src="runs/master/cf94cd07/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (73 s) | <a href="runs/master/cf94cd07/terrain.png"><img src="runs/master/cf94cd07/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (50 s) | <a href="runs/master/cf94cd07/physics.png"><img src="runs/master/cf94cd07/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (232 s) | <a href="runs/master/cf94cd07/cinematic.png"><img src="runs/master/cf94cd07/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (17 s) | <a href="runs/master/cf94cd07/sunrise.png"><img src="runs/master/cf94cd07/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/master/cf94cd07/noon.png"><img src="runs/master/cf94cd07/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/master/cf94cd07/sunset.png"><img src="runs/master/cf94cd07/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/master/cf94cd07/editor-time-of-day.png"><img src="runs/master/cf94cd07/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/master/cf94cd07/showcase-hdri.png"><img src="runs/master/cf94cd07/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (34 s) | <a href="runs/master/cf94cd07/mountain-forest.png"><img src="runs/master/cf94cd07/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-169 @ `34874d75` — 2026-11-29 01:25 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46205587537) · ref `feat/r13-2-precipitation` · commit [`34874d75`](https://github.com/tomerab1/quat-3d/commit/34874d75a64eb7b47cc66529e8486d2b1ef57709)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-169/34874d75/showcase-editor.png"><img src="runs/pr-169/34874d75/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-169/34874d75/editor-inspector.png"><img src="runs/pr-169/34874d75/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-169/34874d75/showcase.png"><img src="runs/pr-169/34874d75/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-169/34874d75/terrain.png"><img src="runs/pr-169/34874d75/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-169/34874d75/physics.png"><img src="runs/pr-169/34874d75/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (161 s) | <a href="runs/pr-169/34874d75/cinematic.png"><img src="runs/pr-169/34874d75/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-169/34874d75/sunrise.png"><img src="runs/pr-169/34874d75/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-169/34874d75/noon.png"><img src="runs/pr-169/34874d75/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-169/34874d75/sunset.png"><img src="runs/pr-169/34874d75/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-169/34874d75/editor-time-of-day.png"><img src="runs/pr-169/34874d75/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (17 s) | <a href="runs/pr-169/34874d75/showcase-hdri.png"><img src="runs/pr-169/34874d75/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (25 s) | <a href="runs/pr-169/34874d75/mountain-forest.png"><img src="runs/pr-169/34874d75/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | ok (18 s) | <a href="runs/pr-169/34874d75/rain-third-person.png"><img src="runs/pr-169/34874d75/rain-third-person.png" width="320" alt="rain-third-person"></a> |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | ok (18 s) | <a href="runs/pr-169/34874d75/snowfall.png"><img src="runs/pr-169/34874d75/snowfall.png" width="320" alt="snowfall"></a> |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | ok (18 s) | <a href="runs/pr-169/34874d75/storm-lightning.png"><img src="runs/pr-169/34874d75/storm-lightning.png" width="320" alt="storm-lightning"></a> |

## pr-148 @ `b9c87d0b` — 2026-11-29 00:54 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46203472407) · ref `feat/r23-2-dynamic-meshes` · commit [`b9c87d0b`](https://github.com/tomerab1/quat-3d/commit/b9c87d0bfa8418f979c33b7fe4c7018b53b0867b)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-148/b9c87d0b/showcase-editor.png"><img src="runs/pr-148/b9c87d0b/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-148/b9c87d0b/editor-inspector.png"><img src="runs/pr-148/b9c87d0b/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-148/b9c87d0b/showcase.png"><img src="runs/pr-148/b9c87d0b/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (52 s) | <a href="runs/pr-148/b9c87d0b/terrain.png"><img src="runs/pr-148/b9c87d0b/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-148/b9c87d0b/physics.png"><img src="runs/pr-148/b9c87d0b/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (162 s) | <a href="runs/pr-148/b9c87d0b/cinematic.png"><img src="runs/pr-148/b9c87d0b/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-148/b9c87d0b/sunrise.png"><img src="runs/pr-148/b9c87d0b/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-148/b9c87d0b/noon.png"><img src="runs/pr-148/b9c87d0b/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-148/b9c87d0b/sunset.png"><img src="runs/pr-148/b9c87d0b/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-148/b9c87d0b/editor-time-of-day.png"><img src="runs/pr-148/b9c87d0b/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-148/b9c87d0b/showcase-hdri.png"><img src="runs/pr-148/b9c87d0b/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-148/b9c87d0b/mountain-forest.png"><img src="runs/pr-148/b9c87d0b/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (11 s) | <a href="runs/pr-148/b9c87d0b/procedural-village.png"><img src="runs/pr-148/b9c87d0b/procedural-village.png" width="320" alt="procedural-village"></a> |

## pr-170 @ `740a50b5` — 2026-11-29 00:41 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46203581799) · ref `feat/a11-spline-policies` · commit [`740a50b5`](https://github.com/tomerab1/quat-3d/commit/740a50b5ba1c0f21382e3032dd6589d8e86dd4b5)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-170/740a50b5/showcase-editor.png"><img src="runs/pr-170/740a50b5/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-170/740a50b5/editor-inspector.png"><img src="runs/pr-170/740a50b5/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-170/740a50b5/showcase.png"><img src="runs/pr-170/740a50b5/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-170/740a50b5/terrain.png"><img src="runs/pr-170/740a50b5/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-170/740a50b5/physics.png"><img src="runs/pr-170/740a50b5/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (162 s) | <a href="runs/pr-170/740a50b5/cinematic.png"><img src="runs/pr-170/740a50b5/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-170/740a50b5/sunrise.png"><img src="runs/pr-170/740a50b5/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-170/740a50b5/noon.png"><img src="runs/pr-170/740a50b5/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-170/740a50b5/sunset.png"><img src="runs/pr-170/740a50b5/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-170/740a50b5/editor-time-of-day.png"><img src="runs/pr-170/740a50b5/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (17 s) | <a href="runs/pr-170/740a50b5/showcase-hdri.png"><img src="runs/pr-170/740a50b5/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (25 s) | <a href="runs/pr-170/740a50b5/mountain-forest.png"><img src="runs/pr-170/740a50b5/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-149 @ `e0308812` — 2026-11-29 00:41 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46202473445) · ref `fix/hidpi-rendering` · commit [`e0308812`](https://github.com/tomerab1/quat-3d/commit/e03088128a4a4fd733aa94aa68ac55b42bf81cd8)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (13 s) | <a href="runs/pr-149/e0308812/showcase-editor.png"><img src="runs/pr-149/e0308812/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-149/e0308812/editor-inspector.png"><img src="runs/pr-149/e0308812/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-149/e0308812/showcase.png"><img src="runs/pr-149/e0308812/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (70 s) | <a href="runs/pr-149/e0308812/terrain.png"><img src="runs/pr-149/e0308812/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (55 s) | <a href="runs/pr-149/e0308812/physics.png"><img src="runs/pr-149/e0308812/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (216 s) | <a href="runs/pr-149/e0308812/cinematic.png"><img src="runs/pr-149/e0308812/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (17 s) | <a href="runs/pr-149/e0308812/sunrise.png"><img src="runs/pr-149/e0308812/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-149/e0308812/noon.png"><img src="runs/pr-149/e0308812/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-149/e0308812/sunset.png"><img src="runs/pr-149/e0308812/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-149/e0308812/editor-time-of-day.png"><img src="runs/pr-149/e0308812/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-149/e0308812/showcase-hdri.png"><img src="runs/pr-149/e0308812/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (34 s) | <a href="runs/pr-149/e0308812/mountain-forest.png"><img src="runs/pr-149/e0308812/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-135 @ `7459d9c4` — 2026-11-29 00:41 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46202571312) · ref `feat/g19-terrain-edits` · commit [`7459d9c4`](https://github.com/tomerab1/quat-3d/commit/7459d9c45fe9abda15e2a581c16aaa2456218aad)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-135/7459d9c4/showcase-editor.png"><img src="runs/pr-135/7459d9c4/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-135/7459d9c4/editor-inspector.png"><img src="runs/pr-135/7459d9c4/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-135/7459d9c4/showcase.png"><img src="runs/pr-135/7459d9c4/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (74 s) | <a href="runs/pr-135/7459d9c4/terrain.png"><img src="runs/pr-135/7459d9c4/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (50 s) | <a href="runs/pr-135/7459d9c4/physics.png"><img src="runs/pr-135/7459d9c4/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (232 s) | <a href="runs/pr-135/7459d9c4/cinematic.png"><img src="runs/pr-135/7459d9c4/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (17 s) | <a href="runs/pr-135/7459d9c4/sunrise.png"><img src="runs/pr-135/7459d9c4/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-135/7459d9c4/noon.png"><img src="runs/pr-135/7459d9c4/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-135/7459d9c4/sunset.png"><img src="runs/pr-135/7459d9c4/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-135/7459d9c4/editor-time-of-day.png"><img src="runs/pr-135/7459d9c4/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-135/7459d9c4/showcase-hdri.png"><img src="runs/pr-135/7459d9c4/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (35 s) | <a href="runs/pr-135/7459d9c4/mountain-forest.png"><img src="runs/pr-135/7459d9c4/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (34 s) | <a href="runs/pr-135/7459d9c4/terrain-edits.png"><img src="runs/pr-135/7459d9c4/terrain-edits.png" width="320" alt="terrain-edits"></a> |

## pr-144 @ `43ee0c9c` — 2026-11-29 00:39 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46202653393) · ref `feat/r23-geometry` · commit [`43ee0c9c`](https://github.com/tomerab1/quat-3d/commit/43ee0c9cadeb433dbc4b37024852a3945fbcac70)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-144/43ee0c9c/showcase-editor.png"><img src="runs/pr-144/43ee0c9c/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-144/43ee0c9c/editor-inspector.png"><img src="runs/pr-144/43ee0c9c/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-144/43ee0c9c/showcase.png"><img src="runs/pr-144/43ee0c9c/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-144/43ee0c9c/terrain.png"><img src="runs/pr-144/43ee0c9c/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-144/43ee0c9c/physics.png"><img src="runs/pr-144/43ee0c9c/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (163 s) | <a href="runs/pr-144/43ee0c9c/cinematic.png"><img src="runs/pr-144/43ee0c9c/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-144/43ee0c9c/sunrise.png"><img src="runs/pr-144/43ee0c9c/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-144/43ee0c9c/noon.png"><img src="runs/pr-144/43ee0c9c/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-144/43ee0c9c/sunset.png"><img src="runs/pr-144/43ee0c9c/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-144/43ee0c9c/editor-time-of-day.png"><img src="runs/pr-144/43ee0c9c/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-144/43ee0c9c/showcase-hdri.png"><img src="runs/pr-144/43ee0c9c/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-144/43ee0c9c/mountain-forest.png"><img src="runs/pr-144/43ee0c9c/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-134 @ `672f0d2a` — 2026-11-29 00:26 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46201107155) · ref `feat/r25-1-seasons` · commit [`672f0d2a`](https://github.com/tomerab1/quat-3d/commit/672f0d2ac6103b8c989812102521f190cd15c937)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-134/672f0d2a/showcase-editor.png"><img src="runs/pr-134/672f0d2a/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-134/672f0d2a/editor-inspector.png"><img src="runs/pr-134/672f0d2a/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-134/672f0d2a/showcase.png"><img src="runs/pr-134/672f0d2a/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-134/672f0d2a/terrain.png"><img src="runs/pr-134/672f0d2a/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-134/672f0d2a/physics.png"><img src="runs/pr-134/672f0d2a/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (162 s) | <a href="runs/pr-134/672f0d2a/cinematic.png"><img src="runs/pr-134/672f0d2a/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-134/672f0d2a/sunrise.png"><img src="runs/pr-134/672f0d2a/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-134/672f0d2a/noon.png"><img src="runs/pr-134/672f0d2a/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-134/672f0d2a/sunset.png"><img src="runs/pr-134/672f0d2a/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-134/672f0d2a/editor-time-of-day.png"><img src="runs/pr-134/672f0d2a/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-134/672f0d2a/showcase-hdri.png"><img src="runs/pr-134/672f0d2a/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-134/672f0d2a/mountain-forest.png"><img src="runs/pr-134/672f0d2a/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (22 s) | <a href="runs/pr-134/672f0d2a/season-spring.png"><img src="runs/pr-134/672f0d2a/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (20 s) | <a href="runs/pr-134/672f0d2a/season-summer.png"><img src="runs/pr-134/672f0d2a/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (22 s) | <a href="runs/pr-134/672f0d2a/season-autumn.png"><img src="runs/pr-134/672f0d2a/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (23 s) | <a href="runs/pr-134/672f0d2a/season-winter.png"><img src="runs/pr-134/672f0d2a/season-winter.png" width="320" alt="season-winter"></a> |

## pr-150 @ `14de41aa` — 2026-11-29 00:26 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46199932898) · ref `feat/terrain-materials` · commit [`14de41aa`](https://github.com/tomerab1/quat-3d/commit/14de41aae70338d71f7fe68c75ed58eae1f4467f)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-150/14de41aa/showcase-editor.png"><img src="runs/pr-150/14de41aa/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-150/14de41aa/editor-inspector.png"><img src="runs/pr-150/14de41aa/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-150/14de41aa/showcase.png"><img src="runs/pr-150/14de41aa/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (148 s) | <a href="runs/pr-150/14de41aa/terrain.png"><img src="runs/pr-150/14de41aa/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-150/14de41aa/physics.png"><img src="runs/pr-150/14de41aa/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (175 s) | <a href="runs/pr-150/14de41aa/cinematic.png"><img src="runs/pr-150/14de41aa/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-150/14de41aa/sunrise.png"><img src="runs/pr-150/14de41aa/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-150/14de41aa/noon.png"><img src="runs/pr-150/14de41aa/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-150/14de41aa/sunset.png"><img src="runs/pr-150/14de41aa/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-150/14de41aa/editor-time-of-day.png"><img src="runs/pr-150/14de41aa/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (19 s) | <a href="runs/pr-150/14de41aa/showcase-hdri.png"><img src="runs/pr-150/14de41aa/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (73 s) | <a href="runs/pr-150/14de41aa/mountain-forest.png"><img src="runs/pr-150/14de41aa/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-materials` — Terrain materials (R26.1): meadow hill, rock ridges, dirt in gullies, GPU grass | ok (106 s) | <a href="runs/pr-150/14de41aa/terrain-materials.png"><img src="runs/pr-150/14de41aa/terrain-materials.png" width="320" alt="terrain-materials"></a> |
| `terrain-forest` — Fir forest on forest-floor terrain (R26.1 + hashed alpha foliage R26.3) | ok (261 s) | <a href="runs/pr-150/14de41aa/terrain-forest.png"><img src="runs/pr-150/14de41aa/terrain-forest.png" width="320" alt="terrain-forest"></a> |

## pr-154 @ `0ef01531` — 2026-11-29 00:25 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46200408181) · ref `feat/a11-2-subscriptions` · commit [`0ef01531`](https://github.com/tomerab1/quat-3d/commit/0ef01531e8cc87673ca19dbbd82965724ba9dceb)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-154/0ef01531/showcase-editor.png"><img src="runs/pr-154/0ef01531/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-154/0ef01531/editor-inspector.png"><img src="runs/pr-154/0ef01531/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-154/0ef01531/showcase.png"><img src="runs/pr-154/0ef01531/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (72 s) | <a href="runs/pr-154/0ef01531/terrain.png"><img src="runs/pr-154/0ef01531/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (51 s) | <a href="runs/pr-154/0ef01531/physics.png"><img src="runs/pr-154/0ef01531/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (248 s) | <a href="runs/pr-154/0ef01531/cinematic.png"><img src="runs/pr-154/0ef01531/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (17 s) | <a href="runs/pr-154/0ef01531/sunrise.png"><img src="runs/pr-154/0ef01531/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-154/0ef01531/noon.png"><img src="runs/pr-154/0ef01531/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-154/0ef01531/sunset.png"><img src="runs/pr-154/0ef01531/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-154/0ef01531/editor-time-of-day.png"><img src="runs/pr-154/0ef01531/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-154/0ef01531/showcase-hdri.png"><img src="runs/pr-154/0ef01531/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (40 s) | <a href="runs/pr-154/0ef01531/mountain-forest.png"><img src="runs/pr-154/0ef01531/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-168 @ `ed7fc55f` — 2026-11-29 00:20 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46200940866) · ref `fix/r9-4-1-review` · commit [`ed7fc55f`](https://github.com/tomerab1/quat-3d/commit/ed7fc55f89fc50b139647877866cc446d76ddb18)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-168/ed7fc55f/showcase-editor.png"><img src="runs/pr-168/ed7fc55f/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-168/ed7fc55f/editor-inspector.png"><img src="runs/pr-168/ed7fc55f/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-168/ed7fc55f/showcase.png"><img src="runs/pr-168/ed7fc55f/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (58 s) | <a href="runs/pr-168/ed7fc55f/terrain.png"><img src="runs/pr-168/ed7fc55f/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (42 s) | <a href="runs/pr-168/ed7fc55f/physics.png"><img src="runs/pr-168/ed7fc55f/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (179 s) | <a href="runs/pr-168/ed7fc55f/cinematic.png"><img src="runs/pr-168/ed7fc55f/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-168/ed7fc55f/sunrise.png"><img src="runs/pr-168/ed7fc55f/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-168/ed7fc55f/noon.png"><img src="runs/pr-168/ed7fc55f/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-168/ed7fc55f/sunset.png"><img src="runs/pr-168/ed7fc55f/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-168/ed7fc55f/editor-time-of-day.png"><img src="runs/pr-168/ed7fc55f/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-168/ed7fc55f/showcase-hdri.png"><img src="runs/pr-168/ed7fc55f/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-168/ed7fc55f/mountain-forest.png"><img src="runs/pr-168/ed7fc55f/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-123 @ `bef17c4e` — 2026-11-29 00:19 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46200895655) · ref `feat/device-lost` · commit [`bef17c4e`](https://github.com/tomerab1/quat-3d/commit/bef17c4e403a2b365cff90d3c2f7d7bdd57f9cc3)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (13 s) | <a href="runs/pr-123/bef17c4e/showcase-editor.png"><img src="runs/pr-123/bef17c4e/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (11 s) | <a href="runs/pr-123/bef17c4e/editor-inspector.png"><img src="runs/pr-123/bef17c4e/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-123/bef17c4e/showcase.png"><img src="runs/pr-123/bef17c4e/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (69 s) | <a href="runs/pr-123/bef17c4e/terrain.png"><img src="runs/pr-123/bef17c4e/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (55 s) | <a href="runs/pr-123/bef17c4e/physics.png"><img src="runs/pr-123/bef17c4e/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (213 s) | <a href="runs/pr-123/bef17c4e/cinematic.png"><img src="runs/pr-123/bef17c4e/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-123/bef17c4e/sunrise.png"><img src="runs/pr-123/bef17c4e/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-123/bef17c4e/noon.png"><img src="runs/pr-123/bef17c4e/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-123/bef17c4e/sunset.png"><img src="runs/pr-123/bef17c4e/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (11 s) | <a href="runs/pr-123/bef17c4e/editor-time-of-day.png"><img src="runs/pr-123/bef17c4e/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-123/bef17c4e/showcase-hdri.png"><img src="runs/pr-123/bef17c4e/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (33 s) | <a href="runs/pr-123/bef17c4e/mountain-forest.png"><img src="runs/pr-123/bef17c4e/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-127 @ `67d9876c` — 2026-11-29 00:02 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46192236829) · ref `feat/r22-2-night-sky` · commit [`67d9876c`](https://github.com/tomerab1/quat-3d/commit/67d9876c6865437a6fe89d10e10137b5e30560dc)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-127/67d9876c/showcase-editor.png"><img src="runs/pr-127/67d9876c/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-127/67d9876c/editor-inspector.png"><img src="runs/pr-127/67d9876c/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-127/67d9876c/showcase.png"><img src="runs/pr-127/67d9876c/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-127/67d9876c/terrain.png"><img src="runs/pr-127/67d9876c/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-127/67d9876c/physics.png"><img src="runs/pr-127/67d9876c/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (173 s) | <a href="runs/pr-127/67d9876c/cinematic.png"><img src="runs/pr-127/67d9876c/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-127/67d9876c/sunrise.png"><img src="runs/pr-127/67d9876c/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-127/67d9876c/noon.png"><img src="runs/pr-127/67d9876c/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-127/67d9876c/sunset.png"><img src="runs/pr-127/67d9876c/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-127/67d9876c/twilight.png"><img src="runs/pr-127/67d9876c/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | ok (28 s) | <a href="runs/pr-127/67d9876c/night.png"><img src="runs/pr-127/67d9876c/night.png" width="320" alt="night"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-127/67d9876c/editor-time-of-day.png"><img src="runs/pr-127/67d9876c/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-127/67d9876c/showcase-hdri.png"><img src="runs/pr-127/67d9876c/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-127/67d9876c/mountain-forest.png"><img src="runs/pr-127/67d9876c/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-141 @ `7bba7ba8` — 2026-11-28 23:57 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46198144456) · ref `fix/slang-spirv-layout` · commit [`7bba7ba8`](https://github.com/tomerab1/quat-3d/commit/7bba7ba8bc2d7af0f0b8755b811a02b2273e4ccc)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-141/7bba7ba8/showcase-editor.png"><img src="runs/pr-141/7bba7ba8/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-141/7bba7ba8/editor-inspector.png"><img src="runs/pr-141/7bba7ba8/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-141/7bba7ba8/showcase.png"><img src="runs/pr-141/7bba7ba8/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-141/7bba7ba8/terrain.png"><img src="runs/pr-141/7bba7ba8/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-141/7bba7ba8/physics.png"><img src="runs/pr-141/7bba7ba8/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (173 s) | <a href="runs/pr-141/7bba7ba8/cinematic.png"><img src="runs/pr-141/7bba7ba8/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-141/7bba7ba8/sunrise.png"><img src="runs/pr-141/7bba7ba8/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-141/7bba7ba8/noon.png"><img src="runs/pr-141/7bba7ba8/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-141/7bba7ba8/sunset.png"><img src="runs/pr-141/7bba7ba8/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-141/7bba7ba8/editor-time-of-day.png"><img src="runs/pr-141/7bba7ba8/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-141/7bba7ba8/showcase-hdri.png"><img src="runs/pr-141/7bba7ba8/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-141/7bba7ba8/mountain-forest.png"><img src="runs/pr-141/7bba7ba8/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## master @ `e9b371f6` — 2026-11-28 23:55 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46197838530) · ref `master` · commit [`e9b371f6`](https://github.com/tomerab1/quat-3d/commit/e9b371f6fe4982e9d18b55a106092e8d21b29911)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/master/e9b371f6/showcase-editor.png"><img src="runs/master/e9b371f6/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/master/e9b371f6/editor-inspector.png"><img src="runs/master/e9b371f6/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/master/e9b371f6/showcase.png"><img src="runs/master/e9b371f6/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/master/e9b371f6/terrain.png"><img src="runs/master/e9b371f6/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/master/e9b371f6/physics.png"><img src="runs/master/e9b371f6/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (172 s) | <a href="runs/master/e9b371f6/cinematic.png"><img src="runs/master/e9b371f6/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/master/e9b371f6/sunrise.png"><img src="runs/master/e9b371f6/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/master/e9b371f6/noon.png"><img src="runs/master/e9b371f6/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/master/e9b371f6/sunset.png"><img src="runs/master/e9b371f6/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/master/e9b371f6/editor-time-of-day.png"><img src="runs/master/e9b371f6/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/master/e9b371f6/showcase-hdri.png"><img src="runs/master/e9b371f6/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/master/e9b371f6/mountain-forest.png"><img src="runs/master/e9b371f6/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-140 @ `963f6f26` — 2026-11-28 23:53 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46188330943) · ref `feat/g17-1-game-modules` · commit [`963f6f26`](https://github.com/tomerab1/quat-3d/commit/963f6f26beb1b4477f3f5125cb0704577c812359)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-140/963f6f26/showcase-editor.png"><img src="runs/pr-140/963f6f26/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-140/963f6f26/editor-inspector.png"><img src="runs/pr-140/963f6f26/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-140/963f6f26/showcase.png"><img src="runs/pr-140/963f6f26/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (72 s) | <a href="runs/pr-140/963f6f26/terrain.png"><img src="runs/pr-140/963f6f26/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (50 s) | <a href="runs/pr-140/963f6f26/physics.png"><img src="runs/pr-140/963f6f26/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (246 s) | <a href="runs/pr-140/963f6f26/cinematic.png"><img src="runs/pr-140/963f6f26/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (17 s) | <a href="runs/pr-140/963f6f26/sunrise.png"><img src="runs/pr-140/963f6f26/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-140/963f6f26/noon.png"><img src="runs/pr-140/963f6f26/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-140/963f6f26/sunset.png"><img src="runs/pr-140/963f6f26/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-140/963f6f26/editor-time-of-day.png"><img src="runs/pr-140/963f6f26/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-140/963f6f26/showcase-hdri.png"><img src="runs/pr-140/963f6f26/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (40 s) | <a href="runs/pr-140/963f6f26/mountain-forest.png"><img src="runs/pr-140/963f6f26/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-133 @ `94474710` — 2026-11-28 23:47 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46188825589) · ref `feat/a11-mcp-protocol` · commit [`94474710`](https://github.com/tomerab1/quat-3d/commit/94474710ed6816ac1f7c44972c8cc9f421a812c8)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-133/94474710/showcase-editor.png"><img src="runs/pr-133/94474710/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-133/94474710/editor-inspector.png"><img src="runs/pr-133/94474710/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-133/94474710/showcase.png"><img src="runs/pr-133/94474710/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (71 s) | <a href="runs/pr-133/94474710/terrain.png"><img src="runs/pr-133/94474710/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (50 s) | <a href="runs/pr-133/94474710/physics.png"><img src="runs/pr-133/94474710/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (246 s) | <a href="runs/pr-133/94474710/cinematic.png"><img src="runs/pr-133/94474710/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-133/94474710/sunrise.png"><img src="runs/pr-133/94474710/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-133/94474710/noon.png"><img src="runs/pr-133/94474710/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-133/94474710/sunset.png"><img src="runs/pr-133/94474710/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-133/94474710/editor-time-of-day.png"><img src="runs/pr-133/94474710/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-133/94474710/showcase-hdri.png"><img src="runs/pr-133/94474710/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (38 s) | <a href="runs/pr-133/94474710/mountain-forest.png"><img src="runs/pr-133/94474710/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-163 @ `5cb5049d` — 2026-11-28 23:43 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46197910203) · ref `feat/r9-5-curve-placement` · commit [`5cb5049d`](https://github.com/tomerab1/quat-3d/commit/5cb5049d6a683615f563aaccfb2152eef88e38c0)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-163/5cb5049d/showcase-editor.png"><img src="runs/pr-163/5cb5049d/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-163/5cb5049d/editor-inspector.png"><img src="runs/pr-163/5cb5049d/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-163/5cb5049d/showcase.png"><img src="runs/pr-163/5cb5049d/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (52 s) | <a href="runs/pr-163/5cb5049d/terrain.png"><img src="runs/pr-163/5cb5049d/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-163/5cb5049d/physics.png"><img src="runs/pr-163/5cb5049d/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (171 s) | <a href="runs/pr-163/5cb5049d/cinematic.png"><img src="runs/pr-163/5cb5049d/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-163/5cb5049d/sunrise.png"><img src="runs/pr-163/5cb5049d/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-163/5cb5049d/noon.png"><img src="runs/pr-163/5cb5049d/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-163/5cb5049d/sunset.png"><img src="runs/pr-163/5cb5049d/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-163/5cb5049d/editor-time-of-day.png"><img src="runs/pr-163/5cb5049d/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-163/5cb5049d/showcase-hdri.png"><img src="runs/pr-163/5cb5049d/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-163/5cb5049d/mountain-forest.png"><img src="runs/pr-163/5cb5049d/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | ok (25 s) | <a href="runs/pr-163/5cb5049d/scatter-curves.png"><img src="runs/pr-163/5cb5049d/scatter-curves.png" width="320" alt="scatter-curves"></a> |

## pr-158 @ `b0fb88fb` — 2026-11-28 23:29 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46195896423) · ref `feat/s9-1-order-constraints` · commit [`b0fb88fb`](https://github.com/tomerab1/quat-3d/commit/b0fb88fb3ed782baf15514b0f766863c20e6794c)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (13 s) | <a href="runs/pr-158/b0fb88fb/showcase-editor.png"><img src="runs/pr-158/b0fb88fb/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (11 s) | <a href="runs/pr-158/b0fb88fb/editor-inspector.png"><img src="runs/pr-158/b0fb88fb/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-158/b0fb88fb/showcase.png"><img src="runs/pr-158/b0fb88fb/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (69 s) | <a href="runs/pr-158/b0fb88fb/terrain.png"><img src="runs/pr-158/b0fb88fb/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (56 s) | <a href="runs/pr-158/b0fb88fb/physics.png"><img src="runs/pr-158/b0fb88fb/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (229 s) | <a href="runs/pr-158/b0fb88fb/cinematic.png"><img src="runs/pr-158/b0fb88fb/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (17 s) | <a href="runs/pr-158/b0fb88fb/sunrise.png"><img src="runs/pr-158/b0fb88fb/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-158/b0fb88fb/noon.png"><img src="runs/pr-158/b0fb88fb/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-158/b0fb88fb/sunset.png"><img src="runs/pr-158/b0fb88fb/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (11 s) | <a href="runs/pr-158/b0fb88fb/editor-time-of-day.png"><img src="runs/pr-158/b0fb88fb/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-158/b0fb88fb/showcase-hdri.png"><img src="runs/pr-158/b0fb88fb/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (38 s) | <a href="runs/pr-158/b0fb88fb/mountain-forest.png"><img src="runs/pr-158/b0fb88fb/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-123 @ `85b481ce` — 2026-11-28 23:24 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46192535856) · ref `feat/device-lost` · commit [`85b481ce`](https://github.com/tomerab1/quat-3d/commit/85b481cebf605b20c28bbad9b020fd3e412e435a)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-123/85b481ce/showcase-editor.png"><img src="runs/pr-123/85b481ce/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-123/85b481ce/editor-inspector.png"><img src="runs/pr-123/85b481ce/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-123/85b481ce/showcase.png"><img src="runs/pr-123/85b481ce/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (74 s) | <a href="runs/pr-123/85b481ce/terrain.png"><img src="runs/pr-123/85b481ce/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (52 s) | <a href="runs/pr-123/85b481ce/physics.png"><img src="runs/pr-123/85b481ce/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (249 s) | <a href="runs/pr-123/85b481ce/cinematic.png"><img src="runs/pr-123/85b481ce/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-123/85b481ce/sunrise.png"><img src="runs/pr-123/85b481ce/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-123/85b481ce/noon.png"><img src="runs/pr-123/85b481ce/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-123/85b481ce/sunset.png"><img src="runs/pr-123/85b481ce/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-123/85b481ce/editor-time-of-day.png"><img src="runs/pr-123/85b481ce/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-123/85b481ce/showcase-hdri.png"><img src="runs/pr-123/85b481ce/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (39 s) | <a href="runs/pr-123/85b481ce/mountain-forest.png"><img src="runs/pr-123/85b481ce/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-139 @ `fe02c7b0` — 2026-11-28 23:11 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46190384167) · ref `feat/hdri-clock` · commit [`fe02c7b0`](https://github.com/tomerab1/quat-3d/commit/fe02c7b0cd8ef22ab4513200ba6fd5537e23031a)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-139/fe02c7b0/showcase-editor.png"><img src="runs/pr-139/fe02c7b0/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (13 s) | <a href="runs/pr-139/fe02c7b0/editor-inspector.png"><img src="runs/pr-139/fe02c7b0/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (19 s) | <a href="runs/pr-139/fe02c7b0/showcase.png"><img src="runs/pr-139/fe02c7b0/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (76 s) | <a href="runs/pr-139/fe02c7b0/terrain.png"><img src="runs/pr-139/fe02c7b0/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (58 s) | <a href="runs/pr-139/fe02c7b0/physics.png"><img src="runs/pr-139/fe02c7b0/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (292 s) | <a href="runs/pr-139/fe02c7b0/cinematic.png"><img src="runs/pr-139/fe02c7b0/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (19 s) | <a href="runs/pr-139/fe02c7b0/sunrise.png"><img src="runs/pr-139/fe02c7b0/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/pr-139/fe02c7b0/noon.png"><img src="runs/pr-139/fe02c7b0/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/pr-139/fe02c7b0/sunset.png"><img src="runs/pr-139/fe02c7b0/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (13 s) | <a href="runs/pr-139/fe02c7b0/editor-time-of-day.png"><img src="runs/pr-139/fe02c7b0/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (25 s) | <a href="runs/pr-139/fe02c7b0/showcase-hdri.png"><img src="runs/pr-139/fe02c7b0/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (45 s) | <a href="runs/pr-139/fe02c7b0/mountain-forest.png"><img src="runs/pr-139/fe02c7b0/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-149 @ `2b92365d` — 2026-11-28 23:06 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46189334087) · ref `fix/hidpi-rendering` · commit [`2b92365d`](https://github.com/tomerab1/quat-3d/commit/2b92365dbaed8dcb57bb7fcc82b99d1a0a667414)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (8 s) | <a href="runs/pr-149/2b92365d/showcase-editor.png"><img src="runs/pr-149/2b92365d/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (7 s) | <a href="runs/pr-149/2b92365d/editor-inspector.png"><img src="runs/pr-149/2b92365d/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-149/2b92365d/showcase.png"><img src="runs/pr-149/2b92365d/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (45 s) | <a href="runs/pr-149/2b92365d/terrain.png"><img src="runs/pr-149/2b92365d/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (33 s) | <a href="runs/pr-149/2b92365d/physics.png"><img src="runs/pr-149/2b92365d/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (139 s) | <a href="runs/pr-149/2b92365d/cinematic.png"><img src="runs/pr-149/2b92365d/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (12 s) | <a href="runs/pr-149/2b92365d/sunrise.png"><img src="runs/pr-149/2b92365d/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (11 s) | <a href="runs/pr-149/2b92365d/noon.png"><img src="runs/pr-149/2b92365d/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (11 s) | <a href="runs/pr-149/2b92365d/sunset.png"><img src="runs/pr-149/2b92365d/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (8 s) | <a href="runs/pr-149/2b92365d/editor-time-of-day.png"><img src="runs/pr-149/2b92365d/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (16 s) | <a href="runs/pr-149/2b92365d/showcase-hdri.png"><img src="runs/pr-149/2b92365d/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (26 s) | <a href="runs/pr-149/2b92365d/mountain-forest.png"><img src="runs/pr-149/2b92365d/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-151 @ `42c40023` — 2026-11-28 23:01 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46193507641) · ref `feat/r9-4-gpu-culling` · commit [`42c40023`](https://github.com/tomerab1/quat-3d/commit/42c40023d20d5e9494c0824f2f7bdbd9db288899)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-151/42c40023/showcase-editor.png"><img src="runs/pr-151/42c40023/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-151/42c40023/editor-inspector.png"><img src="runs/pr-151/42c40023/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-151/42c40023/showcase.png"><img src="runs/pr-151/42c40023/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-151/42c40023/terrain.png"><img src="runs/pr-151/42c40023/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (42 s) | <a href="runs/pr-151/42c40023/physics.png"><img src="runs/pr-151/42c40023/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (161 s) | <a href="runs/pr-151/42c40023/cinematic.png"><img src="runs/pr-151/42c40023/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-151/42c40023/sunrise.png"><img src="runs/pr-151/42c40023/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-151/42c40023/noon.png"><img src="runs/pr-151/42c40023/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-151/42c40023/sunset.png"><img src="runs/pr-151/42c40023/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-151/42c40023/editor-time-of-day.png"><img src="runs/pr-151/42c40023/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-151/42c40023/showcase-hdri.png"><img src="runs/pr-151/42c40023/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (25 s) | <a href="runs/pr-151/42c40023/mountain-forest.png"><img src="runs/pr-151/42c40023/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## master @ `2b7176bf` — 2026-11-28 23:00 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46193794792) · ref `master` · commit [`2b7176bf`](https://github.com/tomerab1/quat-3d/commit/2b7176bf383f0cffc5d8b86adbf2bfa5b164d7b2)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/master/2b7176bf/showcase-editor.png"><img src="runs/master/2b7176bf/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/master/2b7176bf/editor-inspector.png"><img src="runs/master/2b7176bf/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/master/2b7176bf/showcase.png"><img src="runs/master/2b7176bf/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/master/2b7176bf/terrain.png"><img src="runs/master/2b7176bf/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/master/2b7176bf/physics.png"><img src="runs/master/2b7176bf/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (171 s) | <a href="runs/master/2b7176bf/cinematic.png"><img src="runs/master/2b7176bf/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/master/2b7176bf/sunrise.png"><img src="runs/master/2b7176bf/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/master/2b7176bf/noon.png"><img src="runs/master/2b7176bf/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/master/2b7176bf/sunset.png"><img src="runs/master/2b7176bf/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/master/2b7176bf/editor-time-of-day.png"><img src="runs/master/2b7176bf/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/master/2b7176bf/showcase-hdri.png"><img src="runs/master/2b7176bf/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/master/2b7176bf/mountain-forest.png"><img src="runs/master/2b7176bf/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-154 @ `4c0e463b` — 2026-11-28 22:57 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46189111136) · ref `feat/a11-2-subscriptions` · commit [`4c0e463b`](https://github.com/tomerab1/quat-3d/commit/4c0e463b8fce300db91321b6f6f47bfa0a8da6b3)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-154/4c0e463b/showcase-editor.png"><img src="runs/pr-154/4c0e463b/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-154/4c0e463b/editor-inspector.png"><img src="runs/pr-154/4c0e463b/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-154/4c0e463b/showcase.png"><img src="runs/pr-154/4c0e463b/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-154/4c0e463b/terrain.png"><img src="runs/pr-154/4c0e463b/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-154/4c0e463b/physics.png"><img src="runs/pr-154/4c0e463b/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (173 s) | <a href="runs/pr-154/4c0e463b/cinematic.png"><img src="runs/pr-154/4c0e463b/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-154/4c0e463b/sunrise.png"><img src="runs/pr-154/4c0e463b/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-154/4c0e463b/noon.png"><img src="runs/pr-154/4c0e463b/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-154/4c0e463b/sunset.png"><img src="runs/pr-154/4c0e463b/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-154/4c0e463b/editor-time-of-day.png"><img src="runs/pr-154/4c0e463b/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-154/4c0e463b/showcase-hdri.png"><img src="runs/pr-154/4c0e463b/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-154/4c0e463b/mountain-forest.png"><img src="runs/pr-154/4c0e463b/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-134 @ `6cba1b98` — 2026-11-28 22:46 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46190794460) · ref `feat/r25-1-seasons` · commit [`6cba1b98`](https://github.com/tomerab1/quat-3d/commit/6cba1b98fde81b90149d598b14566d478f961c7c)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-134/6cba1b98/showcase-editor.png"><img src="runs/pr-134/6cba1b98/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-134/6cba1b98/editor-inspector.png"><img src="runs/pr-134/6cba1b98/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-134/6cba1b98/showcase.png"><img src="runs/pr-134/6cba1b98/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (72 s) | <a href="runs/pr-134/6cba1b98/terrain.png"><img src="runs/pr-134/6cba1b98/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (51 s) | <a href="runs/pr-134/6cba1b98/physics.png"><img src="runs/pr-134/6cba1b98/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (247 s) | <a href="runs/pr-134/6cba1b98/cinematic.png"><img src="runs/pr-134/6cba1b98/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-134/6cba1b98/sunrise.png"><img src="runs/pr-134/6cba1b98/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-134/6cba1b98/noon.png"><img src="runs/pr-134/6cba1b98/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-134/6cba1b98/sunset.png"><img src="runs/pr-134/6cba1b98/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (11 s) | <a href="runs/pr-134/6cba1b98/editor-time-of-day.png"><img src="runs/pr-134/6cba1b98/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-134/6cba1b98/showcase-hdri.png"><img src="runs/pr-134/6cba1b98/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (38 s) | <a href="runs/pr-134/6cba1b98/mountain-forest.png"><img src="runs/pr-134/6cba1b98/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east), wet ground and puddles after rain | ok (33 s) | <a href="runs/pr-134/6cba1b98/season-spring.png"><img src="runs/pr-134/6cba1b98/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east), dry ground | ok (33 s) | <a href="runs/pr-134/6cba1b98/season-summer.png"><img src="runs/pr-134/6cba1b98/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east), wet ground after showers | ok (32 s) | <a href="runs/pr-134/6cba1b98/season-autumn.png"><img src="runs/pr-134/6cba1b98/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east), snow lying | ok (34 s) | <a href="runs/pr-134/6cba1b98/season-winter.png"><img src="runs/pr-134/6cba1b98/season-winter.png" width="320" alt="season-winter"></a> |

## pr-127 @ `6dfeb146` — 2026-11-28 22:45 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46188660788) · ref `feat/r22-2-night-sky` · commit [`6dfeb146`](https://github.com/tomerab1/quat-3d/commit/6dfeb146a3a90b1610e2c3bf82fc7afed0e562d3)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-127/6dfeb146/showcase-editor.png"><img src="runs/pr-127/6dfeb146/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-127/6dfeb146/editor-inspector.png"><img src="runs/pr-127/6dfeb146/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-127/6dfeb146/showcase.png"><img src="runs/pr-127/6dfeb146/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-127/6dfeb146/terrain.png"><img src="runs/pr-127/6dfeb146/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-127/6dfeb146/physics.png"><img src="runs/pr-127/6dfeb146/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (172 s) | <a href="runs/pr-127/6dfeb146/cinematic.png"><img src="runs/pr-127/6dfeb146/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-127/6dfeb146/sunrise.png"><img src="runs/pr-127/6dfeb146/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-127/6dfeb146/noon.png"><img src="runs/pr-127/6dfeb146/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-127/6dfeb146/sunset.png"><img src="runs/pr-127/6dfeb146/sunset.png" width="320" alt="sunset"></a> |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | ok (13 s) | <a href="runs/pr-127/6dfeb146/twilight.png"><img src="runs/pr-127/6dfeb146/twilight.png" width="320" alt="twilight"></a> |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | bad capture: exact-black rectangle x 0-1279, y 377-719 (47.6% of the frame): a NaN/Inf in the HDR chain? (29 s) | — |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-127/6dfeb146/editor-time-of-day.png"><img src="runs/pr-127/6dfeb146/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-127/6dfeb146/showcase-hdri.png"><img src="runs/pr-127/6dfeb146/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-127/6dfeb146/mountain-forest.png"><img src="runs/pr-127/6dfeb146/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-141 @ `5467fd07` — 2026-11-28 22:45 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46187931892) · ref `fix/slang-spirv-layout` · commit [`5467fd07`](https://github.com/tomerab1/quat-3d/commit/5467fd07ced182f2735497c42f04047cc41d27de)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-141/5467fd07/showcase-editor.png"><img src="runs/pr-141/5467fd07/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-141/5467fd07/editor-inspector.png"><img src="runs/pr-141/5467fd07/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-141/5467fd07/showcase.png"><img src="runs/pr-141/5467fd07/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-141/5467fd07/terrain.png"><img src="runs/pr-141/5467fd07/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-141/5467fd07/physics.png"><img src="runs/pr-141/5467fd07/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (173 s) | <a href="runs/pr-141/5467fd07/cinematic.png"><img src="runs/pr-141/5467fd07/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-141/5467fd07/sunrise.png"><img src="runs/pr-141/5467fd07/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-141/5467fd07/noon.png"><img src="runs/pr-141/5467fd07/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-141/5467fd07/sunset.png"><img src="runs/pr-141/5467fd07/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-141/5467fd07/editor-time-of-day.png"><img src="runs/pr-141/5467fd07/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-141/5467fd07/showcase-hdri.png"><img src="runs/pr-141/5467fd07/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-141/5467fd07/mountain-forest.png"><img src="runs/pr-141/5467fd07/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-135 @ `a696e882` — 2026-11-28 22:43 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46189197185) · ref `feat/g19-terrain-edits` · commit [`a696e882`](https://github.com/tomerab1/quat-3d/commit/a696e882ee499d8827c2b1676e257fbda27dde46)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-135/a696e882/showcase-editor.png"><img src="runs/pr-135/a696e882/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-135/a696e882/editor-inspector.png"><img src="runs/pr-135/a696e882/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-135/a696e882/showcase.png"><img src="runs/pr-135/a696e882/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-135/a696e882/terrain.png"><img src="runs/pr-135/a696e882/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-135/a696e882/physics.png"><img src="runs/pr-135/a696e882/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (173 s) | <a href="runs/pr-135/a696e882/cinematic.png"><img src="runs/pr-135/a696e882/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-135/a696e882/sunrise.png"><img src="runs/pr-135/a696e882/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-135/a696e882/noon.png"><img src="runs/pr-135/a696e882/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-135/a696e882/sunset.png"><img src="runs/pr-135/a696e882/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-135/a696e882/editor-time-of-day.png"><img src="runs/pr-135/a696e882/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-135/a696e882/showcase-hdri.png"><img src="runs/pr-135/a696e882/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-135/a696e882/mountain-forest.png"><img src="runs/pr-135/a696e882/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (26 s) | <a href="runs/pr-135/a696e882/terrain-edits.png"><img src="runs/pr-135/a696e882/terrain-edits.png" width="320" alt="terrain-edits"></a> |

## pr-140 @ `52d54b32` — 2026-11-28 22:40 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46184543178) · ref `feat/g17-1-game-modules` · commit [`52d54b32`](https://github.com/tomerab1/quat-3d/commit/52d54b32dfe3811f8f9830db05e3a5ee49063e27)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-140/52d54b32/showcase-editor.png"><img src="runs/pr-140/52d54b32/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-140/52d54b32/editor-inspector.png"><img src="runs/pr-140/52d54b32/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-140/52d54b32/showcase.png"><img src="runs/pr-140/52d54b32/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (56 s) | <a href="runs/pr-140/52d54b32/terrain.png"><img src="runs/pr-140/52d54b32/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (41 s) | <a href="runs/pr-140/52d54b32/physics.png"><img src="runs/pr-140/52d54b32/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (189 s) | <a href="runs/pr-140/52d54b32/cinematic.png"><img src="runs/pr-140/52d54b32/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-140/52d54b32/sunrise.png"><img src="runs/pr-140/52d54b32/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-140/52d54b32/noon.png"><img src="runs/pr-140/52d54b32/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-140/52d54b32/sunset.png"><img src="runs/pr-140/52d54b32/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-140/52d54b32/editor-time-of-day.png"><img src="runs/pr-140/52d54b32/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-140/52d54b32/showcase-hdri.png"><img src="runs/pr-140/52d54b32/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (31 s) | <a href="runs/pr-140/52d54b32/mountain-forest.png"><img src="runs/pr-140/52d54b32/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-137 @ `aef8de9b` — 2026-11-28 22:39 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46190426200) · ref `feat/r20-footprint` · commit [`aef8de9b`](https://github.com/tomerab1/quat-3d/commit/aef8de9bee7905a0c3a500e32ff81cc553362769)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-137/aef8de9b/showcase-editor.png"><img src="runs/pr-137/aef8de9b/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-137/aef8de9b/editor-inspector.png"><img src="runs/pr-137/aef8de9b/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-137/aef8de9b/showcase.png"><img src="runs/pr-137/aef8de9b/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-137/aef8de9b/terrain.png"><img src="runs/pr-137/aef8de9b/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-137/aef8de9b/physics.png"><img src="runs/pr-137/aef8de9b/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (172 s) | <a href="runs/pr-137/aef8de9b/cinematic.png"><img src="runs/pr-137/aef8de9b/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-137/aef8de9b/sunrise.png"><img src="runs/pr-137/aef8de9b/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-137/aef8de9b/noon.png"><img src="runs/pr-137/aef8de9b/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-137/aef8de9b/sunset.png"><img src="runs/pr-137/aef8de9b/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-137/aef8de9b/editor-time-of-day.png"><img src="runs/pr-137/aef8de9b/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-137/aef8de9b/showcase-hdri.png"><img src="runs/pr-137/aef8de9b/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-137/aef8de9b/mountain-forest.png"><img src="runs/pr-137/aef8de9b/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-133 @ `b16b0bca` — 2026-11-28 22:35 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46184339006) · ref `feat/a11-mcp-protocol` · commit [`b16b0bca`](https://github.com/tomerab1/quat-3d/commit/b16b0bca9c7fa0b10c1cb6365c36a6eb92f2b437)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-133/b16b0bca/showcase-editor.png"><img src="runs/pr-133/b16b0bca/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (7 s) | <a href="runs/pr-133/b16b0bca/editor-inspector.png"><img src="runs/pr-133/b16b0bca/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-133/b16b0bca/showcase.png"><img src="runs/pr-133/b16b0bca/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (45 s) | <a href="runs/pr-133/b16b0bca/terrain.png"><img src="runs/pr-133/b16b0bca/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (33 s) | <a href="runs/pr-133/b16b0bca/physics.png"><img src="runs/pr-133/b16b0bca/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (138 s) | <a href="runs/pr-133/b16b0bca/cinematic.png"><img src="runs/pr-133/b16b0bca/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (11 s) | <a href="runs/pr-133/b16b0bca/sunrise.png"><img src="runs/pr-133/b16b0bca/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (11 s) | <a href="runs/pr-133/b16b0bca/noon.png"><img src="runs/pr-133/b16b0bca/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (11 s) | <a href="runs/pr-133/b16b0bca/sunset.png"><img src="runs/pr-133/b16b0bca/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (7 s) | <a href="runs/pr-133/b16b0bca/editor-time-of-day.png"><img src="runs/pr-133/b16b0bca/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (14 s) | <a href="runs/pr-133/b16b0bca/showcase-hdri.png"><img src="runs/pr-133/b16b0bca/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (25 s) | <a href="runs/pr-133/b16b0bca/mountain-forest.png"><img src="runs/pr-133/b16b0bca/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-144 @ `e36bd439` — 2026-11-28 22:28 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46188423963) · ref `feat/r23-geometry` · commit [`e36bd439`](https://github.com/tomerab1/quat-3d/commit/e36bd439d7cea1e3d8f2157528f21a4d6df95f14)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-144/e36bd439/showcase-editor.png"><img src="runs/pr-144/e36bd439/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-144/e36bd439/editor-inspector.png"><img src="runs/pr-144/e36bd439/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-144/e36bd439/showcase.png"><img src="runs/pr-144/e36bd439/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (71 s) | <a href="runs/pr-144/e36bd439/terrain.png"><img src="runs/pr-144/e36bd439/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (50 s) | <a href="runs/pr-144/e36bd439/physics.png"><img src="runs/pr-144/e36bd439/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (246 s) | <a href="runs/pr-144/e36bd439/cinematic.png"><img src="runs/pr-144/e36bd439/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (17 s) | <a href="runs/pr-144/e36bd439/sunrise.png"><img src="runs/pr-144/e36bd439/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-144/e36bd439/noon.png"><img src="runs/pr-144/e36bd439/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-144/e36bd439/sunset.png"><img src="runs/pr-144/e36bd439/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-144/e36bd439/editor-time-of-day.png"><img src="runs/pr-144/e36bd439/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-144/e36bd439/showcase-hdri.png"><img src="runs/pr-144/e36bd439/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (39 s) | <a href="runs/pr-144/e36bd439/mountain-forest.png"><img src="runs/pr-144/e36bd439/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-148 @ `9bc7f55f` — 2026-11-28 22:26 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46189106151) · ref `feat/r23-2-dynamic-meshes` · commit [`9bc7f55f`](https://github.com/tomerab1/quat-3d/commit/9bc7f55f5f3ab6e3dccd5822c5273f56eabf964b)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/pr-148/9bc7f55f/showcase-editor.png"><img src="runs/pr-148/9bc7f55f/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (13 s) | <a href="runs/pr-148/9bc7f55f/editor-inspector.png"><img src="runs/pr-148/9bc7f55f/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (19 s) | <a href="runs/pr-148/9bc7f55f/showcase.png"><img src="runs/pr-148/9bc7f55f/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (78 s) | <a href="runs/pr-148/9bc7f55f/terrain.png"><img src="runs/pr-148/9bc7f55f/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (60 s) | <a href="runs/pr-148/9bc7f55f/physics.png"><img src="runs/pr-148/9bc7f55f/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (299 s) | <a href="runs/pr-148/9bc7f55f/cinematic.png"><img src="runs/pr-148/9bc7f55f/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (19 s) | <a href="runs/pr-148/9bc7f55f/sunrise.png"><img src="runs/pr-148/9bc7f55f/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (19 s) | <a href="runs/pr-148/9bc7f55f/noon.png"><img src="runs/pr-148/9bc7f55f/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (19 s) | <a href="runs/pr-148/9bc7f55f/sunset.png"><img src="runs/pr-148/9bc7f55f/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (13 s) | <a href="runs/pr-148/9bc7f55f/editor-time-of-day.png"><img src="runs/pr-148/9bc7f55f/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (26 s) | <a href="runs/pr-148/9bc7f55f/showcase-hdri.png"><img src="runs/pr-148/9bc7f55f/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (46 s) | <a href="runs/pr-148/9bc7f55f/mountain-forest.png"><img src="runs/pr-148/9bc7f55f/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | ok (15 s) | <a href="runs/pr-148/9bc7f55f/procedural-village.png"><img src="runs/pr-148/9bc7f55f/procedural-village.png" width="320" alt="procedural-village"></a> |

## pr-143 @ `871d37b0` — 2026-11-28 22:26 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46190255026) · ref `feat/grass-v2` · commit [`871d37b0`](https://github.com/tomerab1/quat-3d/commit/871d37b0768b2c1ccc1fe77637ba2d54990cca11)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-143/871d37b0/showcase-editor.png"><img src="runs/pr-143/871d37b0/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-143/871d37b0/editor-inspector.png"><img src="runs/pr-143/871d37b0/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-143/871d37b0/showcase.png"><img src="runs/pr-143/871d37b0/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-143/871d37b0/terrain.png"><img src="runs/pr-143/871d37b0/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-143/871d37b0/physics.png"><img src="runs/pr-143/871d37b0/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (171 s) | <a href="runs/pr-143/871d37b0/cinematic.png"><img src="runs/pr-143/871d37b0/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-143/871d37b0/sunrise.png"><img src="runs/pr-143/871d37b0/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-143/871d37b0/noon.png"><img src="runs/pr-143/871d37b0/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-143/871d37b0/sunset.png"><img src="runs/pr-143/871d37b0/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-143/871d37b0/editor-time-of-day.png"><img src="runs/pr-143/871d37b0/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-143/871d37b0/showcase-hdri.png"><img src="runs/pr-143/871d37b0/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-143/871d37b0/mountain-forest.png"><img src="runs/pr-143/871d37b0/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-158 @ `e516f532` — 2026-11-28 22:21 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46190093908) · ref `feat/s9-1-order-constraints` · commit [`e516f532`](https://github.com/tomerab1/quat-3d/commit/e516f532aff44414919d24fe76e981cadd6b4878)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (13 s) | <a href="runs/pr-158/e516f532/showcase-editor.png"><img src="runs/pr-158/e516f532/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-158/e516f532/editor-inspector.png"><img src="runs/pr-158/e516f532/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-158/e516f532/showcase.png"><img src="runs/pr-158/e516f532/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (68 s) | <a href="runs/pr-158/e516f532/terrain.png"><img src="runs/pr-158/e516f532/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (55 s) | <a href="runs/pr-158/e516f532/physics.png"><img src="runs/pr-158/e516f532/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (229 s) | <a href="runs/pr-158/e516f532/cinematic.png"><img src="runs/pr-158/e516f532/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (17 s) | <a href="runs/pr-158/e516f532/sunrise.png"><img src="runs/pr-158/e516f532/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-158/e516f532/noon.png"><img src="runs/pr-158/e516f532/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-158/e516f532/sunset.png"><img src="runs/pr-158/e516f532/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (11 s) | <a href="runs/pr-158/e516f532/editor-time-of-day.png"><img src="runs/pr-158/e516f532/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-158/e516f532/showcase-hdri.png"><img src="runs/pr-158/e516f532/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (38 s) | <a href="runs/pr-158/e516f532/mountain-forest.png"><img src="runs/pr-158/e516f532/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-150 @ `25b66254` — 2026-11-28 22:21 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46183281960) · ref `feat/terrain-materials` · commit [`25b66254`](https://github.com/tomerab1/quat-3d/commit/25b66254b6540f964e442ca3be0a2f692b633cbe)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-150/25b66254/showcase-editor.png"><img src="runs/pr-150/25b66254/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-150/25b66254/editor-inspector.png"><img src="runs/pr-150/25b66254/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-150/25b66254/showcase.png"><img src="runs/pr-150/25b66254/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (156 s) | <a href="runs/pr-150/25b66254/terrain.png"><img src="runs/pr-150/25b66254/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (41 s) | <a href="runs/pr-150/25b66254/physics.png"><img src="runs/pr-150/25b66254/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (191 s) | <a href="runs/pr-150/25b66254/cinematic.png"><img src="runs/pr-150/25b66254/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-150/25b66254/sunrise.png"><img src="runs/pr-150/25b66254/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-150/25b66254/noon.png"><img src="runs/pr-150/25b66254/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-150/25b66254/sunset.png"><img src="runs/pr-150/25b66254/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-150/25b66254/editor-time-of-day.png"><img src="runs/pr-150/25b66254/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-150/25b66254/showcase-hdri.png"><img src="runs/pr-150/25b66254/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (79 s) | <a href="runs/pr-150/25b66254/mountain-forest.png"><img src="runs/pr-150/25b66254/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-materials` — Terrain materials (R26.1): meadow hill, rock ridges, dirt in gullies, GPU grass | ok (111 s) | <a href="runs/pr-150/25b66254/terrain-materials.png"><img src="runs/pr-150/25b66254/terrain-materials.png" width="320" alt="terrain-materials"></a> |
| `terrain-forest` — Fir forest on forest-floor terrain (R26.1 + hashed alpha foliage R26.3) | ok (247 s) | <a href="runs/pr-150/25b66254/terrain-forest.png"><img src="runs/pr-150/25b66254/terrain-forest.png" width="320" alt="terrain-forest"></a> |

## pr-131 @ `9a963cd2` — 2026-11-28 22:05 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46188926395) · ref `feat/g18-splines` · commit [`9a963cd2`](https://github.com/tomerab1/quat-3d/commit/9a963cd245c02584ea138a2552801c5bd588175b)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-131/9a963cd2/showcase-editor.png"><img src="runs/pr-131/9a963cd2/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-131/9a963cd2/editor-inspector.png"><img src="runs/pr-131/9a963cd2/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-131/9a963cd2/showcase.png"><img src="runs/pr-131/9a963cd2/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-131/9a963cd2/terrain.png"><img src="runs/pr-131/9a963cd2/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-131/9a963cd2/physics.png"><img src="runs/pr-131/9a963cd2/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (171 s) | <a href="runs/pr-131/9a963cd2/cinematic.png"><img src="runs/pr-131/9a963cd2/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-131/9a963cd2/sunrise.png"><img src="runs/pr-131/9a963cd2/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-131/9a963cd2/noon.png"><img src="runs/pr-131/9a963cd2/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-131/9a963cd2/sunset.png"><img src="runs/pr-131/9a963cd2/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-131/9a963cd2/editor-time-of-day.png"><img src="runs/pr-131/9a963cd2/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (17 s) | <a href="runs/pr-131/9a963cd2/showcase-hdri.png"><img src="runs/pr-131/9a963cd2/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-131/9a963cd2/mountain-forest.png"><img src="runs/pr-131/9a963cd2/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-154 @ `679269c0` — 2026-11-28 21:52 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46184693525) · ref `feat/a11-2-subscriptions` · commit [`679269c0`](https://github.com/tomerab1/quat-3d/commit/679269c08b6ddc4e8e0100de4bba3716872aca42)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-154/679269c0/showcase-editor.png"><img src="runs/pr-154/679269c0/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-154/679269c0/editor-inspector.png"><img src="runs/pr-154/679269c0/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-154/679269c0/showcase.png"><img src="runs/pr-154/679269c0/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (57 s) | <a href="runs/pr-154/679269c0/terrain.png"><img src="runs/pr-154/679269c0/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (41 s) | <a href="runs/pr-154/679269c0/physics.png"><img src="runs/pr-154/679269c0/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (189 s) | <a href="runs/pr-154/679269c0/cinematic.png"><img src="runs/pr-154/679269c0/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-154/679269c0/sunrise.png"><img src="runs/pr-154/679269c0/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-154/679269c0/noon.png"><img src="runs/pr-154/679269c0/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-154/679269c0/sunset.png"><img src="runs/pr-154/679269c0/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-154/679269c0/editor-time-of-day.png"><img src="runs/pr-154/679269c0/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-154/679269c0/showcase-hdri.png"><img src="runs/pr-154/679269c0/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (32 s) | <a href="runs/pr-154/679269c0/mountain-forest.png"><img src="runs/pr-154/679269c0/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-135 @ `d885d6d0` — 2026-11-28 21:50 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46184352116) · ref `feat/g19-terrain-edits` · commit [`d885d6d0`](https://github.com/tomerab1/quat-3d/commit/d885d6d0d91c76a2b38417c3ad2a49b00e3030a9)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-135/d885d6d0/showcase-editor.png"><img src="runs/pr-135/d885d6d0/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-135/d885d6d0/editor-inspector.png"><img src="runs/pr-135/d885d6d0/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-135/d885d6d0/showcase.png"><img src="runs/pr-135/d885d6d0/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-135/d885d6d0/terrain.png"><img src="runs/pr-135/d885d6d0/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-135/d885d6d0/physics.png"><img src="runs/pr-135/d885d6d0/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (173 s) | <a href="runs/pr-135/d885d6d0/cinematic.png"><img src="runs/pr-135/d885d6d0/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-135/d885d6d0/sunrise.png"><img src="runs/pr-135/d885d6d0/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-135/d885d6d0/noon.png"><img src="runs/pr-135/d885d6d0/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-135/d885d6d0/sunset.png"><img src="runs/pr-135/d885d6d0/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-135/d885d6d0/editor-time-of-day.png"><img src="runs/pr-135/d885d6d0/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-135/d885d6d0/showcase-hdri.png"><img src="runs/pr-135/d885d6d0/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-135/d885d6d0/mountain-forest.png"><img src="runs/pr-135/d885d6d0/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (28 s) | <a href="runs/pr-135/d885d6d0/terrain-edits.png"><img src="runs/pr-135/d885d6d0/terrain-edits.png" width="320" alt="terrain-edits"></a> |

## pr-139 @ `3342de6f` — 2026-11-28 21:34 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46183224048) · ref `feat/hdri-clock` · commit [`3342de6f`](https://github.com/tomerab1/quat-3d/commit/3342de6fc618d2ce6b8b47975871e2892b92c5c1)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-139/3342de6f/showcase-editor.png"><img src="runs/pr-139/3342de6f/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-139/3342de6f/editor-inspector.png"><img src="runs/pr-139/3342de6f/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-139/3342de6f/showcase.png"><img src="runs/pr-139/3342de6f/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-139/3342de6f/terrain.png"><img src="runs/pr-139/3342de6f/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-139/3342de6f/physics.png"><img src="runs/pr-139/3342de6f/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (172 s) | <a href="runs/pr-139/3342de6f/cinematic.png"><img src="runs/pr-139/3342de6f/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-139/3342de6f/sunrise.png"><img src="runs/pr-139/3342de6f/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-139/3342de6f/noon.png"><img src="runs/pr-139/3342de6f/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-139/3342de6f/sunset.png"><img src="runs/pr-139/3342de6f/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-139/3342de6f/editor-time-of-day.png"><img src="runs/pr-139/3342de6f/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (17 s) | <a href="runs/pr-139/3342de6f/showcase-hdri.png"><img src="runs/pr-139/3342de6f/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-139/3342de6f/mountain-forest.png"><img src="runs/pr-139/3342de6f/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-125 @ `ba23db86` — 2026-11-28 21:34 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46183075188) · ref `feat/ci-hardening` · commit [`ba23db86`](https://github.com/tomerab1/quat-3d/commit/ba23db86db2f2c6d5d59776dd6c3371041df8db5)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-125/ba23db86/showcase-editor.png"><img src="runs/pr-125/ba23db86/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-125/ba23db86/editor-inspector.png"><img src="runs/pr-125/ba23db86/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-125/ba23db86/showcase.png"><img src="runs/pr-125/ba23db86/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-125/ba23db86/terrain.png"><img src="runs/pr-125/ba23db86/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (42 s) | <a href="runs/pr-125/ba23db86/physics.png"><img src="runs/pr-125/ba23db86/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (172 s) | <a href="runs/pr-125/ba23db86/cinematic.png"><img src="runs/pr-125/ba23db86/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-125/ba23db86/sunrise.png"><img src="runs/pr-125/ba23db86/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-125/ba23db86/noon.png"><img src="runs/pr-125/ba23db86/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-125/ba23db86/sunset.png"><img src="runs/pr-125/ba23db86/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-125/ba23db86/editor-time-of-day.png"><img src="runs/pr-125/ba23db86/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-125/ba23db86/showcase-hdri.png"><img src="runs/pr-125/ba23db86/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-125/ba23db86/mountain-forest.png"><img src="runs/pr-125/ba23db86/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-129 @ `d087d2f3` — 2026-11-28 21:32 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46183009535) · ref `feat/s9-registration` · commit [`d087d2f3`](https://github.com/tomerab1/quat-3d/commit/d087d2f38a4035e0f507abc16f3ef584d388a125)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-129/d087d2f3/showcase-editor.png"><img src="runs/pr-129/d087d2f3/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-129/d087d2f3/editor-inspector.png"><img src="runs/pr-129/d087d2f3/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-129/d087d2f3/showcase.png"><img src="runs/pr-129/d087d2f3/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-129/d087d2f3/terrain.png"><img src="runs/pr-129/d087d2f3/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-129/d087d2f3/physics.png"><img src="runs/pr-129/d087d2f3/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (170 s) | <a href="runs/pr-129/d087d2f3/cinematic.png"><img src="runs/pr-129/d087d2f3/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-129/d087d2f3/sunrise.png"><img src="runs/pr-129/d087d2f3/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-129/d087d2f3/noon.png"><img src="runs/pr-129/d087d2f3/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-129/d087d2f3/sunset.png"><img src="runs/pr-129/d087d2f3/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-129/d087d2f3/editor-time-of-day.png"><img src="runs/pr-129/d087d2f3/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-129/d087d2f3/showcase-hdri.png"><img src="runs/pr-129/d087d2f3/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-129/d087d2f3/mountain-forest.png"><img src="runs/pr-129/d087d2f3/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-123 @ `1b92be6a` — 2026-11-28 21:30 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46187545264) · ref `feat/device-lost` · commit [`1b92be6a`](https://github.com/tomerab1/quat-3d/commit/1b92be6a3a36a1bb5b6e6b0b8f9bf2b40f83e4a9)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-123/1b92be6a/showcase-editor.png"><img src="runs/pr-123/1b92be6a/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-123/1b92be6a/editor-inspector.png"><img src="runs/pr-123/1b92be6a/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-123/1b92be6a/showcase.png"><img src="runs/pr-123/1b92be6a/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (52 s) | <a href="runs/pr-123/1b92be6a/terrain.png"><img src="runs/pr-123/1b92be6a/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-123/1b92be6a/physics.png"><img src="runs/pr-123/1b92be6a/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (170 s) | <a href="runs/pr-123/1b92be6a/cinematic.png"><img src="runs/pr-123/1b92be6a/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-123/1b92be6a/sunrise.png"><img src="runs/pr-123/1b92be6a/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (12 s) | <a href="runs/pr-123/1b92be6a/noon.png"><img src="runs/pr-123/1b92be6a/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-123/1b92be6a/sunset.png"><img src="runs/pr-123/1b92be6a/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-123/1b92be6a/editor-time-of-day.png"><img src="runs/pr-123/1b92be6a/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (17 s) | <a href="runs/pr-123/1b92be6a/showcase-hdri.png"><img src="runs/pr-123/1b92be6a/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-123/1b92be6a/mountain-forest.png"><img src="runs/pr-123/1b92be6a/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-141 @ `5bdddb08` — 2026-11-28 21:19 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46183350497) · ref `fix/slang-spirv-layout` · commit [`5bdddb08`](https://github.com/tomerab1/quat-3d/commit/5bdddb083450b88494852a63a4ae573157371142)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-141/5bdddb08/showcase-editor.png"><img src="runs/pr-141/5bdddb08/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (7 s) | <a href="runs/pr-141/5bdddb08/editor-inspector.png"><img src="runs/pr-141/5bdddb08/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (10 s) | <a href="runs/pr-141/5bdddb08/showcase.png"><img src="runs/pr-141/5bdddb08/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (44 s) | <a href="runs/pr-141/5bdddb08/terrain.png"><img src="runs/pr-141/5bdddb08/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (32 s) | <a href="runs/pr-141/5bdddb08/physics.png"><img src="runs/pr-141/5bdddb08/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (134 s) | <a href="runs/pr-141/5bdddb08/cinematic.png"><img src="runs/pr-141/5bdddb08/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (11 s) | <a href="runs/pr-141/5bdddb08/sunrise.png"><img src="runs/pr-141/5bdddb08/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (10 s) | <a href="runs/pr-141/5bdddb08/noon.png"><img src="runs/pr-141/5bdddb08/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (10 s) | <a href="runs/pr-141/5bdddb08/sunset.png"><img src="runs/pr-141/5bdddb08/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (7 s) | <a href="runs/pr-141/5bdddb08/editor-time-of-day.png"><img src="runs/pr-141/5bdddb08/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (14 s) | <a href="runs/pr-141/5bdddb08/showcase-hdri.png"><img src="runs/pr-141/5bdddb08/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (24 s) | <a href="runs/pr-141/5bdddb08/mountain-forest.png"><img src="runs/pr-141/5bdddb08/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-134 @ `e3a5ebc3` — 2026-11-28 21:17 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46183440176) · ref `feat/r25-1-seasons` · commit [`e3a5ebc3`](https://github.com/tomerab1/quat-3d/commit/e3a5ebc3dc0c13e64c9d52e472a527822d8d080f)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-134/e3a5ebc3/showcase-editor.png"><img src="runs/pr-134/e3a5ebc3/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-134/e3a5ebc3/editor-inspector.png"><img src="runs/pr-134/e3a5ebc3/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-134/e3a5ebc3/showcase.png"><img src="runs/pr-134/e3a5ebc3/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (52 s) | <a href="runs/pr-134/e3a5ebc3/terrain.png"><img src="runs/pr-134/e3a5ebc3/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-134/e3a5ebc3/physics.png"><img src="runs/pr-134/e3a5ebc3/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (171 s) | <a href="runs/pr-134/e3a5ebc3/cinematic.png"><img src="runs/pr-134/e3a5ebc3/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-134/e3a5ebc3/sunrise.png"><img src="runs/pr-134/e3a5ebc3/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-134/e3a5ebc3/noon.png"><img src="runs/pr-134/e3a5ebc3/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-134/e3a5ebc3/sunset.png"><img src="runs/pr-134/e3a5ebc3/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-134/e3a5ebc3/editor-time-of-day.png"><img src="runs/pr-134/e3a5ebc3/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-134/e3a5ebc3/showcase-hdri.png"><img src="runs/pr-134/e3a5ebc3/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-134/e3a5ebc3/mountain-forest.png"><img src="runs/pr-134/e3a5ebc3/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (early May), overcast after rain, wet ground | ok (25 s) | <a href="runs/pr-134/e3a5ebc3/season-spring.png"><img src="runs/pr-134/e3a5ebc3/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (early August), clear and dry, high sun | ok (22 s) | <a href="runs/pr-134/e3a5ebc3/season-summer.png"><img src="runs/pr-134/e3a5ebc3/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (early November), showers, lower sun | ok (23 s) | <a href="runs/pr-134/e3a5ebc3/season-autumn.png"><img src="runs/pr-134/e3a5ebc3/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (early February), snow showers, snow lying, low sun | ok (24 s) | <a href="runs/pr-134/e3a5ebc3/season-winter.png"><img src="runs/pr-134/e3a5ebc3/season-winter.png" width="320" alt="season-winter"></a> |

## pr-150 @ `a5319347` — 2026-11-28 20:39 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46179390365) · ref `feat/terrain-materials` · commit [`a5319347`](https://github.com/tomerab1/quat-3d/commit/a53193479e4eb61d463dad15daa817522644c5b7)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-150/a5319347/showcase-editor.png"><img src="runs/pr-150/a5319347/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-150/a5319347/editor-inspector.png"><img src="runs/pr-150/a5319347/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-150/a5319347/showcase.png"><img src="runs/pr-150/a5319347/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (190 s) | <a href="runs/pr-150/a5319347/terrain.png"><img src="runs/pr-150/a5319347/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (56 s) | <a href="runs/pr-150/a5319347/physics.png"><img src="runs/pr-150/a5319347/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (233 s) | <a href="runs/pr-150/a5319347/cinematic.png"><img src="runs/pr-150/a5319347/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-150/a5319347/sunrise.png"><img src="runs/pr-150/a5319347/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/pr-150/a5319347/noon.png"><img src="runs/pr-150/a5319347/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/pr-150/a5319347/sunset.png"><img src="runs/pr-150/a5319347/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-150/a5319347/editor-time-of-day.png"><img src="runs/pr-150/a5319347/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (23 s) | <a href="runs/pr-150/a5319347/showcase-hdri.png"><img src="runs/pr-150/a5319347/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (94 s) | <a href="runs/pr-150/a5319347/mountain-forest.png"><img src="runs/pr-150/a5319347/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-materials` — Terrain materials (R26.1): meadow hill, rock ridges, dirt in gullies, GPU grass | ok (135 s) | <a href="runs/pr-150/a5319347/terrain-materials.png"><img src="runs/pr-150/a5319347/terrain-materials.png" width="320" alt="terrain-materials"></a> |
| `terrain-forest` — Fir forest on forest-floor terrain (R26.1 + hashed alpha foliage R26.3) | ok (343 s) | <a href="runs/pr-150/a5319347/terrain-forest.png"><img src="runs/pr-150/a5319347/terrain-forest.png" width="320" alt="terrain-forest"></a> |

## pr-134 @ `b8f8a0db` — 2026-11-28 20:01 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46171962619) · ref `feat/r25-1-seasons` · commit [`b8f8a0db`](https://github.com/tomerab1/quat-3d/commit/b8f8a0db211d8e3f41829da52026ded66ce7268b)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-134/b8f8a0db/showcase-editor.png"><img src="runs/pr-134/b8f8a0db/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-134/b8f8a0db/editor-inspector.png"><img src="runs/pr-134/b8f8a0db/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-134/b8f8a0db/showcase.png"><img src="runs/pr-134/b8f8a0db/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-134/b8f8a0db/terrain.png"><img src="runs/pr-134/b8f8a0db/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-134/b8f8a0db/physics.png"><img src="runs/pr-134/b8f8a0db/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (171 s) | <a href="runs/pr-134/b8f8a0db/cinematic.png"><img src="runs/pr-134/b8f8a0db/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-134/b8f8a0db/sunrise.png"><img src="runs/pr-134/b8f8a0db/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-134/b8f8a0db/noon.png"><img src="runs/pr-134/b8f8a0db/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-134/b8f8a0db/sunset.png"><img src="runs/pr-134/b8f8a0db/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-134/b8f8a0db/editor-time-of-day.png"><img src="runs/pr-134/b8f8a0db/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-134/b8f8a0db/showcase-hdri.png"><img src="runs/pr-134/b8f8a0db/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-134/b8f8a0db/mountain-forest.png"><img src="runs/pr-134/b8f8a0db/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (early May), overcast after rain, wet ground | ok (24 s) | <a href="runs/pr-134/b8f8a0db/season-spring.png"><img src="runs/pr-134/b8f8a0db/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (early August), clear and dry, high sun | ok (23 s) | <a href="runs/pr-134/b8f8a0db/season-summer.png"><img src="runs/pr-134/b8f8a0db/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (early November), showers, lower sun | ok (24 s) | <a href="runs/pr-134/b8f8a0db/season-autumn.png"><img src="runs/pr-134/b8f8a0db/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (early February), snow showers, snow lying, low sun | ok (26 s) | <a href="runs/pr-134/b8f8a0db/season-winter.png"><img src="runs/pr-134/b8f8a0db/season-winter.png" width="320" alt="season-winter"></a> |

## pr-147 @ `274d2a57` — 2026-11-28 20:01 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46173408832) · ref `fix/screenshot-publish-concurrency` · commit [`274d2a57`](https://github.com/tomerab1/quat-3d/commit/274d2a57717eec94376410a9927ab8dcec524d99)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-147/274d2a57/showcase-editor.png"><img src="runs/pr-147/274d2a57/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-147/274d2a57/editor-inspector.png"><img src="runs/pr-147/274d2a57/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-147/274d2a57/showcase.png"><img src="runs/pr-147/274d2a57/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (74 s) | <a href="runs/pr-147/274d2a57/terrain.png"><img src="runs/pr-147/274d2a57/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (52 s) | <a href="runs/pr-147/274d2a57/physics.png"><img src="runs/pr-147/274d2a57/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (243 s) | <a href="runs/pr-147/274d2a57/cinematic.png"><img src="runs/pr-147/274d2a57/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-147/274d2a57/sunrise.png"><img src="runs/pr-147/274d2a57/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-147/274d2a57/noon.png"><img src="runs/pr-147/274d2a57/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/pr-147/274d2a57/sunset.png"><img src="runs/pr-147/274d2a57/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-147/274d2a57/editor-time-of-day.png"><img src="runs/pr-147/274d2a57/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-147/274d2a57/showcase-hdri.png"><img src="runs/pr-147/274d2a57/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (41 s) | <a href="runs/pr-147/274d2a57/mountain-forest.png"><img src="runs/pr-147/274d2a57/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-149 @ `e00292a7` — 2026-11-28 19:52 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46173096139) · ref `fix/hidpi-rendering` · commit [`e00292a7`](https://github.com/tomerab1/quat-3d/commit/e00292a78c4db3df8abf4eb2ab6a65604d51769d)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-149/e00292a7/showcase-editor.png"><img src="runs/pr-149/e00292a7/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (13 s) | <a href="runs/pr-149/e00292a7/editor-inspector.png"><img src="runs/pr-149/e00292a7/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-149/e00292a7/showcase.png"><img src="runs/pr-149/e00292a7/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (76 s) | <a href="runs/pr-149/e00292a7/terrain.png"><img src="runs/pr-149/e00292a7/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (58 s) | <a href="runs/pr-149/e00292a7/physics.png"><img src="runs/pr-149/e00292a7/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (294 s) | <a href="runs/pr-149/e00292a7/cinematic.png"><img src="runs/pr-149/e00292a7/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-149/e00292a7/sunrise.png"><img src="runs/pr-149/e00292a7/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/pr-149/e00292a7/noon.png"><img src="runs/pr-149/e00292a7/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (18 s) | <a href="runs/pr-149/e00292a7/sunset.png"><img src="runs/pr-149/e00292a7/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-149/e00292a7/editor-time-of-day.png"><img src="runs/pr-149/e00292a7/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (25 s) | <a href="runs/pr-149/e00292a7/showcase-hdri.png"><img src="runs/pr-149/e00292a7/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (44 s) | <a href="runs/pr-149/e00292a7/mountain-forest.png"><img src="runs/pr-149/e00292a7/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-133 @ `8252d040` — 2026-11-28 19:29 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46168363510) · ref `feat/a11-mcp-protocol` · commit [`8252d040`](https://github.com/tomerab1/quat-3d/commit/8252d040bb0c09498211f0a355bd41dedc6d1ed0)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-133/8252d040/showcase-editor.png"><img src="runs/pr-133/8252d040/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-133/8252d040/editor-inspector.png"><img src="runs/pr-133/8252d040/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-133/8252d040/showcase.png"><img src="runs/pr-133/8252d040/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-133/8252d040/terrain.png"><img src="runs/pr-133/8252d040/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-133/8252d040/physics.png"><img src="runs/pr-133/8252d040/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (173 s) | <a href="runs/pr-133/8252d040/cinematic.png"><img src="runs/pr-133/8252d040/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-133/8252d040/sunrise.png"><img src="runs/pr-133/8252d040/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-133/8252d040/noon.png"><img src="runs/pr-133/8252d040/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-133/8252d040/sunset.png"><img src="runs/pr-133/8252d040/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-133/8252d040/editor-time-of-day.png"><img src="runs/pr-133/8252d040/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-133/8252d040/showcase-hdri.png"><img src="runs/pr-133/8252d040/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-133/8252d040/mountain-forest.png"><img src="runs/pr-133/8252d040/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-135 @ `e53be733` — 2026-11-28 19:16 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46171133133) · ref `feat/g19-terrain-edits` · commit [`e53be733`](https://github.com/tomerab1/quat-3d/commit/e53be73317f756f5a267f77d0be1de84167c6496)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (13 s) | <a href="runs/pr-135/e53be733/showcase-editor.png"><img src="runs/pr-135/e53be733/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (11 s) | <a href="runs/pr-135/e53be733/editor-inspector.png"><img src="runs/pr-135/e53be733/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (16 s) | <a href="runs/pr-135/e53be733/showcase.png"><img src="runs/pr-135/e53be733/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (64 s) | <a href="runs/pr-135/e53be733/terrain.png"><img src="runs/pr-135/e53be733/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (52 s) | <a href="runs/pr-135/e53be733/physics.png"><img src="runs/pr-135/e53be733/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (204 s) | <a href="runs/pr-135/e53be733/cinematic.png"><img src="runs/pr-135/e53be733/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (15 s) | <a href="runs/pr-135/e53be733/sunrise.png"><img src="runs/pr-135/e53be733/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-135/e53be733/noon.png"><img src="runs/pr-135/e53be733/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (15 s) | <a href="runs/pr-135/e53be733/sunset.png"><img src="runs/pr-135/e53be733/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-135/e53be733/editor-time-of-day.png"><img src="runs/pr-135/e53be733/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (22 s) | <a href="runs/pr-135/e53be733/showcase-hdri.png"><img src="runs/pr-135/e53be733/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (35 s) | <a href="runs/pr-135/e53be733/mountain-forest.png"><img src="runs/pr-135/e53be733/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | ok (34 s) | <a href="runs/pr-135/e53be733/terrain-edits.png"><img src="runs/pr-135/e53be733/terrain-edits.png" width="320" alt="terrain-edits"></a> |

## pr-138 @ `51887585` — 2026-11-28 18:50 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46171360751) · ref `fix/macos-owner-setup` · commit [`51887585`](https://github.com/tomerab1/quat-3d/commit/5188758511ed19003de52817ff79c0eb1194b521)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-138/51887585/showcase-editor.png"><img src="runs/pr-138/51887585/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (12 s) | <a href="runs/pr-138/51887585/editor-inspector.png"><img src="runs/pr-138/51887585/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (17 s) | <a href="runs/pr-138/51887585/showcase.png"><img src="runs/pr-138/51887585/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (67 s) | <a href="runs/pr-138/51887585/terrain.png"><img src="runs/pr-138/51887585/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (57 s) | <a href="runs/pr-138/51887585/physics.png"><img src="runs/pr-138/51887585/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (234 s) | <a href="runs/pr-138/51887585/cinematic.png"><img src="runs/pr-138/51887585/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-138/51887585/sunrise.png"><img src="runs/pr-138/51887585/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (17 s) | <a href="runs/pr-138/51887585/noon.png"><img src="runs/pr-138/51887585/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-138/51887585/sunset.png"><img src="runs/pr-138/51887585/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (11 s) | <a href="runs/pr-138/51887585/editor-time-of-day.png"><img src="runs/pr-138/51887585/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-138/51887585/showcase-hdri.png"><img src="runs/pr-138/51887585/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (38 s) | <a href="runs/pr-138/51887585/mountain-forest.png"><img src="runs/pr-138/51887585/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-147 @ `0d5b712d` — 2026-11-28 18:48 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46172044349) · ref `fix/screenshot-publish-concurrency` · commit [`0d5b712d`](https://github.com/tomerab1/quat-3d/commit/0d5b712ded1fdbda76947012585c6e5d6606bbfd)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-147/0d5b712d/showcase-editor.png"><img src="runs/pr-147/0d5b712d/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (7 s) | <a href="runs/pr-147/0d5b712d/editor-inspector.png"><img src="runs/pr-147/0d5b712d/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-147/0d5b712d/showcase.png"><img src="runs/pr-147/0d5b712d/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (46 s) | <a href="runs/pr-147/0d5b712d/terrain.png"><img src="runs/pr-147/0d5b712d/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (33 s) | <a href="runs/pr-147/0d5b712d/physics.png"><img src="runs/pr-147/0d5b712d/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (138 s) | <a href="runs/pr-147/0d5b712d/cinematic.png"><img src="runs/pr-147/0d5b712d/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (11 s) | <a href="runs/pr-147/0d5b712d/sunrise.png"><img src="runs/pr-147/0d5b712d/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (10 s) | <a href="runs/pr-147/0d5b712d/noon.png"><img src="runs/pr-147/0d5b712d/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (10 s) | <a href="runs/pr-147/0d5b712d/sunset.png"><img src="runs/pr-147/0d5b712d/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (7 s) | <a href="runs/pr-147/0d5b712d/editor-time-of-day.png"><img src="runs/pr-147/0d5b712d/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (14 s) | <a href="runs/pr-147/0d5b712d/showcase-hdri.png"><img src="runs/pr-147/0d5b712d/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (23 s) | <a href="runs/pr-147/0d5b712d/mountain-forest.png"><img src="runs/pr-147/0d5b712d/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-134 @ `86f92358` — 2026-11-28 18:43 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46169329614) · ref `feat/r25-1-seasons` · commit [`86f92358`](https://github.com/tomerab1/quat-3d/commit/86f92358dd9783555083c7425ef4302db52d5b4c)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-134/86f92358/showcase-editor.png"><img src="runs/pr-134/86f92358/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-134/86f92358/editor-inspector.png"><img src="runs/pr-134/86f92358/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-134/86f92358/showcase.png"><img src="runs/pr-134/86f92358/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (56 s) | <a href="runs/pr-134/86f92358/terrain.png"><img src="runs/pr-134/86f92358/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (41 s) | <a href="runs/pr-134/86f92358/physics.png"><img src="runs/pr-134/86f92358/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (188 s) | <a href="runs/pr-134/86f92358/cinematic.png"><img src="runs/pr-134/86f92358/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-134/86f92358/sunrise.png"><img src="runs/pr-134/86f92358/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-134/86f92358/noon.png"><img src="runs/pr-134/86f92358/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-134/86f92358/sunset.png"><img src="runs/pr-134/86f92358/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (10 s) | <a href="runs/pr-134/86f92358/editor-time-of-day.png"><img src="runs/pr-134/86f92358/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-134/86f92358/showcase-hdri.png"><img src="runs/pr-134/86f92358/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (30 s) | <a href="runs/pr-134/86f92358/mountain-forest.png"><img src="runs/pr-134/86f92358/mountain-forest.png" width="320" alt="mountain-forest"></a> |
| `season-spring` — Seasons: mid-spring (early May), overcast after rain, wet ground | ok (28 s) | <a href="runs/pr-134/86f92358/season-spring.png"><img src="runs/pr-134/86f92358/season-spring.png" width="320" alt="season-spring"></a> |
| `season-summer` — Seasons: midsummer (early August), clear and dry, high sun | ok (26 s) | <a href="runs/pr-134/86f92358/season-summer.png"><img src="runs/pr-134/86f92358/season-summer.png" width="320" alt="season-summer"></a> |
| `season-autumn` — Seasons: mid-autumn (early November), showers, lower sun | ok (27 s) | <a href="runs/pr-134/86f92358/season-autumn.png"><img src="runs/pr-134/86f92358/season-autumn.png" width="320" alt="season-autumn"></a> |
| `season-winter` — Seasons: mid-winter (early February), snow showers, snow lying, low sun | ok (28 s) | <a href="runs/pr-134/86f92358/season-winter.png"><img src="runs/pr-134/86f92358/season-winter.png" width="320" alt="season-winter"></a> |

## pr-135 @ `ca6d155a` — 2026-11-28 18:02 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46167378853) · ref `feat/g19-terrain-edits` · commit [`ca6d155a`](https://github.com/tomerab1/quat-3d/commit/ca6d155a2d3771690c119f5eed750a982ee00e30)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-135/ca6d155a/showcase-editor.png"><img src="runs/pr-135/ca6d155a/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-135/ca6d155a/editor-inspector.png"><img src="runs/pr-135/ca6d155a/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-135/ca6d155a/showcase.png"><img src="runs/pr-135/ca6d155a/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-135/ca6d155a/terrain.png"><img src="runs/pr-135/ca6d155a/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-135/ca6d155a/physics.png"><img src="runs/pr-135/ca6d155a/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (173 s) | <a href="runs/pr-135/ca6d155a/cinematic.png"><img src="runs/pr-135/ca6d155a/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-135/ca6d155a/sunrise.png"><img src="runs/pr-135/ca6d155a/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-135/ca6d155a/noon.png"><img src="runs/pr-135/ca6d155a/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-135/ca6d155a/sunset.png"><img src="runs/pr-135/ca6d155a/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-135/ca6d155a/editor-time-of-day.png"><img src="runs/pr-135/ca6d155a/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-135/ca6d155a/showcase-hdri.png"><img src="runs/pr-135/ca6d155a/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-135/ca6d155a/mountain-forest.png"><img src="runs/pr-135/ca6d155a/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-125 @ `2ad6aad1` — 2026-11-28 17:40 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46167144484) · ref `feat/ci-hardening` · commit [`2ad6aad1`](https://github.com/tomerab1/quat-3d/commit/2ad6aad12cbfee18f6cddbfe52ffa42837f94022)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-125/2ad6aad1/showcase-editor.png"><img src="runs/pr-125/2ad6aad1/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-125/2ad6aad1/editor-inspector.png"><img src="runs/pr-125/2ad6aad1/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-125/2ad6aad1/showcase.png"><img src="runs/pr-125/2ad6aad1/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-125/2ad6aad1/terrain.png"><img src="runs/pr-125/2ad6aad1/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (42 s) | <a href="runs/pr-125/2ad6aad1/physics.png"><img src="runs/pr-125/2ad6aad1/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (172 s) | <a href="runs/pr-125/2ad6aad1/cinematic.png"><img src="runs/pr-125/2ad6aad1/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-125/2ad6aad1/sunrise.png"><img src="runs/pr-125/2ad6aad1/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-125/2ad6aad1/noon.png"><img src="runs/pr-125/2ad6aad1/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-125/2ad6aad1/sunset.png"><img src="runs/pr-125/2ad6aad1/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-125/2ad6aad1/editor-time-of-day.png"><img src="runs/pr-125/2ad6aad1/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-125/2ad6aad1/showcase-hdri.png"><img src="runs/pr-125/2ad6aad1/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (27 s) | <a href="runs/pr-125/2ad6aad1/mountain-forest.png"><img src="runs/pr-125/2ad6aad1/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-129 @ `8b750c56` — 2026-11-28 17:21 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46166134020) · ref `feat/s9-registration` · commit [`8b750c56`](https://github.com/tomerab1/quat-3d/commit/8b750c564b978d85a44309bf139f2b5982fedd07)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-129/8b750c56/showcase-editor.png"><img src="runs/pr-129/8b750c56/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-129/8b750c56/editor-inspector.png"><img src="runs/pr-129/8b750c56/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-129/8b750c56/showcase.png"><img src="runs/pr-129/8b750c56/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-129/8b750c56/terrain.png"><img src="runs/pr-129/8b750c56/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-129/8b750c56/physics.png"><img src="runs/pr-129/8b750c56/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (172 s) | <a href="runs/pr-129/8b750c56/cinematic.png"><img src="runs/pr-129/8b750c56/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-129/8b750c56/sunrise.png"><img src="runs/pr-129/8b750c56/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-129/8b750c56/noon.png"><img src="runs/pr-129/8b750c56/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-129/8b750c56/sunset.png"><img src="runs/pr-129/8b750c56/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-129/8b750c56/editor-time-of-day.png"><img src="runs/pr-129/8b750c56/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-129/8b750c56/showcase-hdri.png"><img src="runs/pr-129/8b750c56/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-129/8b750c56/mountain-forest.png"><img src="runs/pr-129/8b750c56/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-96 @ `8ef8db8e` — 2026-11-28 17:15 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46165492773) · ref `feat/release-notes` · commit [`8ef8db8e`](https://github.com/tomerab1/quat-3d/commit/8ef8db8ed8aa436fed76bff96a1118a671b6651b)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-96/8ef8db8e/showcase-editor.png"><img src="runs/pr-96/8ef8db8e/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-96/8ef8db8e/editor-inspector.png"><img src="runs/pr-96/8ef8db8e/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-96/8ef8db8e/showcase.png"><img src="runs/pr-96/8ef8db8e/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-96/8ef8db8e/terrain.png"><img src="runs/pr-96/8ef8db8e/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-96/8ef8db8e/physics.png"><img src="runs/pr-96/8ef8db8e/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (173 s) | <a href="runs/pr-96/8ef8db8e/cinematic.png"><img src="runs/pr-96/8ef8db8e/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-96/8ef8db8e/sunrise.png"><img src="runs/pr-96/8ef8db8e/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-96/8ef8db8e/noon.png"><img src="runs/pr-96/8ef8db8e/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-96/8ef8db8e/sunset.png"><img src="runs/pr-96/8ef8db8e/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-96/8ef8db8e/editor-time-of-day.png"><img src="runs/pr-96/8ef8db8e/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-96/8ef8db8e/showcase-hdri.png"><img src="runs/pr-96/8ef8db8e/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-96/8ef8db8e/mountain-forest.png"><img src="runs/pr-96/8ef8db8e/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-131 @ `7186ff8a` — 2026-11-28 16:46 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46164461077) · ref `feat/g18-splines` · commit [`7186ff8a`](https://github.com/tomerab1/quat-3d/commit/7186ff8afec50f49c86b937afb400add2753d056)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-131/7186ff8a/showcase-editor.png"><img src="runs/pr-131/7186ff8a/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-131/7186ff8a/editor-inspector.png"><img src="runs/pr-131/7186ff8a/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-131/7186ff8a/showcase.png"><img src="runs/pr-131/7186ff8a/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (51 s) | <a href="runs/pr-131/7186ff8a/terrain.png"><img src="runs/pr-131/7186ff8a/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-131/7186ff8a/physics.png"><img src="runs/pr-131/7186ff8a/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (172 s) | <a href="runs/pr-131/7186ff8a/cinematic.png"><img src="runs/pr-131/7186ff8a/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-131/7186ff8a/sunrise.png"><img src="runs/pr-131/7186ff8a/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-131/7186ff8a/noon.png"><img src="runs/pr-131/7186ff8a/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-131/7186ff8a/sunset.png"><img src="runs/pr-131/7186ff8a/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-131/7186ff8a/editor-time-of-day.png"><img src="runs/pr-131/7186ff8a/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-131/7186ff8a/showcase-hdri.png"><img src="runs/pr-131/7186ff8a/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-131/7186ff8a/mountain-forest.png"><img src="runs/pr-131/7186ff8a/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-129 @ `2dea72d5` — 2026-11-28 16:43 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46163630339) · ref `feat/s9-registration` · commit [`2dea72d5`](https://github.com/tomerab1/quat-3d/commit/2dea72d5a788fbf6546bc88778acb121bfc6cff0)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-129/2dea72d5/showcase-editor.png"><img src="runs/pr-129/2dea72d5/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-129/2dea72d5/editor-inspector.png"><img src="runs/pr-129/2dea72d5/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-129/2dea72d5/showcase.png"><img src="runs/pr-129/2dea72d5/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (56 s) | <a href="runs/pr-129/2dea72d5/terrain.png"><img src="runs/pr-129/2dea72d5/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (40 s) | <a href="runs/pr-129/2dea72d5/physics.png"><img src="runs/pr-129/2dea72d5/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (189 s) | <a href="runs/pr-129/2dea72d5/cinematic.png"><img src="runs/pr-129/2dea72d5/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-129/2dea72d5/sunrise.png"><img src="runs/pr-129/2dea72d5/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-129/2dea72d5/noon.png"><img src="runs/pr-129/2dea72d5/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-129/2dea72d5/sunset.png"><img src="runs/pr-129/2dea72d5/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-129/2dea72d5/editor-time-of-day.png"><img src="runs/pr-129/2dea72d5/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-129/2dea72d5/showcase-hdri.png"><img src="runs/pr-129/2dea72d5/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (31 s) | <a href="runs/pr-129/2dea72d5/mountain-forest.png"><img src="runs/pr-129/2dea72d5/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-127 @ `8eb19742` — 2026-11-28 16:33 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46163135748) · ref `feat/r22-2-night-sky` · commit [`8eb19742`](https://github.com/tomerab1/quat-3d/commit/8eb19742b29a48969671d6ba502e6087ec1141bf)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-127/8eb19742/showcase-editor.png"><img src="runs/pr-127/8eb19742/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-127/8eb19742/editor-inspector.png"><img src="runs/pr-127/8eb19742/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-127/8eb19742/showcase.png"><img src="runs/pr-127/8eb19742/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (52 s) | <a href="runs/pr-127/8eb19742/terrain.png"><img src="runs/pr-127/8eb19742/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-127/8eb19742/physics.png"><img src="runs/pr-127/8eb19742/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (171 s) | <a href="runs/pr-127/8eb19742/cinematic.png"><img src="runs/pr-127/8eb19742/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-127/8eb19742/sunrise.png"><img src="runs/pr-127/8eb19742/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-127/8eb19742/noon.png"><img src="runs/pr-127/8eb19742/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-127/8eb19742/sunset.png"><img src="runs/pr-127/8eb19742/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-127/8eb19742/editor-time-of-day.png"><img src="runs/pr-127/8eb19742/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (17 s) | <a href="runs/pr-127/8eb19742/showcase-hdri.png"><img src="runs/pr-127/8eb19742/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-127/8eb19742/mountain-forest.png"><img src="runs/pr-127/8eb19742/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-123 @ `32efef08` — 2026-11-28 16:22 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46160150250) · ref `feat/device-lost` · commit [`32efef08`](https://github.com/tomerab1/quat-3d/commit/32efef089aacd8656dff18d324e332fdb406677e)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-123/32efef08/showcase-editor.png"><img src="runs/pr-123/32efef08/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-123/32efef08/editor-inspector.png"><img src="runs/pr-123/32efef08/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-123/32efef08/showcase.png"><img src="runs/pr-123/32efef08/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (52 s) | <a href="runs/pr-123/32efef08/terrain.png"><img src="runs/pr-123/32efef08/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-123/32efef08/physics.png"><img src="runs/pr-123/32efef08/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (172 s) | <a href="runs/pr-123/32efef08/cinematic.png"><img src="runs/pr-123/32efef08/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-123/32efef08/sunrise.png"><img src="runs/pr-123/32efef08/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-123/32efef08/noon.png"><img src="runs/pr-123/32efef08/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-123/32efef08/sunset.png"><img src="runs/pr-123/32efef08/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-123/32efef08/editor-time-of-day.png"><img src="runs/pr-123/32efef08/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-123/32efef08/showcase-hdri.png"><img src="runs/pr-123/32efef08/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-123/32efef08/mountain-forest.png"><img src="runs/pr-123/32efef08/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-125 @ `869656e9` — 2026-11-28 16:10 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46161407874) · ref `feat/ci-hardening` · commit [`869656e9`](https://github.com/tomerab1/quat-3d/commit/869656e9443f7959a90d128920ee2277885d23ea)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-125/869656e9/showcase-editor.png"><img src="runs/pr-125/869656e9/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-125/869656e9/editor-inspector.png"><img src="runs/pr-125/869656e9/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-125/869656e9/showcase.png"><img src="runs/pr-125/869656e9/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-125/869656e9/terrain.png"><img src="runs/pr-125/869656e9/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-125/869656e9/physics.png"><img src="runs/pr-125/869656e9/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (172 s) | <a href="runs/pr-125/869656e9/cinematic.png"><img src="runs/pr-125/869656e9/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-125/869656e9/sunrise.png"><img src="runs/pr-125/869656e9/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-125/869656e9/noon.png"><img src="runs/pr-125/869656e9/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-125/869656e9/sunset.png"><img src="runs/pr-125/869656e9/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-125/869656e9/editor-time-of-day.png"><img src="runs/pr-125/869656e9/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-125/869656e9/showcase-hdri.png"><img src="runs/pr-125/869656e9/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-125/869656e9/mountain-forest.png"><img src="runs/pr-125/869656e9/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-114 @ `5e2b079e` — 2026-11-28 16:02 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46159891756) · ref `feat/p8-sdk` · commit [`5e2b079e`](https://github.com/tomerab1/quat-3d/commit/5e2b079e68e698ae718adcf2420087ea6c6be7a1)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-114/5e2b079e/showcase-editor.png"><img src="runs/pr-114/5e2b079e/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-114/5e2b079e/editor-inspector.png"><img src="runs/pr-114/5e2b079e/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-114/5e2b079e/showcase.png"><img src="runs/pr-114/5e2b079e/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (57 s) | <a href="runs/pr-114/5e2b079e/terrain.png"><img src="runs/pr-114/5e2b079e/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (42 s) | <a href="runs/pr-114/5e2b079e/physics.png"><img src="runs/pr-114/5e2b079e/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (190 s) | <a href="runs/pr-114/5e2b079e/cinematic.png"><img src="runs/pr-114/5e2b079e/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-114/5e2b079e/sunrise.png"><img src="runs/pr-114/5e2b079e/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-114/5e2b079e/noon.png"><img src="runs/pr-114/5e2b079e/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-114/5e2b079e/sunset.png"><img src="runs/pr-114/5e2b079e/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-114/5e2b079e/editor-time-of-day.png"><img src="runs/pr-114/5e2b079e/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-114/5e2b079e/showcase-hdri.png"><img src="runs/pr-114/5e2b079e/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (31 s) | <a href="runs/pr-114/5e2b079e/mountain-forest.png"><img src="runs/pr-114/5e2b079e/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-96 @ `1f785b4f` — 2026-11-28 15:45 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46157587730) · ref `feat/release-notes` · commit [`1f785b4f`](https://github.com/tomerab1/quat-3d/commit/1f785b4f09de3008e6034291b0c637205ef6405d)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-96/1f785b4f/showcase-editor.png"><img src="runs/pr-96/1f785b4f/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-96/1f785b4f/editor-inspector.png"><img src="runs/pr-96/1f785b4f/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-96/1f785b4f/showcase.png"><img src="runs/pr-96/1f785b4f/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-96/1f785b4f/terrain.png"><img src="runs/pr-96/1f785b4f/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-96/1f785b4f/physics.png"><img src="runs/pr-96/1f785b4f/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (171 s) | <a href="runs/pr-96/1f785b4f/cinematic.png"><img src="runs/pr-96/1f785b4f/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-96/1f785b4f/sunrise.png"><img src="runs/pr-96/1f785b4f/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-96/1f785b4f/noon.png"><img src="runs/pr-96/1f785b4f/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-96/1f785b4f/sunset.png"><img src="runs/pr-96/1f785b4f/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-96/1f785b4f/editor-time-of-day.png"><img src="runs/pr-96/1f785b4f/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-96/1f785b4f/showcase-hdri.png"><img src="runs/pr-96/1f785b4f/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-96/1f785b4f/mountain-forest.png"><img src="runs/pr-96/1f785b4f/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-114 @ `3d6c71c4` — 2026-11-28 15:25 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46157113886) · ref `feat/p8-sdk` · commit [`3d6c71c4`](https://github.com/tomerab1/quat-3d/commit/3d6c71c4188bd2132f1e81ca88eab75ae6dce82d)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-114/3d6c71c4/showcase-editor.png"><img src="runs/pr-114/3d6c71c4/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-114/3d6c71c4/editor-inspector.png"><img src="runs/pr-114/3d6c71c4/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-114/3d6c71c4/showcase.png"><img src="runs/pr-114/3d6c71c4/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (56 s) | <a href="runs/pr-114/3d6c71c4/terrain.png"><img src="runs/pr-114/3d6c71c4/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (40 s) | <a href="runs/pr-114/3d6c71c4/physics.png"><img src="runs/pr-114/3d6c71c4/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (189 s) | <a href="runs/pr-114/3d6c71c4/cinematic.png"><img src="runs/pr-114/3d6c71c4/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (14 s) | <a href="runs/pr-114/3d6c71c4/sunrise.png"><img src="runs/pr-114/3d6c71c4/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-114/3d6c71c4/noon.png"><img src="runs/pr-114/3d6c71c4/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (14 s) | <a href="runs/pr-114/3d6c71c4/sunset.png"><img src="runs/pr-114/3d6c71c4/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-114/3d6c71c4/editor-time-of-day.png"><img src="runs/pr-114/3d6c71c4/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-114/3d6c71c4/showcase-hdri.png"><img src="runs/pr-114/3d6c71c4/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (31 s) | <a href="runs/pr-114/3d6c71c4/mountain-forest.png"><img src="runs/pr-114/3d6c71c4/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-96 @ `8e41ab7d` — 2026-11-28 15:19 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46156885568) · ref `feat/release-notes` · commit [`8e41ab7d`](https://github.com/tomerab1/quat-3d/commit/8e41ab7da181f5170d49643b7eff5c490688a260)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-96/8e41ab7d/showcase-editor.png"><img src="runs/pr-96/8e41ab7d/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-96/8e41ab7d/editor-inspector.png"><img src="runs/pr-96/8e41ab7d/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-96/8e41ab7d/showcase.png"><img src="runs/pr-96/8e41ab7d/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-96/8e41ab7d/terrain.png"><img src="runs/pr-96/8e41ab7d/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-96/8e41ab7d/physics.png"><img src="runs/pr-96/8e41ab7d/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (171 s) | <a href="runs/pr-96/8e41ab7d/cinematic.png"><img src="runs/pr-96/8e41ab7d/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-96/8e41ab7d/sunrise.png"><img src="runs/pr-96/8e41ab7d/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-96/8e41ab7d/noon.png"><img src="runs/pr-96/8e41ab7d/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-96/8e41ab7d/sunset.png"><img src="runs/pr-96/8e41ab7d/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-96/8e41ab7d/editor-time-of-day.png"><img src="runs/pr-96/8e41ab7d/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-96/8e41ab7d/showcase-hdri.png"><img src="runs/pr-96/8e41ab7d/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-96/8e41ab7d/mountain-forest.png"><img src="runs/pr-96/8e41ab7d/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-111 @ `be3ad113` — 2026-11-28 15:14 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46156493777) · ref `feat/g5-g15-input-camera` · commit [`be3ad113`](https://github.com/tomerab1/quat-3d/commit/be3ad113fe5fa2a397a1cf35e24b6bfa54d13dd4)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-111/be3ad113/showcase-editor.png"><img src="runs/pr-111/be3ad113/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-111/be3ad113/editor-inspector.png"><img src="runs/pr-111/be3ad113/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-111/be3ad113/showcase.png"><img src="runs/pr-111/be3ad113/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (54 s) | <a href="runs/pr-111/be3ad113/terrain.png"><img src="runs/pr-111/be3ad113/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-111/be3ad113/physics.png"><img src="runs/pr-111/be3ad113/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (172 s) | <a href="runs/pr-111/be3ad113/cinematic.png"><img src="runs/pr-111/be3ad113/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-111/be3ad113/sunrise.png"><img src="runs/pr-111/be3ad113/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (14 s) | <a href="runs/pr-111/be3ad113/noon.png"><img src="runs/pr-111/be3ad113/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (13 s) | <a href="runs/pr-111/be3ad113/sunset.png"><img src="runs/pr-111/be3ad113/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (9 s) | <a href="runs/pr-111/be3ad113/editor-time-of-day.png"><img src="runs/pr-111/be3ad113/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-111/be3ad113/showcase-hdri.png"><img src="runs/pr-111/be3ad113/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (29 s) | <a href="runs/pr-111/be3ad113/mountain-forest.png"><img src="runs/pr-111/be3ad113/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-120 @ `2005e469` — 2026-11-28 14:12 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46149876804) · ref `claude/nifty-hopper-nb68qe` · commit [`2005e469`](https://github.com/tomerab1/quat-3d/commit/2005e46910313042dd85829705d996c4bfc6ecb3)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (14 s) | <a href="runs/pr-120/2005e469/showcase-editor.png"><img src="runs/pr-120/2005e469/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (13 s) | <a href="runs/pr-120/2005e469/editor-inspector.png"><img src="runs/pr-120/2005e469/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (18 s) | <a href="runs/pr-120/2005e469/showcase.png"><img src="runs/pr-120/2005e469/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (72 s) | <a href="runs/pr-120/2005e469/terrain.png"><img src="runs/pr-120/2005e469/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (51 s) | <a href="runs/pr-120/2005e469/physics.png"><img src="runs/pr-120/2005e469/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (249 s) | <a href="runs/pr-120/2005e469/cinematic.png"><img src="runs/pr-120/2005e469/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (18 s) | <a href="runs/pr-120/2005e469/sunrise.png"><img src="runs/pr-120/2005e469/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (18 s) | <a href="runs/pr-120/2005e469/noon.png"><img src="runs/pr-120/2005e469/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (17 s) | <a href="runs/pr-120/2005e469/sunset.png"><img src="runs/pr-120/2005e469/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (12 s) | <a href="runs/pr-120/2005e469/editor-time-of-day.png"><img src="runs/pr-120/2005e469/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (24 s) | <a href="runs/pr-120/2005e469/showcase-hdri.png"><img src="runs/pr-120/2005e469/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (39 s) | <a href="runs/pr-120/2005e469/mountain-forest.png"><img src="runs/pr-120/2005e469/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-120 @ `e52ee66c` — 2026-11-28 13:24 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46147072580) · ref `claude/nifty-hopper-nb68qe` · commit [`e52ee66c`](https://github.com/tomerab1/quat-3d/commit/e52ee66c99157ccf7f847bb5072de662c0d6d889)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-120/e52ee66c/showcase-editor.png"><img src="runs/pr-120/e52ee66c/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-120/e52ee66c/editor-inspector.png"><img src="runs/pr-120/e52ee66c/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-120/e52ee66c/showcase.png"><img src="runs/pr-120/e52ee66c/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (52 s) | <a href="runs/pr-120/e52ee66c/terrain.png"><img src="runs/pr-120/e52ee66c/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (42 s) | <a href="runs/pr-120/e52ee66c/physics.png"><img src="runs/pr-120/e52ee66c/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (171 s) | <a href="runs/pr-120/e52ee66c/cinematic.png"><img src="runs/pr-120/e52ee66c/cinematic.png" width="320" alt="cinematic"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (13 s) | <a href="runs/pr-120/e52ee66c/sunrise.png"><img src="runs/pr-120/e52ee66c/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (13 s) | <a href="runs/pr-120/e52ee66c/noon.png"><img src="runs/pr-120/e52ee66c/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (12 s) | <a href="runs/pr-120/e52ee66c/sunset.png"><img src="runs/pr-120/e52ee66c/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (8 s) | <a href="runs/pr-120/e52ee66c/editor-time-of-day.png"><img src="runs/pr-120/e52ee66c/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (17 s) | <a href="runs/pr-120/e52ee66c/showcase-hdri.png"><img src="runs/pr-120/e52ee66c/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (28 s) | <a href="runs/pr-120/e52ee66c/mountain-forest.png"><img src="runs/pr-120/e52ee66c/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-114 @ `14d53c8e` — 2026-11-28 13:22 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46146767234) · ref `feat/p8-sdk` · commit [`14d53c8e`](https://github.com/tomerab1/quat-3d/commit/14d53c8e18a44b1e49cc3dd3adc5883c82e5aae5)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-114/14d53c8e/showcase-editor.png"><img src="runs/pr-114/14d53c8e/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (7 s) | <a href="runs/pr-114/14d53c8e/editor-inspector.png"><img src="runs/pr-114/14d53c8e/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (12 s) | <a href="runs/pr-114/14d53c8e/showcase.png"><img src="runs/pr-114/14d53c8e/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (46 s) | <a href="runs/pr-114/14d53c8e/terrain.png"><img src="runs/pr-114/14d53c8e/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (38 s) | <a href="runs/pr-114/14d53c8e/physics.png"><img src="runs/pr-114/14d53c8e/physics.png" width="320" alt="physics"></a> |

## pr-114 @ `5e2e2be6` — 2026-11-28 12:55 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46145465059) · ref `feat/p8-sdk` · commit [`5e2e2be6`](https://github.com/tomerab1/quat-3d/commit/5e2e2be6c0b0b0890b15ff0cde685ba3de17a6b1)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-114/5e2e2be6/showcase-editor.png"><img src="runs/pr-114/5e2e2be6/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/pr-114/5e2e2be6/editor-inspector.png"><img src="runs/pr-114/5e2e2be6/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-114/5e2e2be6/showcase.png"><img src="runs/pr-114/5e2e2be6/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (48 s) | <a href="runs/pr-114/5e2e2be6/terrain.png"><img src="runs/pr-114/5e2e2be6/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (39 s) | <a href="runs/pr-114/5e2e2be6/physics.png"><img src="runs/pr-114/5e2e2be6/physics.png" width="320" alt="physics"></a> |

## pr-111 @ `43bf1eb3` — 2026-11-28 12:05 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46140896782) · ref `feat/g5-g15-input-camera` · commit [`43bf1eb3`](https://github.com/tomerab1/quat-3d/commit/43bf1eb3eaf91c943e7b335933df0e0c4d9bf223)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-111/43bf1eb3/showcase-editor.png"><img src="runs/pr-111/43bf1eb3/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/pr-111/43bf1eb3/editor-inspector.png"><img src="runs/pr-111/43bf1eb3/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-111/43bf1eb3/showcase.png"><img src="runs/pr-111/43bf1eb3/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (49 s) | <a href="runs/pr-111/43bf1eb3/terrain.png"><img src="runs/pr-111/43bf1eb3/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (35 s) | <a href="runs/pr-111/43bf1eb3/physics.png"><img src="runs/pr-111/43bf1eb3/physics.png" width="320" alt="physics"></a> |

## pr-114 @ `e024894b` — 2026-11-28 12:02 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46140117184) · ref `feat/p8-sdk` · commit [`e024894b`](https://github.com/tomerab1/quat-3d/commit/e024894bd807a9fdb7d15dd08c9115f3e59f63e0)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-114/e024894b/showcase-editor.png"><img src="runs/pr-114/e024894b/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/pr-114/e024894b/editor-inspector.png"><img src="runs/pr-114/e024894b/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-114/e024894b/showcase.png"><img src="runs/pr-114/e024894b/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (48 s) | <a href="runs/pr-114/e024894b/terrain.png"><img src="runs/pr-114/e024894b/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (39 s) | <a href="runs/pr-114/e024894b/physics.png"><img src="runs/pr-114/e024894b/physics.png" width="320" alt="physics"></a> |

## pr-91 @ `1272744d` — 2026-11-28 11:41 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46136611836) · ref `feat/showcase-cinematic` · commit [`1272744d`](https://github.com/tomerab1/quat-3d/commit/1272744d855fb25491c0b30535341a4041b3b408)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-91/1272744d/showcase-editor.png"><img src="runs/pr-91/1272744d/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (7 s) | <a href="runs/pr-91/1272744d/editor-inspector.png"><img src="runs/pr-91/1272744d/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-91/1272744d/showcase.png"><img src="runs/pr-91/1272744d/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (47 s) | <a href="runs/pr-91/1272744d/terrain.png"><img src="runs/pr-91/1272744d/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (38 s) | <a href="runs/pr-91/1272744d/physics.png"><img src="runs/pr-91/1272744d/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (183 s) | <a href="runs/pr-91/1272744d/cinematic.png"><img src="runs/pr-91/1272744d/cinematic.png" width="320" alt="cinematic"></a> |

## pr-114 @ `d6d7f669` — 2026-11-28 11:14 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46136915635) · ref `feat/p8-sdk` · commit [`d6d7f669`](https://github.com/tomerab1/quat-3d/commit/d6d7f669e1dbed9dd52ac6667993de82b1fa8629)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-114/d6d7f669/showcase-editor.png"><img src="runs/pr-114/d6d7f669/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/pr-114/d6d7f669/editor-inspector.png"><img src="runs/pr-114/d6d7f669/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-114/d6d7f669/showcase.png"><img src="runs/pr-114/d6d7f669/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (45 s) | <a href="runs/pr-114/d6d7f669/terrain.png"><img src="runs/pr-114/d6d7f669/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (35 s) | <a href="runs/pr-114/d6d7f669/physics.png"><img src="runs/pr-114/d6d7f669/physics.png" width="320" alt="physics"></a> |

## pr-108 @ `c4eabfe8` — 2026-11-28 10:51 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46133575015) · ref `feat/a12-followups` · commit [`c4eabfe8`](https://github.com/tomerab1/quat-3d/commit/c4eabfe8aeac67421bb32bf9aca17a5f623f729b)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (7 s) | <a href="runs/pr-108/c4eabfe8/showcase-editor.png"><img src="runs/pr-108/c4eabfe8/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (6 s) | <a href="runs/pr-108/c4eabfe8/editor-inspector.png"><img src="runs/pr-108/c4eabfe8/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (9 s) | <a href="runs/pr-108/c4eabfe8/showcase.png"><img src="runs/pr-108/c4eabfe8/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (39 s) | <a href="runs/pr-108/c4eabfe8/terrain.png"><img src="runs/pr-108/c4eabfe8/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (27 s) | <a href="runs/pr-108/c4eabfe8/physics.png"><img src="runs/pr-108/c4eabfe8/physics.png" width="320" alt="physics"></a> |

## pr-96 @ `f8adfd9c` — 2026-11-28 10:37 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46133475814) · ref `feat/release-notes` · commit [`f8adfd9c`](https://github.com/tomerab1/quat-3d/commit/f8adfd9c2128e9d7c35c9acebda59510abb438e0)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-96/f8adfd9c/showcase-editor.png"><img src="runs/pr-96/f8adfd9c/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/pr-96/f8adfd9c/editor-inspector.png"><img src="runs/pr-96/f8adfd9c/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-96/f8adfd9c/showcase.png"><img src="runs/pr-96/f8adfd9c/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (47 s) | <a href="runs/pr-96/f8adfd9c/terrain.png"><img src="runs/pr-96/f8adfd9c/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (38 s) | <a href="runs/pr-96/f8adfd9c/physics.png"><img src="runs/pr-96/f8adfd9c/physics.png" width="320" alt="physics"></a> |

## pr-106 @ `d0f1bb97` — 2026-11-28 10:35 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46132405794) · ref `feat/macos-pipeline-diag` · commit [`d0f1bb97`](https://github.com/tomerab1/quat-3d/commit/d0f1bb9727c536497eec4635b6ad86912d817e1d)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-106/d0f1bb97/showcase-editor.png"><img src="runs/pr-106/d0f1bb97/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/pr-106/d0f1bb97/editor-inspector.png"><img src="runs/pr-106/d0f1bb97/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-106/d0f1bb97/showcase.png"><img src="runs/pr-106/d0f1bb97/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (46 s) | <a href="runs/pr-106/d0f1bb97/terrain.png"><img src="runs/pr-106/d0f1bb97/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (38 s) | <a href="runs/pr-106/d0f1bb97/physics.png"><img src="runs/pr-106/d0f1bb97/physics.png" width="320" alt="physics"></a> |

## pr-80 @ `ccb327a7` — 2026-11-28 10:29 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46131792695) · ref `feat/r-lighting-realism` · commit [`ccb327a7`](https://github.com/tomerab1/quat-3d/commit/ccb327a71bfeda2005300e3825c5f64b8d3d463d)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-80/ccb327a7/showcase-editor.png"><img src="runs/pr-80/ccb327a7/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-80/ccb327a7/editor-inspector.png"><img src="runs/pr-80/ccb327a7/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-80/ccb327a7/showcase.png"><img src="runs/pr-80/ccb327a7/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-80/ccb327a7/terrain.png"><img src="runs/pr-80/ccb327a7/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (41 s) | <a href="runs/pr-80/ccb327a7/physics.png"><img src="runs/pr-80/ccb327a7/physics.png" width="320" alt="physics"></a> |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | ok (18 s) | <a href="runs/pr-80/ccb327a7/showcase-hdri.png"><img src="runs/pr-80/ccb327a7/showcase-hdri.png" width="320" alt="showcase-hdri"></a> |

## pr-49 @ `6d7574c5` — 2026-11-28 10:07 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46131844268) · ref `feat/mountain-scene` · commit [`6d7574c5`](https://github.com/tomerab1/quat-3d/commit/6d7574c578fd418a3f7186bb985c72efc9e112da)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-49/6d7574c5/showcase-editor.png"><img src="runs/pr-49/6d7574c5/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/pr-49/6d7574c5/editor-inspector.png"><img src="runs/pr-49/6d7574c5/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (12 s) | <a href="runs/pr-49/6d7574c5/showcase.png"><img src="runs/pr-49/6d7574c5/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (47 s) | <a href="runs/pr-49/6d7574c5/terrain.png"><img src="runs/pr-49/6d7574c5/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (39 s) | <a href="runs/pr-49/6d7574c5/physics.png"><img src="runs/pr-49/6d7574c5/physics.png" width="320" alt="physics"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (25 s) | <a href="runs/pr-49/6d7574c5/mountain-forest.png"><img src="runs/pr-49/6d7574c5/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-83 @ `db7df590` — 2026-11-28 09:55 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46131425120) · ref `feat/a12-skills` · commit [`db7df590`](https://github.com/tomerab1/quat-3d/commit/db7df5904b046a4e2316b2e2c5409dcc8e722b62)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-83/db7df590/showcase-editor.png"><img src="runs/pr-83/db7df590/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/pr-83/db7df590/editor-inspector.png"><img src="runs/pr-83/db7df590/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-83/db7df590/showcase.png"><img src="runs/pr-83/db7df590/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (47 s) | <a href="runs/pr-83/db7df590/terrain.png"><img src="runs/pr-83/db7df590/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (39 s) | <a href="runs/pr-83/db7df590/physics.png"><img src="runs/pr-83/db7df590/physics.png" width="320" alt="physics"></a> |

## pr-49 @ `d9aab888` — 2026-11-28 09:39 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46130256466) · ref `feat/mountain-scene` · commit [`d9aab888`](https://github.com/tomerab1/quat-3d/commit/d9aab88832ad377ece1c1f368826a16e0b0e6c11)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-49/d9aab888/showcase-editor.png"><img src="runs/pr-49/d9aab888/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (7 s) | <a href="runs/pr-49/d9aab888/editor-inspector.png"><img src="runs/pr-49/d9aab888/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-49/d9aab888/showcase.png"><img src="runs/pr-49/d9aab888/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (46 s) | <a href="runs/pr-49/d9aab888/terrain.png"><img src="runs/pr-49/d9aab888/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (38 s) | <a href="runs/pr-49/d9aab888/physics.png"><img src="runs/pr-49/d9aab888/physics.png" width="320" alt="physics"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (25 s) | <a href="runs/pr-49/d9aab888/mountain-forest.png"><img src="runs/pr-49/d9aab888/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-82 @ `77f5ca4e` — 2026-11-28 09:29 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46129065448) · ref `feat/r4-profiling` · commit [`77f5ca4e`](https://github.com/tomerab1/quat-3d/commit/77f5ca4ec266dd46aff35c2dc50dffc8d1a9ccc7)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (12 s) | <a href="runs/pr-82/77f5ca4e/showcase-editor.png"><img src="runs/pr-82/77f5ca4e/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (11 s) | <a href="runs/pr-82/77f5ca4e/editor-inspector.png"><img src="runs/pr-82/77f5ca4e/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (16 s) | <a href="runs/pr-82/77f5ca4e/showcase.png"><img src="runs/pr-82/77f5ca4e/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (63 s) | <a href="runs/pr-82/77f5ca4e/terrain.png"><img src="runs/pr-82/77f5ca4e/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (51 s) | <a href="runs/pr-82/77f5ca4e/physics.png"><img src="runs/pr-82/77f5ca4e/physics.png" width="320" alt="physics"></a> |

## pr-64 @ `c8315421` — 2026-11-28 09:29 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46128563950) · ref `feat/r13-weather` · commit [`c8315421`](https://github.com/tomerab1/quat-3d/commit/c83154212ef89ab9054ba41d8a5f894132625b12)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (15 s) | <a href="runs/pr-64/c8315421/showcase-editor.png"><img src="runs/pr-64/c8315421/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (10 s) | <a href="runs/pr-64/c8315421/editor-inspector.png"><img src="runs/pr-64/c8315421/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (15 s) | <a href="runs/pr-64/c8315421/showcase.png"><img src="runs/pr-64/c8315421/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (59 s) | <a href="runs/pr-64/c8315421/terrain.png"><img src="runs/pr-64/c8315421/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (44 s) | <a href="runs/pr-64/c8315421/physics.png"><img src="runs/pr-64/c8315421/physics.png" width="320" alt="physics"></a> |

## pr-93 @ `16e429c2` — 2026-11-28 09:28 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46129433914) · ref `claude/nifty-hopper-nb68qe` · commit [`16e429c2`](https://github.com/tomerab1/quat-3d/commit/16e429c21557b100f2f4d3dbd2a7940bb372b2fd)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (8 s) | <a href="runs/pr-93/16e429c2/showcase-editor.png"><img src="runs/pr-93/16e429c2/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (7 s) | <a href="runs/pr-93/16e429c2/editor-inspector.png"><img src="runs/pr-93/16e429c2/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-93/16e429c2/showcase.png"><img src="runs/pr-93/16e429c2/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (47 s) | <a href="runs/pr-93/16e429c2/terrain.png"><img src="runs/pr-93/16e429c2/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (38 s) | <a href="runs/pr-93/16e429c2/physics.png"><img src="runs/pr-93/16e429c2/physics.png" width="320" alt="physics"></a> |

## pr-54 @ `0bdf0ec7` — 2026-11-28 09:22 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46128851631) · ref `feat/a10-physics-control` · commit [`0bdf0ec7`](https://github.com/tomerab1/quat-3d/commit/0bdf0ec7a3856da19938f75fc9a3cba1bdb4c5da)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-54/0bdf0ec7/showcase-editor.png"><img src="runs/pr-54/0bdf0ec7/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/pr-54/0bdf0ec7/editor-inspector.png"><img src="runs/pr-54/0bdf0ec7/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-54/0bdf0ec7/showcase.png"><img src="runs/pr-54/0bdf0ec7/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (47 s) | <a href="runs/pr-54/0bdf0ec7/terrain.png"><img src="runs/pr-54/0bdf0ec7/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (39 s) | <a href="runs/pr-54/0bdf0ec7/physics.png"><img src="runs/pr-54/0bdf0ec7/physics.png" width="320" alt="physics"></a> |

## pr-83 @ `a1088fcf` — 2026-11-28 09:09 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46127807866) · ref `feat/a12-skills` · commit [`a1088fcf`](https://github.com/tomerab1/quat-3d/commit/a1088fcfc33545cce41a6e38b0dfde16d5989101)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-83/a1088fcf/showcase-editor.png"><img src="runs/pr-83/a1088fcf/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-83/a1088fcf/editor-inspector.png"><img src="runs/pr-83/a1088fcf/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-83/a1088fcf/showcase.png"><img src="runs/pr-83/a1088fcf/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-83/a1088fcf/terrain.png"><img src="runs/pr-83/a1088fcf/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (43 s) | <a href="runs/pr-83/a1088fcf/physics.png"><img src="runs/pr-83/a1088fcf/physics.png" width="320" alt="physics"></a> |

## pr-79 @ `087d479b` — 2026-11-28 09:06 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46127689590) · ref `feat/r-cinematic-post` · commit [`087d479b`](https://github.com/tomerab1/quat-3d/commit/087d479b0d7ccd4a47529f096abca83ae871074c)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-79/087d479b/showcase-editor.png"><img src="runs/pr-79/087d479b/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (7 s) | <a href="runs/pr-79/087d479b/editor-inspector.png"><img src="runs/pr-79/087d479b/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (12 s) | <a href="runs/pr-79/087d479b/showcase.png"><img src="runs/pr-79/087d479b/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (48 s) | <a href="runs/pr-79/087d479b/terrain.png"><img src="runs/pr-79/087d479b/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (39 s) | <a href="runs/pr-79/087d479b/physics.png"><img src="runs/pr-79/087d479b/physics.png" width="320" alt="physics"></a> |

## pr-93 @ `31f5fc18` — 2026-11-28 08:57 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46126458831) · ref `claude/nifty-hopper-nb68qe` · commit [`31f5fc18`](https://github.com/tomerab1/quat-3d/commit/31f5fc18e77e05d87f35a97b9b7437487d988ea7)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-93/31f5fc18/showcase-editor.png"><img src="runs/pr-93/31f5fc18/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/pr-93/31f5fc18/editor-inspector.png"><img src="runs/pr-93/31f5fc18/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-93/31f5fc18/showcase.png"><img src="runs/pr-93/31f5fc18/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (46 s) | <a href="runs/pr-93/31f5fc18/terrain.png"><img src="runs/pr-93/31f5fc18/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (38 s) | <a href="runs/pr-93/31f5fc18/physics.png"><img src="runs/pr-93/31f5fc18/physics.png" width="320" alt="physics"></a> |

## pr-87 @ `f6a016a5` — 2026-11-28 08:55 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46127237646) · ref `feat/r22-time-of-day` · commit [`f6a016a5`](https://github.com/tomerab1/quat-3d/commit/f6a016a59819e30dcb141cd175b27077e8bf4b8a)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (7 s) | <a href="runs/pr-87/f6a016a5/showcase-editor.png"><img src="runs/pr-87/f6a016a5/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (6 s) | <a href="runs/pr-87/f6a016a5/editor-inspector.png"><img src="runs/pr-87/f6a016a5/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (8 s) | <a href="runs/pr-87/f6a016a5/showcase.png"><img src="runs/pr-87/f6a016a5/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (31 s) | <a href="runs/pr-87/f6a016a5/terrain.png"><img src="runs/pr-87/f6a016a5/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (24 s) | <a href="runs/pr-87/f6a016a5/physics.png"><img src="runs/pr-87/f6a016a5/physics.png" width="320" alt="physics"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (8 s) | <a href="runs/pr-87/f6a016a5/sunrise.png"><img src="runs/pr-87/f6a016a5/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (8 s) | <a href="runs/pr-87/f6a016a5/noon.png"><img src="runs/pr-87/f6a016a5/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (8 s) | <a href="runs/pr-87/f6a016a5/sunset.png"><img src="runs/pr-87/f6a016a5/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (5 s) | <a href="runs/pr-87/f6a016a5/editor-time-of-day.png"><img src="runs/pr-87/f6a016a5/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |

## pr-102 @ `e5e10ea6` — 2026-11-28 08:50 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46126146224) · ref `feat/ui-srgb-composite` · commit [`e5e10ea6`](https://github.com/tomerab1/quat-3d/commit/e5e10ea681bdc39b86553ea1537bd221c97d33d0)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-102/e5e10ea6/showcase-editor.png"><img src="runs/pr-102/e5e10ea6/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-102/e5e10ea6/editor-inspector.png"><img src="runs/pr-102/e5e10ea6/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-102/e5e10ea6/showcase.png"><img src="runs/pr-102/e5e10ea6/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-102/e5e10ea6/terrain.png"><img src="runs/pr-102/e5e10ea6/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (40 s) | <a href="runs/pr-102/e5e10ea6/physics.png"><img src="runs/pr-102/e5e10ea6/physics.png" width="320" alt="physics"></a> |

## pr-94 @ `12a42ac0` — 2026-11-28 08:35 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46125243872) · ref `feat/nav-separation-grid` · commit [`12a42ac0`](https://github.com/tomerab1/quat-3d/commit/12a42ac02cef0a2a1f72b309c651dbd49c410b2a)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (11 s) | <a href="runs/pr-94/12a42ac0/showcase-editor.png"><img src="runs/pr-94/12a42ac0/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-94/12a42ac0/editor-inspector.png"><img src="runs/pr-94/12a42ac0/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-94/12a42ac0/showcase.png"><img src="runs/pr-94/12a42ac0/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-94/12a42ac0/terrain.png"><img src="runs/pr-94/12a42ac0/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (46 s) | <a href="runs/pr-94/12a42ac0/physics.png"><img src="runs/pr-94/12a42ac0/physics.png" width="320" alt="physics"></a> |

## pr-89 @ `51234175` — 2026-11-28 08:09 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46123575846) · ref `feat/contact-shadow-edges` · commit [`51234175`](https://github.com/tomerab1/quat-3d/commit/512341753f025e12552ed499d1791bc84c2912c7)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (8 s) | <a href="runs/pr-89/51234175/showcase-editor.png"><img src="runs/pr-89/51234175/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/pr-89/51234175/editor-inspector.png"><img src="runs/pr-89/51234175/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-89/51234175/showcase.png"><img src="runs/pr-89/51234175/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (44 s) | <a href="runs/pr-89/51234175/terrain.png"><img src="runs/pr-89/51234175/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (36 s) | <a href="runs/pr-89/51234175/physics.png"><img src="runs/pr-89/51234175/physics.png" width="320" alt="physics"></a> |

## pr-94 @ `6fb452a2` — 2026-11-28 08:04 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46123241165) · ref `feat/nav-separation-grid` · commit [`6fb452a2`](https://github.com/tomerab1/quat-3d/commit/6fb452a2e8232fb3a630812e4b95424cfbb9f502)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-94/6fb452a2/showcase-editor.png"><img src="runs/pr-94/6fb452a2/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (7 s) | <a href="runs/pr-94/6fb452a2/editor-inspector.png"><img src="runs/pr-94/6fb452a2/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (10 s) | <a href="runs/pr-94/6fb452a2/showcase.png"><img src="runs/pr-94/6fb452a2/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (40 s) | <a href="runs/pr-94/6fb452a2/terrain.png"><img src="runs/pr-94/6fb452a2/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (35 s) | <a href="runs/pr-94/6fb452a2/physics.png"><img src="runs/pr-94/6fb452a2/physics.png" width="320" alt="physics"></a> |

## pr-93 @ `4beab47c` — 2026-11-28 07:56 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46122494412) · ref `claude/nifty-hopper-nb68qe` · commit [`4beab47c`](https://github.com/tomerab1/quat-3d/commit/4beab47cbac374b466d70508a61fc29d11247874)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (8 s) | <a href="runs/pr-93/4beab47c/showcase-editor.png"><img src="runs/pr-93/4beab47c/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (6 s) | <a href="runs/pr-93/4beab47c/editor-inspector.png"><img src="runs/pr-93/4beab47c/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (9 s) | <a href="runs/pr-93/4beab47c/showcase.png"><img src="runs/pr-93/4beab47c/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (36 s) | <a href="runs/pr-93/4beab47c/terrain.png"><img src="runs/pr-93/4beab47c/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (27 s) | <a href="runs/pr-93/4beab47c/physics.png"><img src="runs/pr-93/4beab47c/physics.png" width="320" alt="physics"></a> |

## pr-90 @ `2751d1fe` — 2026-11-28 07:50 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46121984804) · ref `feat/terrain-fixes` · commit [`2751d1fe`](https://github.com/tomerab1/quat-3d/commit/2751d1fe69a2f46c7c013038c61c31c3b19f1eac)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-90/2751d1fe/showcase-editor.png"><img src="runs/pr-90/2751d1fe/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (7 s) | <a href="runs/pr-90/2751d1fe/editor-inspector.png"><img src="runs/pr-90/2751d1fe/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (10 s) | <a href="runs/pr-90/2751d1fe/showcase.png"><img src="runs/pr-90/2751d1fe/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (41 s) | <a href="runs/pr-90/2751d1fe/terrain.png"><img src="runs/pr-90/2751d1fe/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (32 s) | <a href="runs/pr-90/2751d1fe/physics.png"><img src="runs/pr-90/2751d1fe/physics.png" width="320" alt="physics"></a> |

## pr-87 @ `debb34b5` — 2026-11-28 07:48 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46122058882) · ref `feat/r22-time-of-day` · commit [`debb34b5`](https://github.com/tomerab1/quat-3d/commit/debb34b550ea7c382721ebd9998d66982a7c0793)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (7 s) | <a href="runs/pr-87/debb34b5/showcase-editor.png"><img src="runs/pr-87/debb34b5/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (5 s) | <a href="runs/pr-87/debb34b5/editor-inspector.png"><img src="runs/pr-87/debb34b5/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (8 s) | <a href="runs/pr-87/debb34b5/showcase.png"><img src="runs/pr-87/debb34b5/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (35 s) | <a href="runs/pr-87/debb34b5/terrain.png"><img src="runs/pr-87/debb34b5/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (27 s) | <a href="runs/pr-87/debb34b5/physics.png"><img src="runs/pr-87/debb34b5/physics.png" width="320" alt="physics"></a> |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | ok (9 s) | <a href="runs/pr-87/debb34b5/sunrise.png"><img src="runs/pr-87/debb34b5/sunrise.png" width="320" alt="sunrise"></a> |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | ok (9 s) | <a href="runs/pr-87/debb34b5/noon.png"><img src="runs/pr-87/debb34b5/noon.png" width="320" alt="noon"></a> |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | ok (8 s) | <a href="runs/pr-87/debb34b5/sunset.png"><img src="runs/pr-87/debb34b5/sunset.png" width="320" alt="sunset"></a> |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | ok (6 s) | <a href="runs/pr-87/debb34b5/editor-time-of-day.png"><img src="runs/pr-87/debb34b5/editor-time-of-day.png" width="320" alt="editor-time-of-day"></a> |

## pr-89 @ `690ff2c6` — 2026-11-27 23:55 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46083927552) · ref `feat/contact-shadow-edges` · commit [`690ff2c6`](https://github.com/tomerab1/quat-3d/commit/690ff2c635d5a3e53c0cb55f161cba416b44e5f7)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (10 s) | <a href="runs/pr-89/690ff2c6/showcase-editor.png"><img src="runs/pr-89/690ff2c6/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (8 s) | <a href="runs/pr-89/690ff2c6/editor-inspector.png"><img src="runs/pr-89/690ff2c6/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-89/690ff2c6/showcase.png"><img src="runs/pr-89/690ff2c6/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (44 s) | <a href="runs/pr-89/690ff2c6/terrain.png"><img src="runs/pr-89/690ff2c6/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (32 s) | <a href="runs/pr-89/690ff2c6/physics.png"><img src="runs/pr-89/690ff2c6/physics.png" width="320" alt="physics"></a> |

## pr-91 @ `1f72135c` — 2026-11-27 23:51 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46082806543) · ref `feat/showcase-cinematic` · commit [`1f72135c`](https://github.com/tomerab1/quat-3d/commit/1f72135c91f88ad09830869008bbbf1ab0aae897)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-91/1f72135c/showcase-editor.png"><img src="runs/pr-91/1f72135c/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (7 s) | <a href="runs/pr-91/1f72135c/editor-inspector.png"><img src="runs/pr-91/1f72135c/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-91/1f72135c/showcase.png"><img src="runs/pr-91/1f72135c/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (46 s) | <a href="runs/pr-91/1f72135c/terrain.png"><img src="runs/pr-91/1f72135c/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (38 s) | <a href="runs/pr-91/1f72135c/physics.png"><img src="runs/pr-91/1f72135c/physics.png" width="320" alt="physics"></a> |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | ok (232 s) | <a href="runs/pr-91/1f72135c/cinematic.png"><img src="runs/pr-91/1f72135c/cinematic.png" width="320" alt="cinematic"></a> |

## pr-90 @ `20207620` — 2026-11-27 23:27 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46081515877) · ref `feat/terrain-fixes` · commit [`20207620`](https://github.com/tomerab1/quat-3d/commit/20207620cb6b4c0d924e9d2f52d75110cffc1d4e)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-90/20207620/showcase-editor.png"><img src="runs/pr-90/20207620/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (7 s) | <a href="runs/pr-90/20207620/editor-inspector.png"><img src="runs/pr-90/20207620/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (10 s) | <a href="runs/pr-90/20207620/showcase.png"><img src="runs/pr-90/20207620/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (41 s) | <a href="runs/pr-90/20207620/terrain.png"><img src="runs/pr-90/20207620/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (36 s) | <a href="runs/pr-90/20207620/physics.png"><img src="runs/pr-90/20207620/physics.png" width="320" alt="physics"></a> |

## pr-89 @ `d249152a` — 2026-11-27 23:25 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46081299405) · ref `feat/contact-shadow-edges` · commit [`d249152a`](https://github.com/tomerab1/quat-3d/commit/d249152acf43b4c985ea9c56d8468c1c37bf82a7)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-89/d249152a/showcase-editor.png"><img src="runs/pr-89/d249152a/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (7 s) | <a href="runs/pr-89/d249152a/editor-inspector.png"><img src="runs/pr-89/d249152a/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-89/d249152a/showcase.png"><img src="runs/pr-89/d249152a/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (43 s) | <a href="runs/pr-89/d249152a/terrain.png"><img src="runs/pr-89/d249152a/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (35 s) | <a href="runs/pr-89/d249152a/physics.png"><img src="runs/pr-89/d249152a/physics.png" width="320" alt="physics"></a> |

## pr-88 @ `3d83808f` — 2026-11-27 23:17 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46080477545) · ref `feat/e8-followups` · commit [`3d83808f`](https://github.com/tomerab1/quat-3d/commit/3d83808f319d531709d2000c794e766b38f799ef)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-88/3d83808f/showcase-editor.png"><img src="runs/pr-88/3d83808f/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (7 s) | <a href="runs/pr-88/3d83808f/editor-inspector.png"><img src="runs/pr-88/3d83808f/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (10 s) | <a href="runs/pr-88/3d83808f/showcase.png"><img src="runs/pr-88/3d83808f/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (41 s) | <a href="runs/pr-88/3d83808f/terrain.png"><img src="runs/pr-88/3d83808f/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (35 s) | <a href="runs/pr-88/3d83808f/physics.png"><img src="runs/pr-88/3d83808f/physics.png" width="320" alt="physics"></a> |

## pr-52 @ `5e84208b` — 2026-11-27 22:44 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46077198445) · ref `feat/e8-editor-ux` · commit [`5e84208b`](https://github.com/tomerab1/quat-3d/commit/5e84208b1d0376e23a93457e638320b2f7b918d6)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | ok (9 s) | <a href="runs/pr-52/5e84208b/showcase-editor.png"><img src="runs/pr-52/5e84208b/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `editor-inspector` — Editor with an entity selected (Inspector) | ok (9 s) | <a href="runs/pr-52/5e84208b/editor-inspector.png"><img src="runs/pr-52/5e84208b/editor-inspector.png" width="320" alt="editor-inspector"></a> |
| `showcase` — Showcase scene, no UI | ok (12 s) | <a href="runs/pr-52/5e84208b/showcase.png"><img src="runs/pr-52/5e84208b/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (46 s) | <a href="runs/pr-52/5e84208b/terrain.png"><img src="runs/pr-52/5e84208b/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (38 s) | <a href="runs/pr-52/5e84208b/physics.png"><img src="runs/pr-52/5e84208b/physics.png" width="320" alt="physics"></a> |

## pr-70 @ `a3375718` — 2026-11-27 21:54 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46072154345) · ref `feat/alpha-mask-transmission-shadows` · commit [`a3375718`](https://github.com/tomerab1/quat-3d/commit/a3375718458c5dd81ac93a36db74cd9e06b8a1a1)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI | ok (7 s) | <a href="runs/pr-70/a3375718/showcase-editor.png"><img src="runs/pr-70/a3375718/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `showcase` — Showcase scene, no UI | ok (10 s) | <a href="runs/pr-70/a3375718/showcase.png"><img src="runs/pr-70/a3375718/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (42 s) | <a href="runs/pr-70/a3375718/terrain.png"><img src="runs/pr-70/a3375718/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (35 s) | <a href="runs/pr-70/a3375718/physics.png"><img src="runs/pr-70/a3375718/physics.png" width="320" alt="physics"></a> |

## pr-70 @ `c85aee9e` — 2026-11-27 20:23 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46062017514) · ref `feat/alpha-mask-transmission-shadows` · commit [`c85aee9e`](https://github.com/tomerab1/quat-3d/commit/c85aee9e1fbb882ba95065399284d03bf1b038a1)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI | ok (8 s) | <a href="runs/pr-70/c85aee9e/showcase-editor.png"><img src="runs/pr-70/c85aee9e/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `showcase` — Showcase scene, no UI | ok (10 s) | <a href="runs/pr-70/c85aee9e/showcase.png"><img src="runs/pr-70/c85aee9e/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (42 s) | <a href="runs/pr-70/c85aee9e/terrain.png"><img src="runs/pr-70/c85aee9e/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (36 s) | <a href="runs/pr-70/c85aee9e/physics.png"><img src="runs/pr-70/c85aee9e/physics.png" width="320" alt="physics"></a> |

## pr-64 @ `57f0ebc7` — 2026-11-27 20:10 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46060484675) · ref `feat/r13-weather` · commit [`57f0ebc7`](https://github.com/tomerab1/quat-3d/commit/57f0ebc7e26ea20a58f369ad6a8bc7158eae96af)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI | ok (7 s) | <a href="runs/pr-64/57f0ebc7/showcase-editor.png"><img src="runs/pr-64/57f0ebc7/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `showcase` — Showcase scene, no UI | ok (10 s) | <a href="runs/pr-64/57f0ebc7/showcase.png"><img src="runs/pr-64/57f0ebc7/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (41 s) | <a href="runs/pr-64/57f0ebc7/terrain.png"><img src="runs/pr-64/57f0ebc7/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (36 s) | <a href="runs/pr-64/57f0ebc7/physics.png"><img src="runs/pr-64/57f0ebc7/physics.png" width="320" alt="physics"></a> |

## pr-74 @ `4feaa2cd` — 2026-11-27 19:48 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46057980179) · ref `feat/net-host-hardening` · commit [`4feaa2cd`](https://github.com/tomerab1/quat-3d/commit/4feaa2cd8847eea5c735dbe7fd8b683b93a12501)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI | ok (8 s) | <a href="runs/pr-74/4feaa2cd/showcase-editor.png"><img src="runs/pr-74/4feaa2cd/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `showcase` — Showcase scene, no UI | ok (10 s) | <a href="runs/pr-74/4feaa2cd/showcase.png"><img src="runs/pr-74/4feaa2cd/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (41 s) | <a href="runs/pr-74/4feaa2cd/terrain.png"><img src="runs/pr-74/4feaa2cd/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (35 s) | <a href="runs/pr-74/4feaa2cd/physics.png"><img src="runs/pr-74/4feaa2cd/physics.png" width="320" alt="physics"></a> |

## pr-70 @ `d4841021` — 2026-11-27 19:41 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46056770827) · ref `feat/alpha-mask-transmission-shadows` · commit [`d4841021`](https://github.com/tomerab1/quat-3d/commit/d484102188255e7d3e94178cb4a101d7ff2958b1)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI | ok (9 s) | <a href="runs/pr-70/d4841021/showcase-editor.png"><img src="runs/pr-70/d4841021/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `showcase` — Showcase scene, no UI | ok (14 s) | <a href="runs/pr-70/d4841021/showcase.png"><img src="runs/pr-70/d4841021/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (55 s) | <a href="runs/pr-70/d4841021/terrain.png"><img src="runs/pr-70/d4841021/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (45 s) | <a href="runs/pr-70/d4841021/physics.png"><img src="runs/pr-70/d4841021/physics.png" width="320" alt="physics"></a> |

## pr-64 @ `b0ddfa52` — 2026-11-27 19:37 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46056455813) · ref `feat/r13-weather` · commit [`b0ddfa52`](https://github.com/tomerab1/quat-3d/commit/b0ddfa5276916d6133a43ef2aff02c1d90ce1526)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI | ok (8 s) | <a href="runs/pr-64/b0ddfa52/showcase-editor.png"><img src="runs/pr-64/b0ddfa52/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-64/b0ddfa52/showcase.png"><img src="runs/pr-64/b0ddfa52/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (44 s) | <a href="runs/pr-64/b0ddfa52/terrain.png"><img src="runs/pr-64/b0ddfa52/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (36 s) | <a href="runs/pr-64/b0ddfa52/physics.png"><img src="runs/pr-64/b0ddfa52/physics.png" width="320" alt="physics"></a> |

## pr-74 @ `c56e1cb5` — 2026-11-27 19:18 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46053643136) · ref `feat/net-host-hardening` · commit [`c56e1cb5`](https://github.com/tomerab1/quat-3d/commit/c56e1cb5030bc8b0c903d12ab0d3bd0bc5853519)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI | ok (10 s) | <a href="runs/pr-74/c56e1cb5/showcase-editor.png"><img src="runs/pr-74/c56e1cb5/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-74/c56e1cb5/showcase.png"><img src="runs/pr-74/c56e1cb5/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (52 s) | <a href="runs/pr-74/c56e1cb5/terrain.png"><img src="runs/pr-74/c56e1cb5/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (39 s) | <a href="runs/pr-74/c56e1cb5/physics.png"><img src="runs/pr-74/c56e1cb5/physics.png" width="320" alt="physics"></a> |

## pr-63 @ `0e79fab6` — 2026-11-27 18:55 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46050734340) · ref `feat/s-remote-hardening` · commit [`0e79fab6`](https://github.com/tomerab1/quat-3d/commit/0e79fab65fa79607dc510bf7250b5702d8b0103e)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI | ok (9 s) | <a href="runs/pr-63/0e79fab6/showcase-editor.png"><img src="runs/pr-63/0e79fab6/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `showcase` — Showcase scene, no UI | ok (13 s) | <a href="runs/pr-63/0e79fab6/showcase.png"><img src="runs/pr-63/0e79fab6/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (53 s) | <a href="runs/pr-63/0e79fab6/terrain.png"><img src="runs/pr-63/0e79fab6/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (39 s) | <a href="runs/pr-63/0e79fab6/physics.png"><img src="runs/pr-63/0e79fab6/physics.png" width="320" alt="physics"></a> |

## pr-20 @ `cc38a6dd` — 2026-11-27 17:55 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46044059579) · ref `feat/ci-screenshots` · commit [`cc38a6dd`](https://github.com/tomerab1/quat-3d/commit/cc38a6dd69123bf92666cd7f2af3d392c72b0045)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI | ok (7 s) | <a href="runs/pr-20/cc38a6dd/showcase-editor.png"><img src="runs/pr-20/cc38a6dd/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `showcase` — Showcase scene, no UI | ok (10 s) | <a href="runs/pr-20/cc38a6dd/showcase.png"><img src="runs/pr-20/cc38a6dd/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (42 s) | <a href="runs/pr-20/cc38a6dd/terrain.png"><img src="runs/pr-20/cc38a6dd/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (35 s) | <a href="runs/pr-20/cc38a6dd/physics.png"><img src="runs/pr-20/cc38a6dd/physics.png" width="320" alt="physics"></a> |

## pr-20 @ `7c2dc231` — 2026-11-27 17:40 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46035726348) · ref `feat/ci-screenshots` · commit [`7c2dc231`](https://github.com/tomerab1/quat-3d/commit/7c2dc2315cf999a309b285e970a20137ed7683c3)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI | ok (9 s) | <a href="runs/pr-20/7c2dc231/showcase-editor.png"><img src="runs/pr-20/7c2dc231/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `showcase` — Showcase scene, no UI | ok (12 s) | <a href="runs/pr-20/7c2dc231/showcase.png"><img src="runs/pr-20/7c2dc231/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (52 s) | <a href="runs/pr-20/7c2dc231/terrain.png"><img src="runs/pr-20/7c2dc231/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (39 s) | <a href="runs/pr-20/7c2dc231/physics.png"><img src="runs/pr-20/7c2dc231/physics.png" width="320" alt="physics"></a> |

## pr-49 @ `d1437d19` — 2026-11-27 15:46 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46024046487) · ref `feat/mountain-scene` · commit [`d1437d19`](https://github.com/tomerab1/quat-3d/commit/d1437d19bb1d016d4913da022fac9d8cb7ecdc25)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI | ok (8 s) | <a href="runs/pr-49/d1437d19/showcase-editor.png"><img src="runs/pr-49/d1437d19/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `showcase` — Showcase scene, no UI | ok (11 s) | <a href="runs/pr-49/d1437d19/showcase.png"><img src="runs/pr-49/d1437d19/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (46 s) | <a href="runs/pr-49/d1437d19/terrain.png"><img src="runs/pr-49/d1437d19/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (37 s) | <a href="runs/pr-49/d1437d19/physics.png"><img src="runs/pr-49/d1437d19/physics.png" width="320" alt="physics"></a> |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | ok (38 s) | <a href="runs/pr-49/d1437d19/mountain-forest.png"><img src="runs/pr-49/d1437d19/mountain-forest.png" width="320" alt="mountain-forest"></a> |

## pr-20 @ `bdffb8b2` — 2026-11-27 14:39 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46015743378) · ref `feat/ci-screenshots` · commit [`bdffb8b2`](https://github.com/tomerab1/quat-3d/commit/bdffb8b20eaadea858a31487ea87a6ac28a61cd3)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI | ok (7 s) | <a href="runs/pr-20/bdffb8b2/showcase-editor.png"><img src="runs/pr-20/bdffb8b2/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `showcase` — Showcase scene, no UI | ok (7 s) | <a href="runs/pr-20/bdffb8b2/showcase.png"><img src="runs/pr-20/bdffb8b2/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (33 s) | <a href="runs/pr-20/bdffb8b2/terrain.png"><img src="runs/pr-20/bdffb8b2/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (25 s) | <a href="runs/pr-20/bdffb8b2/physics.png"><img src="runs/pr-20/bdffb8b2/physics.png" width="320" alt="physics"></a> |

## pr-20 @ `98885f4e` — 2026-11-27 13:57 UTC

[CI run](https://github.com/tomerab1/quat-3d/actions/runs/46008005221) · ref `feat/ci-screenshots` · commit [`98885f4e`](https://github.com/tomerab1/quat-3d/commit/98885f4ed1af135ff95090025a9ec23463449b21)

| Scene | Result | Image |
|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI | ok (8 s) | <a href="runs/pr-20/98885f4e/showcase-editor.png"><img src="runs/pr-20/98885f4e/showcase-editor.png" width="320" alt="showcase-editor"></a> |
| `showcase` — Showcase scene, no UI | ok (10 s) | <a href="runs/pr-20/98885f4e/showcase.png"><img src="runs/pr-20/98885f4e/showcase.png" width="320" alt="showcase"></a> |
| `terrain` — Showcase + GPU-generated terrain tile | ok (46 s) | <a href="runs/pr-20/98885f4e/terrain.png"><img src="runs/pr-20/98885f4e/terrain.png" width="320" alt="terrain"></a> |
| `physics` — Physics demo (Jolt) after 90 frames | ok (38 s) | <a href="runs/pr-20/98885f4e/physics.png"><img src="runs/pr-20/98885f4e/physics.png" width="320" alt="physics"></a> |

