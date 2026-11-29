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

