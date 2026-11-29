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

