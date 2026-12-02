"""The CI screenshot table as scripts/ci-screenshots.sh held it before the
one-file-per-row layout (#369), frozen at master 76025069 (after #322 moved
the per-scene `case` checks into look targets): SCENE_TABLE, CAPTURE_CHECKS,
the editor rule, SHARD_SCENES and HDRIS, copied verbatim. screenshot_rows_migration_test.py proves the
row files reproduce it. Do not edit; delete it with that test (see there).
"""
# flake8: noqa: E501  (the rows are copied verbatim)

SCENE_TABLE = [
    "showcase-editor|30|QUAT_WINDOW_SIZE=1600x900 QUAT_EDITOR_LAYOUT=default|Showcase scene with the editor UI (1600x900)",
    "editor-inspector|30|QUAT_WINDOW_SIZE=1600x900 QUAT_EDITOR_LAYOUT=default QUAT_EDITOR_SELECT=metal_sphere|Editor with an entity selected (Inspector)",
    "showcase|30|QUAT_NO_UI=1|Showcase scene, no UI",
    "terrain|90|QUAT_NO_UI=1 QUAT_TERRAIN=1|Showcase + GPU-generated terrain tile",
    "physics|90|QUAT_NO_UI=1 QUAT_PHYSICS=1|Physics demo (Jolt) after 6 simulated seconds (90 frames)",
    "cinematic|16|SCENE_TIMEOUT=900 QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_WINDOW_SIZE=960x540 QUAT_SCENE=assets/scenes/cinematic_forest.json|Cinematic forest clearing at golden hour (CC0 Poly Haven assets), hero camera|assets/showcase/cinematic/assets.json",
    "sunrise|30|QUAT_NO_UI=1 QUAT_TIME=2026-06-21T06:10:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0|World clock: Paris, June solstice, 06:10 (sun 2.5° up, north-east)",
    "noon|30|QUAT_NO_UI=1 QUAT_TIME=2026-06-21T13:52:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0|World clock: Paris, June solstice, solar noon (sun 64.6° up, south)",
    "sunset|30|QUAT_NO_UI=1 QUAT_TIME=2026-06-21T21:35:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0|World clock: Paris, June solstice, 21:35 (sun 2.5° up, north-west)",
    "twilight|30|QUAT_NO_UI=1 QUAT_TIME=2026-06-21T22:30:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0|World clock: Paris, June solstice, 22:30 (civil twilight, sun 4.8° down; half moon 27° up)",
    "night|30|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/mountain_forest.json QUAT_TIME=2026-12-09T23:00:00+01:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0|World clock: Paris, 2026-12-09 23:00, moonless night (new moon below the horizon) over the mountain scene: stars, night-sky ground",
    "editor-time-of-day|30|QUAT_WINDOW_SIZE=1600x900 QUAT_EDITOR_LAYOUT=default QUAT_EDITOR_SELECT=world_clock QUAT_TIME=2026-06-21T21:35:00+02:00 QUAT_TIME_SCALE=0|Editor: the world clock in the Inspector at sunset",
    "showcase-hdri|40|QUAT_NO_UI=1 QUAT_HDRI=hdri-cache/kloofendal_48d_partly_cloudy_2k.hdr|Showcase lit by a CC0 Poly Haven HDRI (R21: HDRI IBL, its sun as the shadowed light, SSR)",
    "mountain-forest|30|QUAT_NO_UI=1 QUAT_DEMO=mountain|Mountain + forest showcase: terrain, scattered trees and rocks, GPU grass",
    "clouds-clear|40|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/sky_clouds.json QUAT_WEATHER=clear|Clouds v2: clear sky, fair-weather cumuli under cirrus",
    "clouds-cumulus|40|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/sky_clouds.json QUAT_WEATHER=cumulus|Clouds v2: a cumulus field",
    "clouds-overcast|40|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/sky_clouds.json QUAT_WEATHER=overcast|Clouds v2: overcast stratocumulus deck",
    "clouds-sunset|40|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/sky_clouds.json QUAT_WEATHER=cumulus QUAT_TIME=2026-06-21T21:35:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0|Clouds v2: cumulus at sunset (world clock)",
    "clouds-inside-layer|40|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/sky_clouds_inside.json QUAT_WEATHER=overcast|Clouds v2: inside the top of an overcast stratocumulus deck (camera at 2.15 km)",
    "foggy-valley|30|QUAT_NO_UI=1 QUAT_DEMO=mountain QUAT_WEATHER=valley_fog QUAT_TIME=2026-06-21T07:10:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0|Volumetric fog: a foggy valley in the mountain scene at sunrise",
    "vista-haze-noon|40|SCENE_TIMEOUT=600 QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/vista_haze.json QUAT_TIME=2026-06-21T13:30:00+02:00 QUAT_LATLON=46.55,7.98 QUAT_TIME_SCALE=0|Aerial perspective: open ranges receding into blue haze at midday under a cumulus deck 1 km above the camera, valley mist",
    "vista-haze-sunset|40|SCENE_TIMEOUT=600 QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/vista_haze.json QUAT_TIME=2026-06-21T21:05:00+02:00 QUAT_LATLON=46.55,7.98 QUAT_TIME_SCALE=0|Aerial perspective at sunset: warm haze toward the sun, layered ridges, cumulus above",
    "ocean-afternoon|40|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/ocean.json QUAT_TIME=2026-06-21T17:00:00+00:00 QUAT_LATLON=36.5,-10.0 QUAT_TIME_SCALE=0|FFT ocean (R16.1): a wind sea in the afternoon, sun glitter, a sea stack and a boulder",
    "ocean-coast|40|SCENE_TIMEOUT=600 QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/ocean_coast.json QUAT_TIME=2026-06-21T17:00:00+00:00 QUAT_LATLON=36.5,-10.0 QUAT_TIME_SCALE=0|FFT ocean (R16.1) meeting terrain: grassy slopes, cliffs and a beach over depth colour and surf",
    "ocean-sunset|40|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/ocean.json QUAT_TIME=2026-06-21T19:30:00+00:00 QUAT_LATLON=36.5,-10.0 QUAT_TIME_SCALE=0|FFT ocean (R16.1) at sunset: the glitter path to the low sun",
    "terrain-materials|40|QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_SCENE=assets/scenes/terrain_materials.json|Terrain materials (R26.1): meadow valley floor, scree and rock flanks, snow above the snowline, dirt in wet gullies, side-lit to show the normal detail; GPU grass",
    "terrain-forest|30|SCENE_TIMEOUT=900 QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_WINDOW_SIZE=960x540 QUAT_SCENE=assets/scenes/terrain_forest.json|Fir forest on forest-floor terrain (R26.1 + hashed alpha foliage R26.3)|assets/showcase/cinematic/assets.json",
    "gi-room|40|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/gi_room.json|Global illumination (R15.1): a low sun through the skylight lights the red wall, whose bounced light tints the floor and the room red; corners the sky cannot see darken (probe volume + voxel tracer)",
    "gi-room-off|40|QUAT_NO_UI=1 QUAT_SCENE=@OUT@/gi_room_off.json|gi-room with GI off (the same scene, gi.enabled false): the flat ambient GI replaces, for a GI-off vs GI-on comparison",
    "rain-third-person|30|QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_SCENE=assets/scenes/rain_porch.json|Rain (R13.2): streaks, splashes and rippling puddles on the path; the roofed porch stays dry (rain-occlusion map)",
    "snowfall|30|QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_SCENE=assets/scenes/snowfall.json|Snowfall (R13.2): tumbling flakes and snow puffs; no snow under the porch roof",
    "storm-lightning|30|QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_SCENE=assets/scenes/storm.json QUAT_STRIKE=30:3|Storm (R13.2): downpour in a gale, haze and far rain sheets, a lightning bolt and its flash (seed 3, frame 30)",
    "procedural-village|24|QUAT_NO_UI=1 QUAT_DEMO=village|Runtime geometry (R23.2): swept garden wall, straight-skeleton gable / hip / spire roofs, extruded walls, seeded stones",
    "horizon|60|SCENE_TIMEOUT=600 QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_SCENE=assets/scenes/terrain_horizon.json|Streamed terrain with the CDLOD far field to the geometric horizon on a curved planet, from 1.7 km up (R27.2)",
    "terrain-edits|40|QUAT_NO_UI=1 QUAT_SCENE=assets/scenes/terrain_edits.json|Terrain edits: flattened plinth, painted path and garden, grass mask over the slope fade",
    "season-spring|30|QUAT_NO_UI=1 QUAT_DEMO=mountain QUAT_WINDOW_SIZE=960x540 QUAT_TIME=2026-06-21T11:00:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0 QUAT_SEASON=spring QUAT_SEASON_SEED=29|Seasons: mid-spring (5 May; sun 43° up, south-east) under an overcast sky: fresh green grass and leaves, wet ground and puddles after rain",
    "season-summer|30|QUAT_NO_UI=1 QUAT_DEMO=mountain QUAT_WINDOW_SIZE=960x540 QUAT_TIME=2026-06-21T11:00:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0 QUAT_SEASON=summer QUAT_SEASON_SEED=29|Seasons: midsummer (7 August; sun 42° up, south-east) under a clear sky: full green canopies, dry ground",
    "season-autumn|30|QUAT_NO_UI=1 QUAT_DEMO=mountain QUAT_WINDOW_SIZE=960x540 QUAT_TIME=2026-06-21T11:00:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0 QUAT_SEASON=autumn QUAT_SEASON_SEED=29|Seasons: mid-autumn (7 November; sun 16° up, south-east): russet oaks, golden birches, thinning canopies, grass drying to straw, a shower falling (R13.2) from a mostly cloudy sky (#246) on wet ground and puddles",
    "season-winter|30|QUAT_NO_UI=1 QUAT_DEMO=mountain QUAT_WINDOW_SIZE=960x540 QUAT_TIME=2026-06-21T11:00:00+02:00 QUAT_LATLON=48.8566,2.3522 QUAT_TIME_SCALE=0 QUAT_SEASON=winter QUAT_SEASON_SEED=29|Seasons: mid-winter (4 February; sun 13° up, south-east): bare deciduous trees, dormant straw grass, light snow falling (R13.2) from a mostly cloudy sky (#246) on lying snow",
    "follow-wall|30|QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_SCENE=assets/scenes/follow_wall.json|Third-person follow rig (G15.2): its desired spot is behind the wall, so collision pulls it in over the player's shoulder",
    "scatter-curves|30|QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_SCENE=assets/scenes/scatter_curves.json|Scatter along a garden path: hedge row with a gate gap, flower bands with a mask cut-out, brushed wildflowers, moss on a wall (R9.5)",
    "morph-birds|30|QUAT_NO_UI=1 QUAT_PLAY=1 QUAT_GAME_CAMERA=1 QUAT_SCENE=assets/scenes/morph_birds.json|Morph targets (#302): three birds flapping, their wings bent by two morph targets on the GPU (down, mid-stroke, up)",
    "vista|260|SCENE_TIMEOUT=1200 QUAT_NO_UI=1 QUAT_DEMO=vista QUAT_CAMERA=vista QUAT_WINDOW_SIZE=1280x720|Vista terrain (R27): aerial, ~1500 m above a valley, looking at an eroded range",
    "vista-valley|260|SCENE_TIMEOUT=1200 QUAT_NO_UI=1 QUAT_DEMO=vista QUAT_CAMERA=vista-valley QUAT_WINDOW_SIZE=1280x720|Vista terrain (R27): from the valley floor toward the range",
]

CAPTURE_CHECKS = {
    "mountain-forest": "--near-white 0.35,0.33,0.66,0.52,0.015",
    "gi-room": "--red-excess 0.10,0.72,0.28,0.85,10",
    "follow-wall": "--min-ground-luma 40",
    "season-spring": "--standing-water 0.0,0.80,0.36,0.98,0.25",
    "night": "--min-sky-low-luma 4",
    "clouds-overcast": "--max-blue-sky-share 0.10",
    "clouds-cumulus": "--min-cloud-form 4.7",
    "clouds-clear": "--min-cloud-form 4.0",
    "clouds-sunset": "--min-cloud-form 1.4",
}

HDRIS = ["kloofendal_48d_partly_cloudy 2k"]

SHARD_SCENES = [
    "vista showcase-editor editor-inspector editor-time-of-day terrain physics procedural-village scatter-curves",
    "vista-valley cinematic terrain-forest horizon",
]
