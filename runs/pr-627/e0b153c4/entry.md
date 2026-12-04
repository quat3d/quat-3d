## pr-627 @ `e0b153c4` — 2026-12-04 20:42 UTC

[CI run](https://github.com/quat3d/quat-3d/actions/runs/47413415503) · ref `feat/611-rts-bake-async` · commit [`e0b153c4`](https://github.com/quat3d/quat-3d/commit/e0b153c4f91a6096cadeadba2de7a00aa5273a05) · renderer `lavapipe`

**Not rendered:** `showcase-editor` (crashed (exit 139)), `editor-inspector` (crashed (exit 139)), `showcase` (crashed (exit 139)), `terrain` (crashed (exit 139)), `physics` (crashed (exit 139)), `cinematic` (crashed (exit 5)), `sunrise` (crashed (exit 139)), `noon` (crashed (exit 139)), `sunset` (crashed (exit 139)), `twilight` (crashed (exit 139)), `night` (crashed (exit 139)), `editor-time-of-day` (crashed (exit 139)), `showcase-hdri` (crashed (exit 139)), `mountain-forest` (crashed (exit 139)), `clouds-clear` (crashed (exit 139)), `clouds-cumulus` (crashed (exit 139)), `clouds-overcast` (crashed (exit 139)), `clouds-sunset` (crashed (exit 139)), `clouds-inside-layer` (crashed (exit 139)), `foggy-valley` (crashed (exit 139)), `vista-haze-noon` (crashed (exit 139)), `vista-haze-sunset` (crashed (exit 139)), `ocean-afternoon` (crashed (exit 139)), `ocean-buoyancy` (crashed (exit 139)), `ocean-coast` (crashed (exit 139)), `ocean-sunset` (crashed (exit 139)), `terrain-materials` (crashed (exit 139)), `terrain-forest` (crashed (exit 139)), `gi-room` (crashed (exit 139)), `decals-courtyard` (crashed (exit 139)), `gi-room-off` (crashed (exit 139)), `gi-room-media` (crashed (exit 139)), `gi-room-media-off` (crashed (exit 139)), `rain-third-person` (crashed (exit 139)), `snowfall` (crashed (exit 139)), `storm-lightning` (crashed (exit 139)), `procedural-village` (crashed (exit 139)), `horizon` (crashed (exit 139)), `terrain-edits` (crashed (exit 139)), `season-spring` (crashed (exit 139)), `season-summer` (crashed (exit 139)), `season-autumn` (crashed (exit 139)), `season-winter` (crashed (exit 139)), `follow-wall` (crashed (exit 139)), `scatter-curves` (crashed (exit 139)), `morph-birds` (crashed (exit 139)), `foliage-backlit` (crashed (exit 139)), `parallax-courtyard` (crashed (exit 139)), `parallax-courtyard-off` (crashed (exit 139)), `parallax-closeup` (crashed (exit 139)), `parallax-closeup-off` (crashed (exit 139)), `foliage-frontlit` (crashed (exit 139)), `vista` (crashed (exit 139)), `vista-valley` (crashed (exit 139))

Look targets: [every check with its measured value and band](runs/pr-627/e0b153c4/looks.md)

| Scene | Result | Look | Image |
|---|---|---|---|
| `showcase-editor` — Showcase scene with the editor UI (1600x900) | crashed (exit 139) (8 s) | skipped 0/0, FLIP - | — |
| `editor-inspector` — Editor with an entity selected (Inspector) | crashed (exit 139) (6 s) | skipped 0/0, FLIP - | — |
| `showcase` — Showcase scene, no UI | crashed (exit 139) (16 s) | skipped 0/0, FLIP - | — |
| `terrain` — Showcase + GPU-generated terrain tile | crashed (exit 139) (5 s) | skipped 0/0, FLIP - | — |
| `physics` — Physics demo (Jolt) after 6 simulated seconds (90 frames) | crashed (exit 139) (6 s) | skipped 0/0, FLIP - | — |
| `cinematic` — Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera | crashed (exit 5) (16 s) | skipped 0/0, FLIP - | — |
| `sunrise` — World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east) | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `noon` — World clock: Paris, June solstice, solar noon (sun 64.6° up, south) | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `sunset` — World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west) | crashed (exit 139) (8 s) | skipped 0/0, FLIP - | — |
| `twilight` — World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up) | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `night` — World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `editor-time-of-day` — Editor: the world clock in the Inspector at sunset | crashed (exit 139) (6 s) | skipped 0/0, FLIP - | — |
| `showcase-hdri` — Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR) | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `mountain-forest` — Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `clouds-clear` — Clouds v2: clear sky, fair-weather cumuli under cirrus | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `clouds-cumulus` — Clouds v2: a cumulus field | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `clouds-overcast` — Clouds v2: overcast stratocumulus deck | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `clouds-sunset` — Clouds v2: cumulus at sunset (world clock) | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `clouds-inside-layer` — Clouds v2: inside the top of an overcast stratocumulus deck (camera at 2.15 km) | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `foggy-valley` — Volumetric fog: a foggy valley in the mountain scene at sunrise | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `vista-haze-noon` — Aerial perspective: open ranges receding into blue haze at midday under a cumulus deck 1 km above the camera, valley mist | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `vista-haze-sunset` — Aerial perspective at sunset: warm haze toward the sun, layered ridges, cumulus above | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `ocean-afternoon` — FFT ocean (R16.1): a wind sea in the afternoon, sun glitter, a sea stack and a boulder | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `ocean-buoyancy` — Hull buoyancy (R16.2): a barge, crates, a barrel and a buoy riding a 7 m/s wind sea | crashed (exit 139) (8 s) | skipped 0/0, FLIP - | — |
| `ocean-coast` — FFT ocean (R16.1) meeting terrain: grassy slopes, cliffs and a beach over depth colour and surf | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `ocean-sunset` — FFT ocean (R16.1) at sunset: the glitter path to the low sun | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `terrain-materials` — Terrain materials (R26.1): meadow valley floor, scree and rock flanks, snow above the snowline, dirt in wet gullies, side-lit to show the normal detail; GPU grass | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `terrain-forest` — Fir forest on forest-floor terrain (R26.1 + hashed alpha foliage R26.3) | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `gi-room` — Global illumination (R15.1): a low sun through the skylight lights the red wall, whose bounced light tints the floor and the room red; corners the sky cannot see darken (probe volume + voxel tracer) | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `decals-courtyard` — Decals (R24.1/R24.2): road paint over a crack (sort order), a normal-mapped crack and metal drain grate, an oil stain kept off the crate's sides by the angle fade, moss projected onto the wall, and an arrow sticker on a glass pane | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `gi-room-off` — gi-room with GI off (the same scene, gi.enabled false): the flat ambient GI replaces, for a GI-off vs GI-on comparison | crashed (exit 139) (8 s) | skipped 0/0, FLIP - | — |
| `gi-room-media` — GI for the forward passes (R15.2): gi-room filled with fog, with a glass pane and a blended pane; the fog, the glass's reflection and the pane are lit by the room's bounced light, not by the sky outside | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `gi-room-media-off` — gi-room-media with GI off (the same scene, gi.enabled false): the fog, glass and pane lit by the sky's ambient, for a GI-off vs GI-on comparison | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `rain-third-person` — Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map) | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `snowfall` — Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `storm-lightning` — Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30) | crashed (exit 139) (8 s) | skipped 0/0, FLIP - | — |
| `procedural-village` — Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones | crashed (exit 139) (5 s) | skipped 0/0, FLIP - | — |
| `horizon` — Streamed terrain with the CDLOD far field to the geometric horizon on a curved planet, from 1.7 km up (R27.2) | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `terrain-edits` — Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `season-spring` — Seasons: mid-spring (5 May; sun 43° up, south-east) under an overcast sky: fresh green grass and leaves, wet ground and puddles after rain | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `season-summer` — Seasons: midsummer (7 August; sun 42° up, south-east) under a clear sky: full green canopies, dry ground | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `season-autumn` — Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) from a mostly cloudy sky (#246) on wet ground and puddles | crashed (exit 139) (10 s) | skipped 0/0, FLIP - | — |
| `season-winter` — Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) from a mostly cloudy sky (#246) on lying snow | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `follow-wall` — Third-person follow rig (G15.2): its desired spot is behind the wall, so collision pulls it in over the player's shoulder | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `scatter-curves` — Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5) | crashed (exit 139) (6 s) | skipped 0/0, FLIP - | — |
| `morph-birds` — Morph targets (#302): three birds flapping, their wings bent by two morph targets on the GPU (down, mid-stroke, up) | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `foliage-backlit` — Foliage wind and translucency (R14.2): oaks, birches, bushes and spruces against a low sun, leaves glowing through (two-sided foliage shading), bending and swaying in a 13 m/s gusty wind | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `parallax-courtyard` — Parallax occlusion (R28): a brick wall over a cobblestone floor at grazing angles under a low sun; recessed mortar and stone gaps, relief self-shadow, a post's shadow across the cobbles | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `parallax-courtyard-off` — parallax-courtyard with relief off (render_settings.parallax.enabled false): the same materials drawn flat, for an off vs on comparison | crashed (exit 139) (8 s) | skipped 0/0, FLIP - | — |
| `parallax-closeup` — Parallax occlusion (R28), grazing close-up: the foot of the brick wall and the cobbles beside it, about 3 m away, the view skimming both surfaces | crashed (exit 139) (8 s) | skipped 0/0, FLIP - | — |
| `parallax-closeup-off` — parallax-closeup with relief off: the same grazing view drawn flat, for an off vs on comparison | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `foliage-frontlit` — Foliage wind (R14.2): the same grove with the sun behind the camera, front-lit, bent downwind (+X) in a 13 m/s gusty wind at a fixed time | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |
| `vista` — Vista terrain (R27): aerial, ~1500 m above a valley, looking at an eroded range | crashed (exit 139) (6 s) | skipped 0/0, FLIP - | — |
| `vista-valley` — Vista terrain (R27): from the valley floor toward the range | crashed (exit 139) (9 s) | skipped 0/0, FLIP - | — |

