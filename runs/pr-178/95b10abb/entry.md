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

