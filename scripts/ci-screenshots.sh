#!/usr/bin/env bash
# Renders a fixed set of engine scenes headlessly and converts each final
# frame to PNG (CI's `Screenshots` step; runs locally too).
#
#   scripts/ci-screenshots.sh [GAME_BINARY] [OUT_DIR]
#   scripts/ci-screenshots.sh --list    # the scene names it would render
#
# GAME_BINARY defaults to build/release/game, OUT_DIR to screenshots/. Each
# scene runs the game under Xvfb (xvfb-run) on Mesa's lavapipe with audio
# muted, a frame budget (QUAT_MAX_FRAMES + QUAT_SCREENSHOT) and a timeout, so
# a hang fails that scene instead of wedging the job. Writes to OUT_DIR:
#   <scene>.png      the final frame (downscaled 2x when >= 1280 px wide,
#                    except editor scenes: their UI text must stay readable)
#   <scene>.log      the scene's stdout + stderr
#   results.tsv      scene, status (ok / crashed (exit N) / timed out / no image),
#                    seconds, description, the row's timeout in seconds — read
#                    by check_capture.py --results (which warns about ok rows
#                    near their timeout, #355) and ci-publish-screenshots.sh
#   summary.md       the results table, with the log tail of every failure
# summary.md is also appended to $GITHUB_STEP_SUMMARY when set. Exits 1 when
# any scene failed.
#
# Environment: VK_ICD_FILENAMES (default: the first lavapipe manifest found),
# SCENE_TIMEOUT (seconds per scene, default 300; a row may raise its own with
# SCENE_TIMEOUT=<s> in its environment column), SCENES (space-separated
# subset of the scene names below), KEEP_PPM (space-separated scene names
# whose full-resolution <scene>.ppm is kept next to the PNG: CI's determinism
# check compares them, scripts/compare_ppm.py), CAPTURE_DT (seconds each
# frame advances, default 8/120 = 1/15 s; a row may set its own QUAT_FIXED_DT),
# SHARD (K/N: render only shard K of N, see SHARD_SCENES below; CI's
# full tier renders three shards on parallel runners, #270).
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
GAME="$(realpath -m -- "${1:-$ROOT/build/release/game}")"
OUT="$(realpath -m -- "${2:-$ROOT/screenshots}")"
TIMEOUT="${SCENE_TIMEOUT:-300}"
# Simulated time per frame. Captures run with a fixed frame time so they are
# reproducible (#128); the engine's default for bounded runs is 1/60 s, but
# these frame counts were chosen when each lavapipe frame (always slower than
# 1/15 s) advanced the simulation by SimClock's 1/15 s cap, so the captures
# keep that span: 90 frames of the physics scene are 6 simulated seconds.
# Auto exposure settles every frame in bounded runs (QUAT_SETTLE_EXPOSURE).
CAPTURE_DT="${CAPTURE_DT:-0.0666667}"

