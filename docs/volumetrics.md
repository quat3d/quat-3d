# Volumetrics: clouds, aerial perspective and fog

ROADMAP **R13.4** (volumetric clouds v2) and **R13.3** (aerial perspective,
froxel fog, fog volumes). Everything here runs on the GPU as compute passes
in the render graph, between the lighting pass and the transparents:

```
lighting ──▶ aerial_perspective ──▶ cloud_march ──▶ cloud_temporal ──┐
             (32x32x32 froxels)     (¼ resolution)  (reprojection)   │
         ──▶ fog_scatter ──▶ fog_integrate ─────────────────────────┤
             (160x90x64 froxels, temporal)                          ▼
                                                              atmospherics (composite)
```

`VolumetricsRuntime` (`src/app/volumetrics_runtime.cpp`) builds the frame's
inputs (settings, weather, world clock, fog volumes) and declares the passes;
`FrameRenderer::add_volumetrics` (`src/app/frame_volumetrics.cpp`) is the
one call in the frame graph.

**Units.** The aerial perspective volume, the cloud images and the fog's
scattering volume are RGBA16F and are stored in the HDR's pre-exposed units
(R22.2.1's pre-exposure, as the lighting pass writes them): a moonlit sky is
~1e-6 of the daylight scale, and unexposed it would fall below fp16's normal
range (6e-5), or its smallest subnormal (6e-8) for the fog's scattering
coefficient times radiance. Their temporal histories (clouds, fog) are kept
in last frame's units and multiplied by this frame's pre-exposure over last
frame's before the blend, as TAA does, so an exposure change takes effect at
once. `VolumetricsFrame::pre_exposure` / `previous_pre_exposure` carry it in.

## Clouds v2

The model is Schneider's **Nubis** (Horizon Zero Dawn, SIGGRAPH 2015 / 2017)
lit the **Frostbite** way (Hillaire, SIGGRAPH 2016):

- **Noise** (`lib/cloud_noise.slang`), baked once by compute at startup
  (`CloudNoisePass`): a 128³ base volume (Perlin-Worley in r, Worley fBm in
  gba), a 32³ detail volume (Worley fBm) with a box-filtered mip chain
  (`cloud_noise_mip.slang`), a 128² curl-noise texture and a 512²
  weather-noise texture. The lattices use an integer hash (pcg3d), so the
  CPU mirror (`src/renderer/cloud_noise.cpp`) bakes the same texels and
  mips; tests compare them.
- **Shape** (`lib/clouds.slang`): coverage, cloud type (stratus,
  stratocumulus, cumulus) and precipitation come from the weather
  (`weather.cloud_cover`, `weather.precipitation`) and the `clouds` render
  settings. The weather noise varies them over the world. Coverage carves
  the base shape, scaled with height by a per-type gradient (GPU Pro 7 /
  Nubis 2017): every cloud has a flat base, then fades over the top of its
  layer (stratus: the bottom fifth of the shell; stratocumulus: about half;
  cumulus: nearly all of it), so only the strongest noise cores tower.
  Precipitation deepens every type toward the full shell (nimbostratus,
  cumulonimbus) and makes every cloud denser; the two-stream multiple
  scattering lights even such a deck's base dark grey (#341). What survives is renormalised, so cores are optically
  thick (dark bases) whatever the coverage. Curl-distorted detail (Worley
  cells of 195-780 m at the default size) erodes the shape in its own units
  before the renormalisation, so it carves billows into the surface (wisps
  at the base, billows at the top); the carve is lifted to make up for the
  erosion (`CLOUD_EROSION_LIFT`, calibrated so a coverage covers master's
  fraction of the sky within ~10 %). The detail is read
  at the mip level its sample's
  footprint covers (the cone of a cloud texel at that distance; a light
  march or shadow step's length), so distant erosion is the filtered noise
  rather than an aliased point sample that the temporal pass would average
  away. A closing sky turns toward
  layered cloud; rain clouds are thicker. A thin **cirrus** layer sits at
  `cirrus_altitude_km`, lit by the single scattering a slab transmits
  (Chandrasekhar 1960: light above, viewer below).
- **Light**: energy-conserving integration of each step, a dual-lobe
  Henyey-Greenstein phase function for the single scattering of each
  light's direct beam, and multiple scattering by the two-stream
  approximation (#341; the form of Stephens' eq. 15.20b, AT622 notes
  sec. 15, with the Eddington gamma1 of Toon et al. 1989, Table 1): a
  non-absorbing slab of optical depth tau passes T = 1 / (1 + gamma tau)
  of the light, with the Eddington closure's gamma = 3 (1 - g) / 4
  (Meador & Weaver 1980; Toon et al. 1989, Table 1; g = 0.85, water
  droplets), whose thick-slab limit is the diffusion limit (Stephens'
  hemispheric (1 - g) / 2 let 1.5x that through and left fair-weather
  cumulus flat). Inside the cloud the two streams of that solution
  (Example 15.3; the depth toward the light from the light march, the
  depth beyond the sample from four cheap samples away from it) less the
  direct beam light the cloud, each seen as F / pi by a viewer it travels
  toward: the reflected stream makes the lit sides of thick clouds white,
  and the shaded sides get the transmitted light. The coverage carve's
  renormalised density reaches the core two thirds of the way across the
  surviving band (`CLOUD_EDGE_GAIN` 1.5), so cumulus have thick cores and
  crisp edges. The diffuse light is weighted by
  Nubis 2017's
  in-scatter probability's depth term (low at thin edges and in crevices;
  its vertical term is left out, as the ambient's column transmittance
  already darkens the bases). It replaced Wrenninge's octaves, whose
  smallest depth scale (1/4) let nothing through past tau ~ 25: thick
  decks rendered black, cumulus bases dark, and clouds lit by the night
  sky alone black (#343). The **ambient** comes from the sky above and the ground below,
  each through the cloud between the sample and the layer's top or base
  (three stratified cheap density samples up and three down give the
  optical depths, and the two-stream transmittance the share of the
  diffuse light that crosses them): tops see the sky, bases see the
  ground. The ground is
  Lambertian, lit by the sun through the layer's shadow and by the sky
  through the column above it, spread by the coverage to the area mean a
  broken field gives; its albedo is vegetated land, mixed toward the
  surface layers' snow by the weather's snow cover, so cloud bases over a
  snowfield are bright and white. The **sun and the moon** (R22.1
  `SkyState`, when the scene has a world clock) each light the clouds
  through the atmosphere's transmittance LUT with their own irradiance, so
  sunsets redden and a full moon lights the clouds at night.
- **Rendering**: the march runs at a quarter of the pixels (half width x
  half height) with adaptive steps (coarse through empty space, fine in a
  cloud) and a per-frame jittered start (a spatially white per-texel value
  advanced along the golden-ratio sequence each frame, Roberts 2018:
  interleaved gradient noise's row structure printed stripes on a smooth
  cloud seen at a grazing angle, which the history clamp kept); the
  temporal pass reprojects last
  frame's result through the camera motion and the wind drift and blends,
  so a still view converges to a clean image. The composite upsamples it
  over the lit image (the sun's disc is dimmed by the real transmittance)
  with the aerial perspective in front of the clouds. Seen from below the
  layer, that air is in the layer's shadow: its light is scaled by the
  sun's area-mean transmittance through the layer above it (#246), so a
  closed deck reads grey rather than veiled in clear-sky blue (the IBL bake
  does the same). The upsample is
  depth-aware (`lib/cloud_upsample.slang`, #157): each cloud texel stores
  the scene distance its march stopped at (the open sky, or the farthest
  surface of its 2x2 block) as its depth class, and a full-resolution pixel
  takes only the bilinear taps of its own class (joint bilateral, Kopf et
  al. 2007), else the nearest texel of its class in the 3x3 around it. A
  silhouette against a cloud is therefore not outlined by texels that
  marched to the mountain (no cloud). The temporal pass weights its four
  bilinear history taps the same way (a lookup half a texel from a
  silhouette takes the matching texel alone) and rejects the history when
  none matches, so a moving silhouette leaves no trail. The march starts at
  the camera's altitude (at least the sky's 200 m view height), so a camera
  in the layer is surrounded by cloud and one above it looks down on the
  tops.
- **Shadows**: with a weather in the scene, the cloud shadow map (R13.1)
  integrates the same clouds, so shadows sit under the visible clouds.
- **Reflections and ambient**: the dynamic IBL probe bakes the same layer
  (per texel, with the aerial perspective from the transmittance LUT), and
  refreshes when the layer changes or has drifted 150 m.

### Settings (`clouds` group)

| Field | Default | Meaning |
|---|---|---|
| `enabled` | true | Draw the clouds |
| `coverage` | 0.42 | Covered fraction (the weather's `cloud_cover` replaces it) |
| `density` | 24 /km | Extinction at full density |
| `bottom_km`, `thickness_km` | 1.5, 2.5 | The cloud layer |
| `size_km` | 10 | Base feature size |
| `detail` | 0.5 | Edge erosion |
| `type` | 0.8 | 0 stratus, 0.5 stratocumulus, 1 cumulus |
| `cirrus_coverage`, `cirrus_altitude_km`, `cirrus_opacity` | 0.35, 9, 0.35 | Cirrus layer |
| `march_steps` | 48 | Samples of a vertical ray (twice as many at the horizon) |
| `wind_speed`, `wind_dir_deg` | 12, 35 | Drift without a weather (the weather's wind drives it otherwise) |
| `shadows` | true | Cloud shadows (with a weather) |

`QUAT_WEATHER=<clear | cumulus | overcast | rain | valley_fog>` starts the
game with a weather preset (the CI screenshot rows use it).

## Aerial perspective

Hillaire 2020's camera-frustum volume (`atmos_aerial.slang`): in-scattering
and transmittance of the atmosphere integrated along 32x32 view rays into 32
slices up to 96 km (quadratic spacing), for the sun and the moon. Opaque,
transparent and particle surfaces take the haze in front of them at their
distance; the clouds at their transmittance-weighted depth. The sky already
holds its own.

### At range (R27.4)

What makes distant ranges recede layer by layer into blue haze, from the
ground or from a camera kilometres up:

- **The camera's altitude.** The volume and the sky-view LUT integrate from
  the camera's own altitude over the curved planet: its world height plus
  `atmosphere.world_origin_altitude_m` (default 200 m, so world height 0 sits
  where the sky was evaluated before). Each sample sees the sun and the moon
  at its own zenith angle (Hillaire 2020's `IntegrateScatteredLuminance`), so
  long rays from altitude stay correct. The sky-view LUT maps its horizon
  from that height too (Hillaire's `ZenithHorizonAngle`), and every
  consumer (lighting, clouds, the IBL probe, the stars' horizon) samples it
  with the radius it was computed from (`AtmospherePass::skyview_radius_km`;
  the LUT's alpha holds #127's storage scale). The mapping used to sit at
  179.5°, where every ground ray read the nadir row; from a camera
  kilometres up that showed as a flat tan band past the terrain's edge.
  Below the horizon, the land is the medium's `ground_albedo`, lit by the
  sun and the sky irradiance LUT (#127) and seen through the haze to it.
  The sky irradiance LUT is rebaked with the medium. In twilight the
  horizon glows above the ground (the air far along the ray still sees the
  sun). Each sky-view step is lit by its exact fraction outside the planet's
  shadow (a cylinder behind the planet for parallel light), and rays to
  space step quadratically (Hillaire's reference march): near-horizon rays
  run ~1000 km and the shadow's edge crosses them at sunset, which midpoint
  visibility on uniform steps aliased (17 % off at 64 steps). The distant
  ground is lit at the sun's zenith where the ray lands.
- **The height fog on the curved planet (#222).** The analytic fog on long
  rays (sky pixels, to the horizon and past it) and the AP march's fog take
  the ray's height on the curved planet: a ray that leaves a high camera
  below level bottoms out at its tangent point and climbs out of the layer.
  On a flat world it ran ever deeper into the fog, which drew an opaque band
  between level and the true horizon. Only the part of a ray inside the
  layer is marched (its curved height below base + 12 / falloff). It is
  split into segments as long as the arc's sag allows (falloff L^2 / 8R <=
  2 %: ~20 km for a 400 m scale height), each integrated exactly along the
  chord between its ends' heights and lit where it lies: the sun's
  transmittance at the segment's radius and its own sun zenith
  (Henyey-Greenstein phase, the fog's anisotropy). The fog's onset, where
  the air in front of it is sampled, comes from the same march. On sky
  pixels the result is a function of the view direction alone and linear in
  the sky behind it (`sky T + F`), so `sky_fog_main` evaluates it once per
  4x4 pixels into an RGBA16F image that the composite samples bilinearly.
  Opaque pixels without the aerial perspective, the transparents and the
  particles march per pixel (their spans end at a nearby surface).
  CI guards the horizon: `scripts/check_capture.py --max-horizon-step` on the
  vista rows (the sky just above the land's far edge brightens smoothly; a
  band composited over it is a step).
- **The medium is a setting.** The `atmosphere` render-settings group scales
  Earth's Rayleigh, Mie and ozone coefficients and sets the scale heights and
  the Mie anisotropy (table below). Every LUT and the volume take it as an
  `AtmosphereMedium`. A change rebakes the transmittance and
  multiple-scattering LUTs in the graph, ahead of the sky view, on the next
  frame. It is in `render.settings.*`, `environment.get` / `environment.set`
  and quat-mcp's `render_settings_set` / `environment_set`, all range-checked.
- **Height fog in the same march.** The exponential height fog (`fog`
  group) is a medium of the volume's march. Each step takes its exact
  optical depth (`height_fog_optical_depth`: closed form, split at the base
  height). The fog is lit exactly as the froxel fog lights it: the scene's
  directional light through the transmittance LUT (here at each sample's
  altitude) with the Henyey-Greenstein phase, plus the irradiance cube's
  ambient, converted to the volume's units. The volume holds it from the
  froxel grid's range on (from 0 without the grid), so near fog keeps its CSM
  shafts and local volumes and no distance counts twice. Sky pixels take the
  closed-form fog, because the sky-view LUT holds the air but not the fog.
  They take it before the clouds, which carry the fog in front of them
  through the volume: `(sky T + S) T_c + L_c`.
- **Range.** Slices run quadratically to 96 km, well past R27.2's 30 km far
  ring. Past the last slice its value holds.
- **Everything that composites.** `lib/media.slang` is the one description
  of the media in front of a surface (`MediaFrame`, `media_in_front`), and
  three passes use it:
  - the composite, for opaque pixels and the sky;
  - the transparent pass: blended surfaces take `L T + S`; glass takes the
    media only on the light it sends itself, because the background it
    refracts is already hazed;
  - the particles, per vertex as Hillaire suggests: alpha particles take
    `L T + S`, additive ones only `L T`.
  The clouds sample the volume at their depth, as before.
- **Night.** The moon's light (R22.1 `SkyState`) scatters in the volume like
  the sun's, so moonlit valleys keep a faint haze. #127's night-sky floor
  joins it when #127 lands (its sky-view push carries it).

Cost: the volume is one 32x32 dispatch of 64 steps whatever the resolution.
On lavapipe (4 vCPU Xeon @ 2.1 GHz) it takes 1.1 ms without height fog and
1.7 ms with it (median of 12, submit and wait included). On a current GPU
that is a few hundredths of a millisecond (Hillaire 2020 reports 0.04 ms).
Transparents and particles add trilinear fetches per fragment or vertex.
The sky-view LUT (192x108, 32 steps) is recomputed when the camera's
altitude changes by 5 m or more, or the sun or the medium changes (Hillaire
recomputes it every frame). A change to the medium's coefficients rebakes
the transmittance and multiple-scattering LUTs once. A change to the Mie
anisotropy does not, because neither LUT depends on it.

CPU reference: `engine/renderer/atmosphere_reference.hpp` integrates the
same air and fog along a ray in double precision. It takes any light field:
the analytic transmittance, or the device's read-back LUTs.

### Settings (`atmosphere` group)

| Field | Default | Meaning |
|---|---|---|
| `aerial_perspective` | true | Haze over surfaces (the clouds always take it) |
| `rayleigh_density` | 1 | Molecular scattering relative to Earth (0..10) |
| `rayleigh_scale_height_km` | 8 | Height over which the air thins by e (1..20) |
| `mie_density` | 1 | Aerosol scattering and absorption relative to Earth: turbidity (0..40) |
| `mie_scale_height_km` | 1.2 | Height over which the aerosols thin by e (0.2..10) |
| `mie_anisotropy` | 0.8 | Cornette-Shanks g: the glow around the sun (0..0.95) |
| `ozone_density` | 1 | Ozone absorption relative to Earth (0..5) |
| `ground_albedo_r/g/b` | 0.24, 0.25, 0.21 | The planet surface's albedo: the multiple-scattering ground bounce and the land below the horizon past the rendered terrain. Match it to the far terrain's average. |
| `world_origin_altitude_m` | 200 | Altitude of world height 0 above the planet's surface |

## Volumetric fog

**Froxel fog** (Wronski, SIGGRAPH 2014; Hillaire, SIGGRAPH 2015): a
160x90x64 camera-aligned grid, slices spaced logarithmically to
`fog.max_distance_m`.

- **Media**: an exponential height fog (`fog.density` /m below
  `fog.base_height_m`, thinning by `fog.height_falloff` /m above) plus every
  `FogVolume` entity — a box or ellipsoid placed by its Transform (the unit
  volume scaled into the world) with its own extinction, albedo, soft edges
  and height falloff. In scene files, `scene.*` remote calls, Lua and the
  editor it is the `fog_volume` component: `shape` (`box` / `ellipsoid`),
  `density` (0..1 /m), `albedo` (rgb), `edge_fade` (0..1) and
  `height_falloff` (0..20). Each frame the volumes whose bounds are in view and
  within `fog.max_distance_m` are kept, nearest first, up to 256, and a
  compute pass bins them into R10.1's clustered grid
  (`fog_volume_cull.slang`): each froxel tests only the volumes whose
  bounding sphere overlaps its cluster. A cluster whose list does not fit
  the index list tests every volume that frame (an overflow marker, never a
  truncated list), and beyond the clusters' far plane, or without a grid,
  a froxel tests the nearest 64.
- **Light**: the directional light through the cascaded shadow map and the
  cloud shadow map (light shafts), the clustered point and spot lights of
  R10.1 (each froxel reads its cluster's list), the sky's ambient (the IBL
  irradiance), with a Henyey-Greenstein phase (`fog.anisotropy`).
- **Filtering**: the sample position is jittered per frame inside each
  froxel and the result reprojected and blended with the previous frame.
- **Integration** front to back with the energy-conserving form; beyond the
  grid's range the same height fog continues in closed form, so distant
  terrain and the horizon fog without a seam.

Extinction is physical: meteorological visibility is about 3.9 / extinction
(0.004 /m ≈ 1 km visibility).

### Settings (`fog` group)

| Field | Default | Meaning |
|---|---|---|
| `enabled` | true | Volumetric fog (volumes + height fog) |
| `density` | 0 /m | Height fog extinction at its base (0 = none) |
| `height_falloff` | 0.02 /m | How fast it thins above the base |
| `base_height_m` | 0 | World height below which it is uniform |
| `albedo` | 0.9 | Scattering / extinction |
| `anisotropy` | 0.6 | Forward scattering |
| `max_distance_m` | 1000 | Range of the froxel grid |

## Performance

Measured on **lavapipe** (Mesa's CPU Vulkan driver, 4 vCPU Xeon @ 2.3 GHz) at
a **1920x1080** render extent, one frame, submission included (median of 4):

| Pass | lavapipe | Expected on a current GPU (approximate) | Basis of the estimate (figures reported in the talks, rounded) |
|---|---|---|---|
| Aerial perspective (32³) | ~5 ms (mostly fixed overhead) | ~0.02-0.05 ms | Hillaire 2020: 0.04 ms (AP LUT) |
| Clouds: march + temporal (960x540) | ~26 ms | ~0.8-1.5 ms | Schneider 2015: 2 ms on PS4 (1/16 res/frame); Hillaire 2016: ~1-2 ms on console at ¼ res |
| Froxel fog: scatter + integrate (160x90x64) | ~16 ms | ~0.3-0.6 ms | Wronski 2014: ~1.1 ms on Xbox One (160x90x64); Hillaire 2015 similar |
| Composite (full res) | ~11 ms | ~0.1-0.2 ms | 6 texture fetches per pixel |
| Sky fog (R27.4, 1/16 res; fog in the AP, sky pixels) | ~6 ms with the AP fog (vista horizon view, 1080p) | ~0.05 ms | ~20 closed-form segments per texel, one LUT fetch each |
| Noise bake (startup, once) | ~1 s | a few ms | |

The sky fog row is `GpuR274Timing.DISABLED_SkyFogMarchOnThisDevice`
(tests/render/volumetric_fog_timing_test.cpp): the frame with the fog minus
without it, so it includes the AP volume's fog. Marched per pixel at full
resolution (64 segments of 6.25 km) the same frame cost ~93 ms.

Lavapipe runs these compute passes 50-200x slower than a desktop GPU; the
ratios between passes are the useful part. The ambient's two column probes
per in-cloud step and the ground light's two 8-sample shadow lookups per
ray did not move the cloud figure measurably (median ~26 ms before and
after). The cloud march scales with
`march_steps` and the covered fraction (empty space is skipped on the cheap
density); the fog with the number of fog volumes and clustered lights per
froxel.

## Tests

- `tests/renderer/cloud_noise_test.cpp`, `cloud_reference_test.cpp` (CPU):
  noise tiling and ranges, GPU bake = CPU bake (a differing texel may only
  round towards a nearby half step, within a bound derived from Vulkan's
  precision table; the detail's mips: each level exactly the integer box
  mean of the device's level above, ties up), exact step integration,
  normalised phase functions, the two-stream term's energy bounds and its
  closed form (the form of Stephens' eq. 15.20b with the Eddington gamma1), a lit slab against its
  closed form, the layer the frame builds.
- `tests/renderer/cloud_ambient_test.cpp` (CPU): the detail's mip level
  follows the footprint, the chain ends in the mean, the ambient's diffuse
  transmittance (1 at an edge, falling, above single scattering), tops see
  the sky and bases the ground, the ground's Lambertian radiance and its
  snow albedo.
- `tests/render/volumetric_clouds_ground_test.cpp`: cumulus bases over snow
  are brighter and less blue than over a black ground.
- `tests/render/volumetric_clouds_silhouette_test.cpp`: a wall in front of a
  cloud deck: the pixels along its silhouette (edge on and inside a 2x2
  block) match the view without the wall (sky side) and without clouds
  (wall side), uncovered sky drops the wall's history, and a history
  lookup half a texel from the edge keeps its class.
  `tests/renderer/cloud_upsample_test.cpp`: the depth classes and the
  class-weighted tap weights.
- `tests/render/volumetric_clouds_test.cpp`: clouds appear where coverage
  puts them, a static camera converges, bit-identical runs (fixed dt),
  coverage / overcast ordering.
- `tests/render/volumetric_fog_test.cpp`: a uniform medium against
  `B e^{-σd} + ω A (1 - e^{-σd})`, no seam at the grid's range, local
  volumes, stability and determinism.
- `tests/render/cloud_shadow_test.cpp`: the cloud shadow map against the
  CPU reference.

Set `QUAT_TEST_DUMP_DIR=<dir>` to write the tests' images as PPM.

## Limitations (follow-ups)

- The volume's in-scattering is not shadowed (no CSM or terrain shadow in
  the AP march): far valleys in a mountain's shadow are as hazy as lit ones.
  Hillaire 2020 treats this as optional; R27.5's far terrain shadows are the
  natural input.
- Clouds are a 2.5D layer seen from below; flying through them works
  (density is volumetric) but the march starts at the camera height of the
  sky model (200 m).
