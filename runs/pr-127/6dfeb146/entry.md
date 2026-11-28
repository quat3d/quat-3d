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