# name | frames | environment (space-separated VAR=value) | description
#      | asset manifest (optional)
# Frame counts (each frame CAPTURE_DT = 1/15 s of simulated time): TAA history
# settles within ~30 frames (auto exposure settles every frame); the GPU
# terrain tile (513^2, 200 erosion steps, async readback) needs a few frames
# to arrive, and the physics scene needs simulated seconds to fall.
# mountain-forest: its tile (400 erosion steps + talus relaxation) lands by frame ~6, then ~11k
# scattered instances + grass draw at ~2-3 s per frame on lavapipe (4 cores):
# 60-100 s, inside the default timeout.
# Editor rows run at 1600x900 from the default layout (QUAT_EDITOR_LAYOUT;
# scripts/editor-screenshots.sh captures more editor states) and are never
# downscaled.
# A scene built from downloaded assets names its manifest: the row is
# skipped (not failed) when scripts/fetch-polyhaven.py --check finds the
# assets missing, e.g. because Poly Haven was unreachable.
SCENE_TABLE=(
  "showcase-editor|30|QUAT_WINDOW_SIZE=1600x900 QUAT_EDITOR_LAYOUT=default|Showcase scene with the editor UI (1600x900)"
  "editor-inspector|30|QUAT_WINDOW_SIZE=1600x900 QUAT_EDITOR_LAYOUT=default QUAT_EDITOR_SELECT=metal_sphere|Editor with an entity selected (Inspector)"
  "showcase|30|QUAT_NO_UI=1|Showcase scene, no UI"
  "terrain|90|QUAT_NO_UI=1 QUAT_TERRAIN=1|Showcase + GPU-generated terrain tile"
  "physics|90|QUAT_NO_UI=1 QUAT_PHYSICS=1|Physics demo (Jolt) after 6 simulated seconds (90 frames)"
  "cinematic|16|SCENE_TIMEOUT=900 QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_WINDOW_SIZE=960x540 QUAT_SCENE=assets/scenes/cinematic_forest.json|Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera|assets/showcase/cinematic/assets.json"
  # World clock (R22.1): Paris on the 2026 June solstice, the clock frozen.
  # Sunrise 05:47, solar noon 13:52, sunset 21:58 local (UTC+2).
  "sunrise|30|QUAT_NO_UI=1 QUAT_TIME=2026-06-21T06:10:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0|World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east)"
  "noon|30|QUAT_NO_UI=1 QUAT_TIME=2026-06-21T13:52:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0|World clock: Paris, June solstice, solar noon (sun 64.6° up, south)"
  "sunset|30|QUAT_NO_UI=1 QUAT_TIME=2026-06-21T21:35:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0|World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west)"
  # Night sky (R22.2.1): civil twilight with the first stars and a half moon,
  # and a moonless night (new moon below the horizon). A moonlit row comes
  # with the Moon as a light (R22.2.2). The night row is the mountain scene
  # file (sky light only), so the frame shows what the night sky alone lights;
  # the showcase's 800 lm fill lamps would set its exposure instead.
  "twilight|30|QUAT_NO_UI=1 QUAT_TIME=2026-06-21T22:30:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0|World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up)"
  "night|30|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/mountain_forest.json QUAT_TIME=2026-12-09T23:00:00+01:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0|World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground"
  "editor-time-of-day|30|QUAT_WINDOW_SIZE=1600x900 QUAT_EDITOR_LAYOUT=default QUAT_EDITOR_SELECT=world_clock QUAT_TIME=2026-06-21T21:35:00+02:00 QUAT_TIME_SCALE=0|Editor: the world clock in the Inspector at sunset"
  "showcase-hdri|40|QUAT_NO_UI=1 QUAT_HDRI=hdri-cache/kloofendal_48d_partly_cloudy_2k.hdr|Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR)"
  "mountain-forest|30|QUAT_NO_UI=1 QUAT_DEMO=mountain|Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass"
  # Volumetric clouds v2 (R13.4) under the weather presets (QUAT_WEATHER), a
  # sky-facing camera over a small terrain tile; the sunset row uses the
  # world clock (Paris, June solstice, 21:35, sun 2.5 deg up in the north-west).
  "clouds-clear|40|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/sky_clouds.json QUAT_WEATHER=clear|Clouds v2: clear sky, fair-weather cumuli under cirrus"
  "clouds-cumulus|40|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/sky_clouds.json QUAT_WEATHER=cumulus|Clouds v2: a cumulus field"
  "clouds-overcast|40|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/sky_clouds.json QUAT_WEATHER=overcast|Clouds v2: overcast stratocumulus deck"
  "clouds-sunset|40|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/sky_clouds.json QUAT_WEATHER=cumulus QUAT_TIME=2026-06-21T21:35:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0|Clouds v2: cumulus at sunset (world clock)"
  # The camera at 2.3 km in an overcast stratocumulus deck (1.5 km base,
  # tops near 2.6 km): the march starts at the camera's altitude, so cloud
  # lies around and below it and the deck's thinning top just above (#223).
  "clouds-inside-layer|40|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/sky_clouds_inside.json QUAT_WEATHER=overcast|Clouds v2: inside the top of an overcast stratocumulus deck (camera at 2.15 km)"
  # R13.3: radiation fog filling the valley of the mountain scene at sunrise.
  "foggy-valley|30|QUAT_NO_UI=1 QUAT_DEMO=mountain QUAT_WEATHER=valley_fog QUAT_TIME=2026-06-21T07:10:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0|Volumetric fog: a foggy valley in the mountain scene at sunrise"
  # R27.4: aerial perspective and height fog over a 40 km range from 2.8 km
  # up (assets/scenes/vista_haze.json; R27.1's vista scene replaces it), at
  # midday and at sunset (the Bernese Alps' latitude, June solstice). The
  # cumulus deck sits above the camera (3.8-5.8 km), so the ranges stay open
  # and the haze reads.
  "vista-haze-noon|40|SCENE_TIMEOUT=600 QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/vista_haze.json QUAT_TIME=2026-06-21T13:30:00+02:00 QUAT_LATLON=46.55,7.98 QUAT_TIME_SCALE=0|Aerial perspective: open ranges receding into blue haze at midday under a cumulus deck 1 km above the camera, valley mist"
  "vista-haze-sunset|40|SCENE_TIMEOUT=600 QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/vista_haze.json QUAT_TIME=2026-06-21T21:05:00+02:00 QUAT_LATLON=46.55,7.98 QUAT_TIME_SCALE=0|Aerial perspective at sunset: warm haze toward the sun, layered ridges, cumulus above"
  # R16.1: the FFT ocean off Portugal (36.5 N, 10 W) on the June solstice:
  # a 9 m/s wind sea under fair-weather cumuli, mid-afternoon with the sun
  # 34 deg up to the west (glitter in the foreground), and at sunset with the
  # sun 5 deg up ahead (glitter path to the horizon). A sea stack and a
  # half-submerged boulder show refraction, depth colour and reflections.
  "ocean-afternoon|40|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/ocean.json QUAT_TIME=2026-06-21T17:00:00+00:00 QUAT_LATLON=36.5,-10.0 QUAT_TIME_SCALE=0|FFT ocean (R16.1): a wind sea in the afternoon, sun glitter, a sea stack and a boulder"
  # The coastline: a 1.2 km eroded tile flooded to its median height (a bay
  # under hills), seen from 80 m off a gently rising shore: the water's
  # colour following its depth over the slope, surf where it thins out.
  "ocean-coast|40|SCENE_TIMEOUT=600 QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/ocean_coast.json QUAT_TIME=2026-06-21T17:00:00+00:00 QUAT_LATLON=36.5,-10.0 QUAT_TIME_SCALE=0|FFT ocean (R16.1) meeting terrain: grassy slopes, cliffs and a beach over depth colour and surf"
  "ocean-sunset|40|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/ocean.json QUAT_TIME=2026-06-21T19:30:00+00:00 QUAT_LATLON=36.5,-10.0 QUAT_TIME_SCALE=0|FFT ocean (R16.1) at sunset: the glitter path to the low sun"
  # Layered terrain material (R26): a meadow valley under scree, rock and
  # snow (snowline 170 m on 100..260 m relief), dirt in the wet gullies,
  # side-lit by a low sun; and a fir forest on forest-floor ground (hashed alpha
  # foliage, R26.3). The texture sets come from assets/terrain/layers.json
  # (untextured layers fall back to their tinted colour).
  "terrain-materials|40|QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_SCENE=assets/scenes/terrain_materials.json|Terrain materials (R26.1): meadow valley floor, scree and rock flanks, snow above the snowline, dirt in wet gullies, side-lit to show the normal detail; GPU grass"
  # Parallax occlusion mapping (R28): a brick wall over a cobblestone floor,
  # both seen at grazing angles under a low evening sun from the left: the
  # mortar joints and the gaps between the stones are recessed, occlude the
  # stones behind them, self-shadow and take the post's shadow at their
  # relief depth (CC0 Poly Haven textures, assets/showcase/parallax).
  "parallax-courtyard|30|QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_SCENE=assets/scenes/parallax_courtyard.json|Parallax occlusion (R28): a brick wall over a cobblestone floor at grazing angles under a low sun; recessed mortar and stone gaps, relief self-shadow, a post's shadow across the cobbles|assets/showcase/parallax/assets.json"
  "terrain-forest|30|SCENE_TIMEOUT=900 QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_WINDOW_SIZE=960x540 QUAT_SCENE=assets/scenes/terrain_forest.json|Fir forest on forest-floor terrain (R26.1 + hashed alpha foliage R26.3)|assets/showcase/cinematic/assets.json"
  # Precipitation (R13.2), third-person camera behind a capsule character.
  # storm-lightning forces a strike on its last frame (QUAT_STRIKE=<frame>:<seed>)
  # so the capture shows the bolt and its flash.
  # Global illumination (R15.1): a skylit room, red and green side walls;
  # a low sun lands on the red wall only, so all the red on the floor and
  # ceiling is bounced light. gi-room-off renders the same scene with GI off
  # (written to OUT_DIR from gi_room.json) for the comparison.
  "gi-room|40|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/gi_room.json|Global illumination (R15.1): a low sun through the skylight lights the red wall, whose bounced light tints the floor and the room red; corners the sky cannot see darken (probe volume + voxel tracer)"
  "gi-room-off|40|QUAT_NO_UI=1 QUAT_SCENE=@OUT@/gi_room_off.json|gi-room with GI off (the same scene, gi.enabled false): the flat ambient GI replaces, for a GI-off vs GI-on comparison"
  "rain-third-person|30|QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_SCENE=assets/scenes/rain_porch.json|Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map)"
  "snowfall|30|QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_SCENE=assets/scenes/snowfall.json|Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof"
  "storm-lightning|30|QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_SCENE=assets/scenes/storm.json QUAT_STRIKE=30:3|Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30)"
  "procedural-village|24|QUAT_NO_UI=1 QUAT_DEMO=village|Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones"
  # R27.2: a streamed world from 1.7 km up — CDLOD near tiles blended into the
  # far field out to the geometric horizon on a curved planet. Tiles
  # synthesise on the GPU and the far levels on CPU workers, so it needs more
  # frames than a single tile.
  "horizon|60|SCENE_TIMEOUT=600 QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_SCENE=assets/scenes/terrain_horizon.json|Streamed terrain with the CDLOD far field to the geometric horizon on a curved planet, from 1.7 km up (R27.2)"
  # Terrain edits (G19.1): a plinth flattened into a hillside, a gravel apron,
  # a garden patch and a dirt path with the grass mask cleared and smoothed.
  "terrain-edits|40|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/terrain_edits.json|Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade"
  # Seasons (R25.1): the same mountain forest at 11:00 in Paris in the middle
  # of each season, held (QUAT_SEASON), with weather seed 29: the season
  # writes the clock's date (sun height, day length) and drives the weather,
  # and five simulated minutes of a 12-minute day are lived through first so
  # the surfaces show it. R25.2 turns the deciduous trees and the grass with
  # the season; snow masks on objects are R25.3.
  # The sky draws WeatherState's cloud cover (R13.4), and falling rain and
  # snow are drawn (R13.2) whenever the season's weather has them. The
  # captions name the date and sun height the season drove, the vegetation,
  # what falls, and the ground's wetness and snow.
  "season-spring|30|QUAT_NO_UI=1 QUAT_DEMO=mountain QUAT_WINDOW_SIZE=960x540 QUAT_TIME=2026-06-21T11:00:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0 QUAT_SEASON=spring QUAT_SEASON_SEED=29|Seasons: mid-spring (5 May; sun 43° up, south-east) under an overcast sky: fresh green grass and leaves, wet ground and puddles after rain"
  "season-summer|30|QUAT_NO_UI=1 QUAT_DEMO=mountain QUAT_WINDOW_SIZE=960x540 QUAT_TIME=2026-06-21T11:00:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0 QUAT_SEASON=summer QUAT_SEASON_SEED=29|Seasons: midsummer (7 August; sun 42° up, south-east) under a clear sky: full green canopies, dry ground"
  "season-autumn|30|QUAT_NO_UI=1 QUAT_DEMO=mountain QUAT_WINDOW_SIZE=960x540 QUAT_TIME=2026-06-21T11:00:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0 QUAT_SEASON=autumn QUAT_SEASON_SEED=29|Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) from a mostly cloudy sky (#246) on wet ground and puddles"
  "season-winter|30|QUAT_NO_UI=1 QUAT_DEMO=mountain QUAT_WINDOW_SIZE=960x540 QUAT_TIME=2026-06-21T11:00:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0 QUAT_SEASON=winter QUAT_SEASON_SEED=29|Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) from a mostly cloudy sky (#246) on lying snow"
  # R9.5: curve scatter (path stones, a hedge row with a gap at the tagged
  # gate, topiary, flower bands with a mask cut-out at the well), a brushed
  # wildflower patch kept off the path, moss on the wall top (surface).
  # G15.2: the follow rig's desired spot (9 m behind the player) is behind a
  # dark wall; the sphere cast pulls the camera in front of it, over the
  # player's shoulder. Without collision the frame would be the wall.
  "follow-wall|30|QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_SCENE=assets/scenes/follow_wall.json|Third-person follow rig (G15.2): its desired spot is behind the wall, so collision pulls it in over the player's shoulder"
  "scatter-curves|30|QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_SCENE=assets/scenes/scatter_curves.json|Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5)"
  # Morph targets (#302): three birds (assets/meshes/morph/flapping_bird.gltf,
  # scripts/gen-morph-bird.py) a quarter beat apart, so after 2 simulated
  # seconds the wings show down, mid-stroke and up, bent by the morph pass.
  "morph-birds|30|QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_SCENE=assets/scenes/morph_birds.json|Morph targets (#302): three birds flapping, their wings bent by two morph targets on the GPU (down, mid-stroke, up)"
  # R27.1 vista terrain: a 3x3 window of 8 km tiles from one world solve
  # (stream power, CPU worker, ~4 s) and GPU erosion blocks and
  # compositions, time-sliced: the window completes by frame ~200 on
  # lavapipe (~0.8 s a frame, 4 cores).
  "vista|260|SCENE_TIMEOUT=1200 QUAT_NO_UI=1 QUAT_DEMO=vista QUAT_CAMERA=vista QUAT_WINDOW_SIZE=1280x720|Vista terrain (R27): aerial, ~1500 m above a valley, looking at an eroded range"
  "vista-valley|260|SCENE_TIMEOUT=1200 QUAT_NO_UI=1 QUAT_DEMO=vista QUAT_CAMERA=vista-valley QUAT_WINDOW_SIZE=1280x720|Vista terrain (R27): from the valley floor toward the range"
)
# Extra scripts/check_capture.py checks per scene: a render that runs but is
# wrong fails the job (Capture checks step). Legacy: new per-scene checks go
# in the scene's look target (tests/looks/<scene>.json, ROADMAP S10).
declare -A CAPTURE_CHECKS=(
  # The peaks keep their snow caps (issue #156): master's procedural splat
  # shows ~3.5% snow-white pixels here, the regression 0.7%.
  [mountain-forest]="--near-white 0.35,0.33,0.66,0.52,0.015"
  # PR #285: the floor next to the red wall takes its bounced colour (the
  # visual QA measured a neutral rgb(122,119,128) there).
  [gi-room]="--red-excess 0.10,0.72,0.28,0.85,10"
  # The camera is in front of the dark wall (G15.2): the lit ground fills the
  # bottom of the frame; behind the wall it would be near black.
  [follow-wall]="--min-ground-luma 40"
  # Rain water stands in the foreground hollow and the grass gives way to it
  # (R14.1, issue #255): ~66% still-water pixels there, 0% when grass covers it
  # (76% reflecting #316's overcast deck).
  [season-spring]="--standing-water 0.0,0.80,0.36,0.98,0.25"
  # #343: the night's clouds are lit by the night sky, not black holes
  # (2nd-percentile luma of the top 40 % of the rows: master 9.9, 1.0 with
  # black clouds). No look metric reads this percentile band yet.
  [night]="--min-sky-low-luma 4"
  # #343: the overcast deck is closed (open blue sky in the top 40 % of the
  # rows: master 32 %, 33e63410 23 %).
  [clouds-overcast]="--max-blue-sky-share 0.10"
  # #316 review: the fair-weather cumulus keep their self-shadowed form
  # (mean 9x9 interior luma std at 640 wide: master 17056b44 5.21; 3.92 at
  # bc316292, whose diffusion lit the shaded sides like the lit ones).
  [clouds-cumulus]="--min-cloud-form 4.7"
  # ...and the clear sky's scattered cumulus and the sunset's (fa0d3244:
  # 4.39 and 1.63; master 17056b44 5.77 and 2.44): floors against the clouds
  # going flatter still. (bc316292's clear sky measured 4.81, above its floor:
  # its few clouds hid that flattening, which the cumulus row catches.) The
  # sunset's bases are lit by a horizon sun, so it has little form to keep.
  [clouds-clear]="--min-cloud-form 4.0"
  [clouds-sunset]="--min-cloud-form 1.4"
)
# HDRI panoramas the scenes use, fetched into hdri-cache/ (gitignored).
HDRIS=("kloofendal_48d_partly_cloudy 2k")

