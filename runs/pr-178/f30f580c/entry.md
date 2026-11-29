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