# Shards for SHARD=K/N (#270): shard K < N renders SHARD_SCENES[K-1], the
# last shard every scene no list names, so a new row lands there unless it
# is placed. N is the number of lists plus one (CI's matrix must agree; the
# script refuses any other N but 1). Balanced on lavapipe render times
# (PR #281's ci:full run: 37 rows, ~60 min serial; runners vary ~1.5x). The
# two vista rows, the slowest by far, go to different shards. The last shard
# keeps the five time-of-day rows together, so its own order check sees them
# all (ci-screenshots-merge.sh also re-checks the order over every shard's
# rows), and renders the determinism scenes twice.
SHARD_SCENES=(
  "vista showcase-editor editor-inspector editor-time-of-day terrain physics procedural-village scatter-curves"
  "vista-valley cinematic terrain-forest horizon"
)

shard_k=1
shard_n=1
if [ -n "${SHARD:-}" ]; then
  if ! [[ "$SHARD" =~ ^([1-9][0-9]*)/([1-9][0-9]*)$ ]]; then
    echo "ci-screenshots: SHARD must be K/N, got '$SHARD'" >&2; exit 2
  fi
  shard_k=${BASH_REMATCH[1]}
  shard_n=${BASH_REMATCH[2]}
  if [ "$shard_n" -ne 1 ] && [ "$shard_n" -ne $((${#SHARD_SCENES[@]} + 1)) ]; then
    echo "ci-screenshots: SHARD=$SHARD: N must be 1 or $((${#SHARD_SCENES[@]} + 1)) (the SHARD_SCENES lists plus the rest)" >&2; exit 2
  fi
  if [ "$shard_k" -gt "$shard_n" ]; then
    echo "ci-screenshots: SHARD=$SHARD: K exceeds N" >&2; exit 2
  fi
fi

# A name no row has (a typo, or a removed scene) would silently move nothing.
for list in "${SHARD_SCENES[@]}"; do
  for want in $list; do
    found=0
    for row in "${SCENE_TABLE[@]}"; do
      [ "${row%%|*}" = "$want" ] && { found=1; break; }
    done
    [ "$found" -eq 1 ] || { echo "ci-screenshots: SHARD_SCENES names '$want', which is not a scene" >&2; exit 2; }
  done
done

# The shard (1-based) a scene belongs to when there are several.
shard_of() {
  local i
  for i in "${!SHARD_SCENES[@]}"; do
    case " ${SHARD_SCENES[$i]} " in *" $1 "*) echo $((i + 1)); return ;; esac
  done
  echo $((${#SHARD_SCENES[@]} + 1))
}

selected() {
  if [ "$shard_n" -gt 1 ] && [ "$(shard_of "$1")" -ne "$shard_k" ]; then
    return 1
  fi
  [ -z "${SCENES:-}" ] && return 0
  case " $SCENES " in *" $1 "*) return 0 ;; esac
  return 1
}

# --list: the selected scene names, one per line (CI's Capture checks expect
# a results.tsv row for each).
if [ "${1:-}" = --list ]; then
  for row in "${SCENE_TABLE[@]}"; do
    name=${row%%|*}
    if selected "$name"; then echo "$name"; fi
  done
  exit 0
fi

die() { echo "ci-screenshots: $*" >&2; exit 2; }

[ -x "$GAME" ] || die "game binary not found or not executable: $GAME"
command -v xvfb-run >/dev/null || die "xvfb-run not found (apt install xvfb)"
command -v python3 >/dev/null || die "python3 not found"
if [ -z "${VK_ICD_FILENAMES:-}" ]; then
  icd="$(find /usr/share/vulkan/icd.d -name 'lvp_icd*.json' 2>/dev/null | sort | head -n1)"
  [ -n "$icd" ] || die "no lavapipe ICD in /usr/share/vulkan/icd.d (apt install mesa-vulkan-drivers)"
  export VK_ICD_FILENAMES="$icd"
fi
mkdir -p "$OUT" || die "cannot create $OUT"
# A download failure is not fatal: the HDRI scene then renders the procedural
# sky and its log says why.
for hdri in "${HDRIS[@]}"; do
  # shellcheck disable=SC2086 # "<id> <resolution>"
  "$ROOT/scripts/fetch-hdri.sh" $hdri >/dev/null || echo "::warning::could not fetch HDRI $hdri"
done

# The last $2 lines of log $1 without the line libc++'s libunwind prints for
# every function lavapipe's LLVM JIT registers (hundreds per run; they would
# push everything useful out of the tail).
log_tail() {
  grep -v -e '__unw_add_dynamic_fde' "$1" | tail -n "$2"
}

# PPM width from the header the engine writes ("P6\n<w> <h>\n255\n").
ppm_width() {
  local magic w _
  { read -r magic && read -r w _; } <"$1" || return 1
  [ "$magic" = "P6" ] || return 1
  printf '%s' "$w"
}

results="$OUT/results.tsv"
summary="$OUT/summary.md"
: >"$results"
: >"$OUT/luma.tsv"
{
  echo "## Screenshots"
  echo
  echo "Rendered on lavapipe under Xvfb (\`scripts/ci-screenshots.sh\`, ${TIMEOUT} s timeout per scene unless a scene sets more)."
  echo
  echo "| Scene | Result | Time | Setup |"
  echo "|---|---|---|---|"
} >"$summary"
failures=""
failed=0

# gi-room-off's scene: gi_room.json with GI off (@OUT@ in a row's
# environment names OUT_DIR).
if selected gi-room-off; then
  python3 - "$ROOT/assets/scenes/gi_room.json" "$OUT/gi_room_off.json" <<'PY' || die "gi_room_off.json"
import json, sys
scene = json.load(open(sys.argv[1]))
scene["render_settings"]["gi"]["enabled"] = False
json.dump(scene, open(sys.argv[2], "w"), indent=2)
PY
fi

for row in "${SCENE_TABLE[@]}"; do
  IFS='|' read -r name frames scene_env description manifest <<<"$row"
  selected "$name" || continue
  scene_env=${scene_env//@OUT@/$OUT}
  if [ -n "$manifest" ] &&
     ! python3 "$ROOT/scripts/fetch-polyhaven.py" --check "$ROOT/$manifest" >"$OUT/$name.log" 2>&1; then
    echo "::warning title=Screenshot $name skipped::assets of $manifest not fetched (scripts/fetch-polyhaven.py)"
    printf '%s\t%s\t%s\t%s\t\n' "$name" "skipped (assets not fetched)" 0 "$description" >>"$results"
    echo "| \`$name\` | skipped: assets not fetched | 0 s | \`$scene_env\` |" >>"$summary"
    continue
  fi
  row_timeout="$TIMEOUT"
  for kv in $scene_env; do
    case "$kv" in SCENE_TIMEOUT=*) row_timeout="${kv#SCENE_TIMEOUT=}" ;; esac
  done
  ppm="$OUT/$name.ppm"
  png="$OUT/$name.png"
  log="$OUT/$name.log"
  rm -f "$ppm" "$png"
  echo "::group::scene $name ($frames frames${scene_env:+, $scene_env})"
  start=$SECONDS
  # shellcheck disable=SC2086 # scene_env is a list of VAR=value words
  xvfb-run -a -s "-screen 0 1920x1080x24" \
    env SDL_VIDEO_DRIVER=x11 QUAT_NO_AUDIO=1 QUAT_NO_VSYNC=1 QUAT_NON_FINITE_CHECK=1 \
        QUAT_MAX_FRAMES="$frames" QUAT_FIXED_DT="$CAPTURE_DT" QUAT_SCREENSHOT="$ppm" $scene_env \
    timeout --kill-after=15 "$row_timeout" "$GAME" >"$log" 2>&1
  code=$?
  elapsed=$((SECONDS - start))
  log_tail "$log" 20
  echo "::endgroup::"

  if [ "$code" -eq 124 ] || [ "$code" -eq 137 ]; then
    status="timed out"
  elif [ "$code" -ne 0 ]; then
    status="crashed (exit $code)"
  elif [ ! -s "$ppm" ]; then
    status="no image"
  else
    status="ok"
    # scripts/check_capture.py: no exact-black block (a NaN/Inf spreading
    # through the HDR chain) and, for editor scenes, the editor UI really
    # drawn (not blank, uniform or a 3D view without ImGui).
    check_args=()
    [[ "$name" == *editor* ]] && check_args=(--editor)
    # Per-scene look checks (exposure, glow, snow caps, horizon bands) are
    # look targets now: tests/looks/<scene>.json, run over the merged shards
    # by scripts/ci-look-targets.sh (ROADMAP S10). CAPTURE_CHECKS below is
    # the legacy per-scene flag list, kept until its rows become targets.
    # shellcheck disable=SC2206 # the checks are option words
    [ -n "${CAPTURE_CHECKS[$name]:-}" ] && check_args+=(${CAPTURE_CHECKS[$name]})
    if ! python3 "$ROOT/scripts/check_capture.py" --print-mean "${check_args[@]}" "$ppm" \
        >>"$log" 2>&1; then
      status="bad capture: $(grep '^check_capture:' "$log" | tail -n1 | sed 's/^[^:]*: [^:]*: //')"
    fi
    # Mean luma per row for the time-of-day order check after the loop.
    mean="$(grep '^mean_luma ' "$log" | tail -n1 | cut -d' ' -f2)"
    [ -n "$mean" ] && printf '%s\t%s\n' "$name" "$mean" >>"$OUT/luma.tsv"
    width="$(ppm_width "$ppm")" || width=0
    factor=1
    # Editor captures stay at full size: halved, the panels' text is
    # unreadable. The window is a fixed 1280x720 for now.
    # TODO(E8, #52): once it lands, render the editor row with E8's startup
    # hooks (QUAT_WINDOW_SIZE=1600x900, QUAT_EDITOR_LAYOUT=default, or its
    # scripts/editor-screenshots.sh) instead of the default window.
    [[ "$name" != *editor* ]] && [ "$width" -ge 1280 ] && factor=2
    if ! python3 "$ROOT/scripts/ppm_to_png.py" "$ppm" "$png" --downscale "$factor" >>"$log" 2>&1; then
      status="no image (PPM conversion failed)"
    fi
    case " ${KEEP_PPM:-} " in *" $name "*) ;; *) rm -f "$ppm" ;; esac
  fi

  # QUAT_NON_FINITE_CHECK=1: the engine logs when its bloom / TAA guards had
  # to replace NaN/Inf values (a source upstream to fix, issue #45).
  if grep -q '^\[warn\] non-finite' "$log"; then
    echo "::warning title=Non-finite values in $name::$(grep -m1 '^\[warn\] non-finite' "$log")"
  fi
  printf '%s\t%s\t%s\t%s\t%s\n' "$name" "$status" "$elapsed" "$description" "$row_timeout" >>"$results"
  if [ "$status" != "ok" ]; then
    failed=1
    echo "::error title=Screenshot $name::$status after ${elapsed} s (log: $name.log)"
    failures+=$'\n'"<details><summary><code>$name</code>: $status — last 40 log lines</summary>"$'\n\n```\n'
    # A fence inside the log would end the code block early.
    # shellcheck disable=SC2016
    failures+="$(log_tail "$log" 40 | sed 's/```/` ` `/g')"
    failures+=$'\n```\n</details>\n'
  fi
  echo "| \`$name\` | $status | ${elapsed} s | \`${scene_env:-(defaults)}\` |" >>"$summary"
done

# #211: the day must read as a day across rows (noon > sunrise, sunset >= twilight > night
# in mean luma; scripts/check_capture_order.py, calibrated in
# tests/scripts/check_capture_test.py). A failure is a bad capture of its own.
if ! order_reason="$(python3 "$ROOT/scripts/check_capture_order.py" "$OUT/luma.tsv" 2>&1)"; then
  status="bad capture: ${order_reason#check_capture_order: }"
  printf '%s\t%s\t%s\t%s\n' "time-of-day-order" "$status" 0 \
    "Mean luma must order noon > sunrise, sunset >= twilight > night" >>"$results"
  echo "::error title=Screenshot time-of-day-order::$status"
  echo "| \`time-of-day-order\` | $status | 0 s | — |" >>"$summary"
  failed=1
fi

[ -n "$failures" ] && printf '%s\n' "$failures" >>"$summary"
[ -n "${GITHUB_STEP_SUMMARY:-}" ] && cat "$summary" >>"$GITHUB_STEP_SUMMARY"
exit "$failed"
