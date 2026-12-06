### Look targets

Renderer `lavapipe`: each capture against `tests/looks/<scene>.json` (`scripts/look_targets.py`; bless: docs/DEVELOPMENT.md, "Look targets").

| Scene | Look | Checks | FLIP mean | Failed |
|---|---|---|---|---|
| `showcase-editor` | pass | 11/11 | 0.0015 | - |
| `editor-inspector` | pass | 11/11 | 0.0016 | - |
| `showcase` | pass | 11/11 | 0.0018 | - |
| `terrain` | pass | 11/11 | 0.0000 | - |
| `physics` | pass | 11/11 | 0.0037 | - |
| `cinematic` | pass | 27/27 | 0.0000 | - |
| `sunrise` | pass | 11/11 | 0.0022 | - |
| `noon` | pass | 11/11 | 0.0016 | - |
| `sunset` | pass | 11/11 | 0.0042 | - |
| `twilight` | pass | 15/15 | 0.0017 | - |
| `night` | pass | 12/12 | 0.0040 | - |
| `editor-time-of-day` | pass | 11/11 | 0.0023 | - |
| `showcase-hdri` | pass | 11/11 | 0.0028 | - |
| `mountain-forest` | pass | 12/12 | 0.0000 | - |
| `clouds-clear` | pass | 24/24 | 0.0000 | - |
| `clouds-cumulus` | pass | 24/24 | 0.0000 | - |
| `clouds-overcast` | pass | 21/21 | 0.0000 | - |
| `clouds-sunset` | pass | 24/24 | 0.0000 | - |
| `clouds-inside-layer` | pass | 19/19 | 0.0029 | - |
| `foggy-valley` | pass | 11/11 | 0.0159 | - |
| `vista-haze-noon` | pass | 26/26 | 0.0000 | - |
| `vista-haze-sunset` | pass | 30/30 | 0.0000 | - |
| `ocean-afternoon` | pass | 11/11 | 0.0049 | - |
| `ocean-buoyancy` | pass | 18/18 | 0.0129 | - |
| `ocean-coast` | pass | 11/11 | 0.0000 | - |
| `ocean-sunset` | pass | 11/11 | 0.0059 | - |
| `terrain-materials` | pass | 13/13 | 0.0000 | - |
| `terrain-forest` | pass | 11/11 | 0.0000 | - |
| `biome-forest` | pass | 11/11 | 0.0000 | - |
| `gi-room` | no target | 0/0 | - | - |
| `decals-courtyard` | pass | 38/38 | 0.0243 | - |
| `gi-room-off` | no target | 0/0 | - | - |
| `gi-room-media` | no target | 0/0 | - | - |
| `gi-room-media-off` | no target | 0/0 | - | - |
| `rain-third-person` | pass | 11/11 | 0.0000 | - |
| `rain-looking-down` | pass | 11/11 | 0.0000 | - |
| `snowfall` | pass | 21/21 | 0.0000 | - |
| `storm-lightning` | pass | 11/11 | 0.0000 | - |
| `procedural-village` | pass | 11/11 | 0.0023 | - |
| `horizon` | pass | 11/11 | 0.0000 | - |
| `terrain-edits` | pass | 11/11 | 0.0000 | - |
| `season-spring` | pass | 22/22 | 0.0000 | - |
| `season-summer` | pass | 23/23 | 0.0000 | - |
| `season-autumn` | pass | 22/22 | 0.0000 | - |
| `season-winter` | pass | 20/20 | 0.0101 | - |
| `follow-wall` | no target | 0/0 | - | - |
| `scatter-curves` | pass | 11/11 | 0.0023 | - |
| `morph-birds` | no target | 0/0 | - | - |
| `foliage-backlit` | pass | 11/11 | 0.0000 | - |
| `parallax-courtyard` | pass | 11/11 | 0.0122 | - |
| `parallax-courtyard-off` | pass | 11/11 | 0.0035 | - |
| `parallax-closeup` | pass | 11/11 | 0.0167 | - |
| `parallax-closeup-off` | pass | 11/11 | 0.0031 | - |
| `foliage-frontlit` | pass | 11/11 | 0.0000 | - |
| `vista` | pass | 23/23 | 0.0000 | - |
| `vista-valley` | pass | 29/29 | 0.0000 | - |

<details><summary><code>showcase-editor</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0015 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0161 | <= 0.2500 | ok |
| `global.mean_luma` | 68.16 | [64.79, 71.53] | ok |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 143.99 | [136.34, 151.64] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2173 | [0.1959, 0.2385] | ok |
| `global.chroma` | 4.10 | [2.60, 5.60] | ok |
| `global.noise` | 8.76 | [6.48, 10.96] | ok |

</details>

<details><summary><code>editor-inspector</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0016 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0165 | <= 0.2500 | ok |
| `global.mean_luma` | 70.94 | [67.42, 74.46] | ok |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 144.14 | [136.49, 151.79] | ok |
| `global.clipped` | 0.0022 | [-0.0078, 0.0122] | ok |
| `global.crushed` | 0.0020 | [-0.0080, 0.0120] | ok |
| `global.contrast` | 0.2199 | [0.1982, 0.2414] | ok |
| `global.chroma` | 4.59 | [3.09, 6.09] | ok |
| `global.noise` | 10.83 | [8.03, 13.53] | ok |

</details>

<details><summary><code>showcase</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0018 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0128 | <= 0.2500 | ok |
| `global.mean_luma` | 140.85 | [133.95, 147.75] | ok |
| `global.median_luma` | 142.80 | [135.95, 149.65] | ok |
| `global.p5_luma` | 121.69 | [116.09, 127.29] | ok |
| `global.p95_luma` | 153.19 | [145.53, 160.85] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0615 | [0.0515, 0.0715] | ok |
| `global.chroma` | 6.17 | [4.67, 7.67] | ok |
| `global.noise` | 2.34 | [1.83, 2.85] | ok |

</details>

<details><summary><code>terrain</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 138.85 | [132.04, 145.66] | ok |
| `global.median_luma` | 158.01 | [150.27, 165.75] | ok |
| `global.p5_luma` | 84.55 | [80.55, 88.55] | ok |
| `global.p95_luma` | 161.32 | [153.52, 169.12] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1240 | [0.1125, 0.1355] | ok |
| `global.chroma` | 12.24 | [10.74, 13.74] | ok |
| `global.noise` | 3.53 | [2.66, 4.41] | ok |

</details>

<details><summary><code>physics</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0037 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0194 | <= 0.2500 | ok |
| `global.mean_luma` | 141.90 | [135.18, 148.62] | ok |
| `global.median_luma` | 146.79 | [139.75, 153.83] | ok |
| `global.p5_luma` | 102.08 | [97.51, 106.63] | ok |
| `global.p95_luma` | 180.88 | [173.47, 188.39] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0762 | [0.0662, 0.0862] | ok |
| `global.chroma` | 7.94 | [6.44, 9.44] | ok |
| `global.noise` | 1.90 | [1.40, 2.40] | ok |

</details>

<details><summary><code>cinematic</code>: 27/27</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 117.10 | [113.63, 120.57] | ok |
| `global.median_luma` | 90.91 | [88.28, 93.54] | ok |
| `global.p5_luma` | 25.55 | [23.15, 27.95] | ok |
| `global.p95_luma` | 245.28 | [237.90, 252.66] | ok |
| `global.clipped` | 0.0121 | [0.0061, 0.0181] | ok |
| `global.crushed` | 0.0024 | [-0.0036, 0.0084] | ok |
| `global.contrast` | 0.2870 | [0.2691, 0.3049] | ok |
| `global.chroma` | 16.62 | [15.72, 17.52] | ok |
| `global.noise` | 12.99 | [11.00, 14.98] | ok |
| `regions.sun.mean_luma` | 191.44 | [183.29, 199.59] | ok |
| `regions.sun.chroma` | 10.12 | [8.62, 11.62] | ok |
| `regions.sun.colour_delta_e` | 0.0041 | [0.0000, 3.00] | ok |
| `regions.sky.mean_luma` | 123.51 | [118.55, 128.47] | ok |
| `regions.sky.chroma` | 12.95 | [11.45, 14.45] | ok |
| `regions.sky.colour_delta_e` | 0.0010 | [0.0000, 4.00] | ok |
| `regions.treeline.mean_luma` | 182.37 | [174.82, 189.92] | ok |
| `regions.treeline.chroma` | 7.79 | [6.29, 9.29] | ok |
| `regions.treeline.colour_delta_e` | 0.0058 | [0.0000, 4.00] | ok |
| `regions.foreground.mean_luma` | 56.02 | [54.01, 58.03] | ok |
| `regions.foreground.chroma` | 22.70 | [20.83, 24.57] | ok |
| `regions.foreground.colour_delta_e` | 0.0032 | [0.0000, 3.00] | ok |
| `regions.foreground.hue` | 108.74 | [100.00, 140.00] | ok |
| `relations[0] (sun - foreground mean_luma)` | 135.42 | >= 100.00 | ok |
| `relations[1] (treeline - foreground mean_luma)` | 126.34 | >= 80.00 | ok |
| `relations[2] (sun - sky lab_b)` | 5.27 | >= 4.00 | ok |

</details>

<details><summary><code>sunrise</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0022 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0103 | <= 0.2500 | ok |
| `global.mean_luma` | 117.58 | [111.52, 123.64] | ok |
| `global.median_luma` | 124.48 | [118.65, 130.31] | ok |
| `global.p5_luma` | 67.12 | [62.26, 71.98] | ok |
| `global.p95_luma` | 179.59 | [169.86, 189.26] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1278 | [0.1166, 0.1388] | ok |
| `global.chroma` | 20.40 | [18.90, 21.90] | ok |
| `global.noise` | 2.46 | [1.96, 2.96] | ok |

</details>

<details><summary><code>noon</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0016 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0152 | <= 0.2500 | ok |
| `global.mean_luma` | 137.60 | [130.69, 144.51] | ok |
| `global.median_luma` | 139.80 | [132.90, 146.70] | ok |
| `global.p5_luma` | 119.12 | [113.47, 124.77] | ok |
| `global.p95_luma` | 148.67 | [141.11, 156.23] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0607 | [0.0507, 0.0707] | ok |
| `global.chroma` | 6.00 | [4.50, 7.50] | ok |
| `global.noise` | 2.29 | [1.79, 2.79] | ok |

</details>

<details><summary><code>sunset</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0042 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0177 | <= 0.2500 | ok |
| `global.mean_luma` | 120.87 | [114.65, 127.09] | ok |
| `global.median_luma` | 117.13 | [111.62, 122.64] | ok |
| `global.p5_luma` | 70.47 | [65.72, 75.22] | ok |
| `global.p95_luma` | 217.04 | [205.44, 228.64] | ok |
| `global.clipped` | 0.0001 | [-0.0099, 0.0101] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1461 | [0.1301, 0.1621] | ok |
| `global.chroma` | 20.91 | [19.21, 22.63] | ok |
| `global.noise` | 2.17 | [1.67, 2.67] | ok |

</details>

<details><summary><code>twilight</code>: 15/15</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0017 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0087 | <= 0.2500 | ok |
| `global.mean_luma` | 67.58 | [64.19, 70.97] | ok |
| `global.median_luma` | 54.44 | [51.64, 57.24] | ok |
| `global.p5_luma` | 41.37 | [37.44, 45.44] | ok |
| `global.p95_luma` | 143.38 | [136.34, 150.42] | ok |
| `global.clipped` | 0.0064 | [-0.0036, 0.0164] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1463 | [0.1321, 0.1605] | ok |
| `global.chroma` | 29.08 | [26.11, 32.05] | ok |
| `global.noise` | 1.91 | [1.41, 2.41] | ok |
| `regions.ground.mean_luma` | 57.96 | <= 120.00 | ok |
| `regions.lamp.glow_peak` | 254.86 | >= 245.00 | ok |
| `regions.lamp.glow_halo` | 1.27 | >= 1.10 | ok |
| `regions.lamp.glare` | 0.1780 | <= 0.4000 | ok |

</details>

<details><summary><code>night</code>: 12/12</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0040 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0189 | <= 0.2500 | ok |
| `global.mean_luma` | 25.66 | [24.14, 27.14] | ok |
| `global.median_luma` | 4.93 | [3.43, 6.43] | ok |
| `global.p5_luma` | 0.9278 | [-3.07, 4.93] | ok |
| `global.p95_luma` | 71.00 | [67.00, 75.00] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.4565 | [0.3402, 0.5722] | ok |
| `global.contrast` | 0.1155 | [0.1047, 0.1259] | ok |
| `global.chroma` | 0.5142 | [-0.9885, 2.01] | ok |
| `global.noise` | 1.65 | [1.15, 2.15] | ok |
| `regions.ground.mean_luma` | 2.50 | >= 2.00 | ok |

</details>

<details><summary><code>editor-time-of-day</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0023 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0219 | <= 0.2500 | ok |
| `global.mean_luma` | 62.72 | [59.51, 65.91] | ok |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 154.08 | [144.75, 162.09] | ok |
| `global.clipped` | 0.0001 | [-0.0099, 0.0101] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1964 | [0.1758, 0.2168] | ok |
| `global.chroma` | 9.78 | [8.28, 11.28] | ok |
| `global.noise` | 10.31 | [7.63, 12.89] | ok |

</details>

<details><summary><code>showcase-hdri</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0028 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0201 | <= 0.2500 | ok |
| `global.mean_luma` | 135.97 | [129.16, 142.76] | ok |
| `global.median_luma` | 180.09 | [171.09, 189.09] | ok |
| `global.p5_luma` | 25.43 | [21.43, 29.43] | ok |
| `global.p95_luma` | 183.23 | [174.07, 192.39] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2469 | [0.2222, 0.2716] | ok |
| `global.chroma` | 8.20 | [6.70, 9.70] | ok |
| `global.noise` | 3.69 | [2.77, 4.61] | ok |

</details>

<details><summary><code>mountain-forest</code>: 12/12</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 128.76 | [125.90, 135.22] | ok |
| `global.median_luma` | 132.94 | [125.26, 140.62] | ok |
| `global.p5_luma` | 26.90 | [22.90, 30.90] | ok |
| `global.p95_luma` | 239.18 | [228.58, 249.78] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0001 | [-0.0099, 0.0101] | ok |
| `global.contrast` | 0.2668 | [0.2408, 0.2928] | ok |
| `global.chroma` | 23.07 | [21.01, 25.13] | ok |
| `global.noise` | 8.60 | [5.83, 11.37] | ok |
| `regions.snowcaps.near_white` | 0.2912 | [0.1912, 0.3912] | ok |

</details>

<details><summary><code>clouds-clear</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 138.90 | [134.77, 143.03] | ok |
| `global.median_luma` | 140.63 | [136.39, 144.87] | ok |
| `global.p5_luma` | 84.47 | [81.93, 87.01] | ok |
| `global.p95_luma` | 204.90 | [199.17, 210.63] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1440 | [0.1359, 0.1521] | ok |
| `global.chroma` | 27.58 | [25.87, 29.29] | ok |
| `global.noise` | 2.37 | [1.96, 2.79] | ok |
| `regions.zenith.mean_luma` | 102.54 | [98.41, 106.67] | ok |
| `regions.zenith.chroma` | 34.31 | [30.88, 37.74] | ok |
| `regions.zenith.colour_delta_e` | 0.0036 | [0.0000, 3.00] | ok |
| `regions.zenith.hue` | 274.06 | [260.00, 290.00] | ok |
| `regions.horizon.mean_luma` | 184.11 | [176.73, 191.49] | ok |
| `regions.horizon.chroma` | 17.55 | [15.80, 19.30] | ok |
| `regions.horizon.colour_delta_e` | 0.0039 | [0.0000, 3.00] | ok |
| `regions.horizon.hue` | 244.55 | [230.00, 260.00] | ok |
| `regions.ground.mean_luma` | 155.49 | [149.08, 161.90] | ok |
| `regions.ground.chroma` | 37.12 | [33.24, 41.00] | ok |
| `regions.ground.colour_delta_e` | 0.0027 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 120.20 | [100.00, 140.00] | ok |
| `relations[0] (horizon - zenith mean_luma)` | 81.57 | >= 50.00 | ok |

</details>

<details><summary><code>clouds-cumulus</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 135.48 | [131.34, 139.62] | ok |
| `global.median_luma` | 137.13 | [132.89, 141.37] | ok |
| `global.p5_luma` | 71.53 | [68.97, 74.09] | ok |
| `global.p95_luma` | 220.35 | [214.66, 226.04] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1752 | [0.1670, 0.1834] | ok |
| `global.chroma` | 25.45 | [23.77, 27.13] | ok |
| `global.noise` | 2.28 | [1.86, 2.71] | ok |
| `regions.zenith.mean_luma` | 86.97 | [82.83, 91.11] | ok |
| `regions.zenith.chroma` | 34.05 | [30.62, 37.48] | ok |
| `regions.zenith.colour_delta_e` | 0.0043 | [0.0000, 3.00] | ok |
| `regions.zenith.hue` | 276.97 | [260.00, 290.00] | ok |
| `regions.clouds.mean_luma` | 193.72 | [187.80, 199.64] | ok |
| `regions.clouds.chroma` | 8.31 | [6.23, 10.39] | ok |
| `regions.clouds.colour_delta_e` | 0.0072 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 148.78 | [142.29, 155.27] | ok |
| `regions.ground.chroma` | 39.19 | [35.19, 43.19] | ok |
| `regions.ground.colour_delta_e` | 0.0027 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 119.05 | [100.00, 140.00] | ok |
| `relations[0] (clouds - zenith mean_luma)` | 106.75 | >= 25.00 | ok |
| `relations[1] (zenith - clouds chroma)` | 25.73 | >= 8.00 | ok |

</details>

<details><summary><code>clouds-overcast</code>: 21/21</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 137.66 | [133.49, 141.83] | ok |
| `global.median_luma` | 152.63 | [148.80, 156.46] | ok |
| `global.p5_luma` | 62.91 | [60.51, 65.31] | ok |
| `global.p95_luma` | 207.28 | [200.56, 214.00] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2213 | [0.2099, 0.2327] | ok |
| `global.chroma` | 8.02 | [7.05, 8.98] | ok |
| `global.noise` | 1.48 | [1.08, 1.89] | ok |
| `regions.clouds.mean_luma` | 202.76 | [194.44, 211.08] | ok |
| `regions.clouds.chroma` | 2.88 | [1.38, 4.38] | ok |
| `regions.clouds.colour_delta_e` | 0.0038 | [0.0000, 4.00] | ok |
| `regions.zenith.mean_luma` | 195.62 | [191.60, 199.64] | ok |
| `regions.zenith.chroma` | 2.22 | <= 8.00 | ok |
| `regions.zenith.colour_delta_e` | 0.0071 | [0.0000, 3.00] | ok |
| `regions.ground.mean_luma` | 72.72 | [69.26, 76.18] | ok |
| `regions.ground.chroma` | 23.89 | [22.01, 25.77] | ok |
| `regions.ground.colour_delta_e` | 0.0025 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 125.43 | [100.00, 130.00] | ok |

</details>

<details><summary><code>clouds-sunset</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 114.60 | [111.07, 118.13] | ok |
| `global.median_luma` | 108.84 | [104.87, 112.81] | ok |
| `global.p5_luma` | 53.24 | [50.84, 55.64] | ok |
| `global.p95_luma` | 218.68 | [212.62, 224.74] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2123 | [0.1983, 0.2263] | ok |
| `global.chroma` | 23.93 | [23.03, 24.83] | ok |
| `global.noise` | 1.84 | [1.54, 2.15] | ok |
| `regions.sky.mean_luma` | 105.30 | [99.78, 110.82] | ok |
| `regions.sky.chroma` | 20.90 | [18.90, 22.90] | ok |
| `regions.sky.colour_delta_e` | 0.0059 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 277.97 | [260.00, 290.00] | ok |
| `regions.lit_clouds.mean_luma` | 223.69 | [216.61, 230.77] | ok |
| `regions.lit_clouds.chroma` | 38.47 | [36.81, 40.13] | ok |
| `regions.lit_clouds.colour_delta_e` | 0.0036 | [0.0000, 4.00] | ok |
| `regions.lit_clouds.hue` | 94.45 | [20.00, 100.00] | ok |
| `regions.ground.mean_luma` | 56.99 | [54.99, 58.99] | ok |
| `regions.ground.chroma` | 24.34 | [22.84, 25.84] | ok |
| `regions.ground.colour_delta_e` | 0.0036 | [0.0000, 3.00] | ok |
| `relations[0] (lit_clouds - sky lab_b)` | 58.95 | >= 40.00 | ok |
| `relations[1] (sky - ground mean_luma)` | 48.31 | >= 30.00 | ok |

</details>

<details><summary><code>clouds-inside-layer</code>: 19/19</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0029 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0114 | <= 0.1200 | ok |
| `global.mean_luma` | 139.34 | [135.16, 143.52] | ok |
| `global.median_luma` | 148.29 | [143.87, 152.71] | ok |
| `global.p5_luma` | 86.09 | [83.39, 88.79] | ok |
| `global.p95_luma` | 170.77 | [165.60, 175.94] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1123 | [0.1063, 0.1183] | ok |
| `global.chroma` | 4.67 | [3.77, 5.57] | ok |
| `global.noise` | 0.2235 | [-0.0764, 0.5236] | ok |
| `regions.above.mean_luma` | 105.25 | [100.74, 109.76] | ok |
| `regions.above.chroma` | 7.77 | [6.07, 9.45] | ok |
| `regions.above.colour_delta_e` | 0.0055 | [0.0000, 3.00] | ok |
| `regions.above.hue` | 281.18 | [260.00, 290.00] | ok |
| `regions.deck.mean_luma` | 167.47 | [161.32, 173.62] | ok |
| `regions.deck.colour_delta_e` | 0.0057 | [0.0000, 3.00] | ok |
| `relations[0] (above - deck chroma)` | 4.67 | >= 3.00 | ok |
| `relations[1] (deck - above mean_luma)` | 62.22 | >= 20.00 | ok |

</details>

<details><summary><code>foggy-valley</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0159 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0767 | <= 0.2500 | ok |
| `global.mean_luma` | 133.90 | [127.21, 140.73] | ok |
| `global.median_luma` | 148.97 | [141.61, 156.05] | ok |
| `global.p5_luma` | 40.98 | [37.83, 45.83] | ok |
| `global.p95_luma` | 209.60 | [198.50, 220.70] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2154 | [0.1910, 0.2380] | ok |
| `global.chroma` | 9.94 | [8.55, 11.55] | ok |
| `global.noise` | 1.56 | [1.03, 2.03] | ok |

</details>

<details><summary><code>vista-haze-noon</code>: 26/26</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 139.99 | [135.87, 144.11] | ok |
| `global.median_luma` | 119.74 | [115.72, 123.76] | ok |
| `global.p5_luma` | 89.60 | [86.68, 92.52] | ok |
| `global.p95_luma` | 208.07 | [202.69, 213.45] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1626 | [0.1566, 0.1686] | ok |
| `global.chroma` | 12.27 | [11.37, 13.17] | ok |
| `global.noise` | 1.32 | [1.02, 1.62] | ok |
| `global.horizon_step` | 12.07 | <= 40.00 | ok |
| `regions.sky.mean_luma` | 139.19 | [134.65, 143.73] | ok |
| `regions.sky.chroma` | 15.54 | [13.34, 17.74] | ok |
| `regions.sky.colour_delta_e` | 0.0037 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 279.19 | [260.00, 290.00] | ok |
| `regions.far_haze.mean_luma` | 158.08 | [151.52, 164.64] | ok |
| `regions.far_haze.chroma` | 11.84 | [10.34, 13.34] | ok |
| `regions.far_haze.colour_delta_e` | 0.0024 | [0.0000, 3.00] | ok |
| `regions.far_haze.hue` | 261.93 | [245.00, 275.00] | ok |
| `regions.near_ground.mean_luma` | 105.37 | [100.37, 110.37] | ok |
| `regions.near_ground.chroma` | 17.04 | [15.54, 18.54] | ok |
| `regions.near_ground.colour_delta_e` | 0.0032 | [0.0000, 4.00] | ok |
| `regions.near_ground.hue` | 150.31 | [110.00, 165.00] | ok |
| `relations[0] (far_haze - near_ground lab_b)` | -19.62 | <= -15.00 | ok |
| `relations[1] (far_haze - near_ground mean_luma)` | 52.71 | >= 20.00 | ok |

</details>

<details><summary><code>vista-haze-sunset</code>: 30/30</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 119.49 | [115.97, 123.01] | ok |
| `global.median_luma` | 97.20 | [94.06, 100.34] | ok |
| `global.p5_luma` | 51.40 | [49.00, 53.80] | ok |
| `global.p95_luma` | 214.36 | [208.36, 220.36] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2236 | [0.2130, 0.2342] | ok |
| `global.chroma` | 22.33 | [21.43, 23.23] | ok |
| `global.noise` | 1.48 | [1.18, 1.78] | ok |
| `global.horizon_step` | 20.44 | <= 40.00 | ok |
| `regions.sky_sun.mean_luma` | 225.58 | [218.33, 232.83] | ok |
| `regions.sky_sun.chroma` | 29.64 | [27.75, 31.53] | ok |
| `regions.sky_sun.colour_delta_e` | 0.0038 | [0.0000, 4.00] | ok |
| `regions.sky_sun.hue` | 93.68 | [60.00, 95.00] | ok |
| `regions.far_haze.mean_luma` | 111.57 | [106.18, 116.96] | ok |
| `regions.far_haze.chroma` | 18.52 | [17.02, 20.02] | ok |
| `regions.far_haze.colour_delta_e` | 0.0035 | [0.0000, 4.00] | ok |
| `regions.far_haze.hue` | 66.30 | [45.00, 85.00] | ok |
| `regions.near_ground.mean_luma` | 58.14 | [55.27, 61.01] | ok |
| `regions.near_ground.chroma` | 17.53 | [16.03, 19.03] | ok |
| `regions.near_ground.colour_delta_e` | 0.0042 | [0.0000, 3.00] | ok |
| `regions.near_ground.hue` | 79.38 | [55.00, 95.00] | ok |
| `regions.near_clouds.mean_luma` | 157.93 | [152.74, 163.12] | ok |
| `regions.near_clouds.chroma` | 29.52 | [27.90, 31.14] | ok |
| `regions.near_clouds.colour_delta_e` | 0.0046 | [0.0000, 4.00] | ok |
| `regions.cloud_specks.speckle` | 0.0000 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.0000 | <= 0.0500 | ok |
| `relations[0] (sky_sun - near_ground mean_luma)` | 167.45 | >= 70.00 | ok |

</details>

<details><summary><code>ocean-afternoon</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0049 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0159 | <= 0.2500 | ok |
| `global.mean_luma` | 134.50 | [127.77, 141.23] | ok |
| `global.median_luma` | 138.72 | [131.48, 145.96] | ok |
| `global.p5_luma` | 31.56 | [27.56, 35.56] | ok |
| `global.p95_luma` | 225.35 | [214.25, 236.45] | ok |
| `global.clipped` | 0.0002 | [-0.0098, 0.0102] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2433 | [0.2207, 0.2659] | ok |
| `global.chroma` | 9.63 | [8.13, 11.13] | ok |
| `global.noise` | 7.41 | [5.72, 9.10] | ok |

</details>

<details><summary><code>ocean-buoyancy</code>: 18/18</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0129 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.1713 | <= 0.2500 | ok |
| `global.mean_luma` | 140.62 | [133.56, 147.64] | ok |
| `global.median_luma` | 131.51 | [125.00, 138.08] | ok |
| `global.p5_luma` | 51.34 | [47.34, 55.34] | ok |
| `global.p95_luma` | 242.72 | [230.62, 254.82] | ok |
| `global.clipped` | 0.0004 | [-0.0096, 0.0104] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2796 | [0.2518, 0.3076] | ok |
| `global.chroma` | 20.77 | [18.67, 22.85] | ok |
| `global.noise` | 8.38 | [6.30, 10.48] | ok |
| `regions.barge.mean_luma` | 132.43 | [123.41, 143.41] | ok |
| `regions.barge.chroma` | 36.19 | [29.72, 41.72] | ok |
| `regions.barge.colour_delta_e` | 0.3428 | [0.0000, 8.00] | ok |
| `regions.barge.hue` | 44.18 | [20.00, 70.00] | ok |
| `regions.sea.mean_luma` | 72.00 | [61.95, 81.95] | ok |
| `regions.sea.chroma` | 33.73 | [27.73, 39.73] | ok |
| `regions.sea.hue` | 275.33 | [245.00, 300.00] | ok |

</details>

<details><summary><code>ocean-coast</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 147.80 | [140.53, 155.07] | ok |
| `global.median_luma` | 129.40 | [123.15, 135.65] | ok |
| `global.p5_luma` | 95.80 | [91.37, 100.23] | ok |
| `global.p95_luma` | 242.00 | [229.90, 254.10] | ok |
| `global.clipped` | 0.0137 | [0.0037, 0.0237] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1897 | [0.1700, 0.2094] | ok |
| `global.chroma` | 13.63 | [11.90, 15.36] | ok |
| `global.noise` | 6.33 | [4.72, 7.94] | ok |

</details>

<details><summary><code>ocean-sunset</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0059 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0170 | <= 0.2500 | ok |
| `global.mean_luma` | 126.33 | [120.01, 132.65] | ok |
| `global.median_luma` | 133.07 | [126.69, 139.45] | ok |
| `global.p5_luma` | 28.20 | [24.20, 32.20] | ok |
| `global.p95_luma` | 219.42 | [208.02, 230.82] | ok |
| `global.clipped` | 0.0114 | [0.0014, 0.0214] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2378 | [0.2134, 0.2622] | ok |
| `global.chroma` | 13.33 | [11.83, 14.83] | ok |
| `global.noise` | 5.88 | [4.52, 7.24] | ok |

</details>

<details><summary><code>terrain-materials</code>: 13/13</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 137.72 | [130.90, 144.54] | ok |
| `global.median_luma` | 141.26 | [134.34, 148.18] | ok |
| `global.p5_luma` | 48.78 | [44.78, 52.78] | ok |
| `global.p95_luma` | 217.28 | [206.58, 227.98] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1904 | [0.1705, 0.2103] | ok |
| `global.chroma` | 17.43 | [15.19, 19.67] | ok |
| `global.noise` | 4.86 | [3.52, 6.20] | ok |
| `regions.cloud_specks.speckle` | 0.0000 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.0000 | <= 0.0500 | ok |

</details>

<details><summary><code>terrain-forest</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 142.62 | [135.70, 149.54] | ok |
| `global.median_luma` | 146.93 | [139.06, 154.80] | ok |
| `global.p5_luma` | 59.62 | [55.62, 63.62] | ok |
| `global.p95_luma` | 238.00 | [228.03, 247.97] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1831 | [0.1639, 0.2023] | ok |
| `global.chroma` | 22.05 | [19.45, 24.65] | ok |
| `global.noise` | 11.73 | [8.72, 14.74] | ok |

</details>

<details><summary><code>biome-forest</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 145.15 | [137.87, 152.43] | ok |
| `global.median_luma` | 142.22 | [135.01, 149.43] | ok |
| `global.p5_luma` | 50.92 | [46.92, 54.92] | ok |
| `global.p95_luma` | 240.14 | [228.24, 252.04] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2420 | [0.2184, 0.2656] | ok |
| `global.chroma` | 18.10 | [16.10, 20.10] | ok |
| `global.noise` | 7.48 | [5.58, 9.38] | ok |

</details>

<details><summary><code>decals-courtyard</code>: 38/38</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0243 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.1996 | <= 0.2500 | ok |
| `global.mean_luma` | 144.83 | [137.68, 152.18] | ok |
| `global.median_luma` | 120.98 | [115.62, 127.78] | ok |
| `global.p5_luma` | 117.98 | [112.77, 124.63] | ok |
| `global.p95_luma` | 209.43 | [198.93, 219.93] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1554 | [0.1391, 0.1701] | ok |
| `global.chroma` | 6.62 | [5.16, 8.16] | ok |
| `global.noise` | 2.80 | [2.02, 3.37] | ok |
| `regions.moss.mean_luma` | 91.73 | [88.02, 95.36] | ok |
| `regions.moss.colour_delta_e` | 0.0373 | [0.0000, 4.00] | ok |
| `regions.moss.hue` | 127.71 | [110.00, 145.00] | ok |
| `regions.wall.mean_luma` | 187.55 | [180.08, 195.08] | ok |
| `regions.wall.colour_delta_e` | 0.1482 | [0.0000, 3.00] | ok |
| `regions.grate.mean_luma` | 72.69 | [69.64, 75.44] | ok |
| `regions.grate.colour_delta_e` | 0.1793 | [0.0000, 4.00] | ok |
| `regions.oil.mean_luma` | 90.50 | [86.93, 94.17] | ok |
| `regions.oil.colour_delta_e` | 0.0691 | [0.0000, 4.00] | ok |
| `regions.crate_side.mean_luma` | 121.82 | [117.10, 126.86] | ok |
| `regions.crate_side.chroma` | 35.90 | >= 25.00 | ok |
| `regions.crate_side.colour_delta_e` | 0.0686 | [0.0000, 3.00] | ok |
| `regions.arrow_head.mean_luma` | 214.79 | [206.32, 223.52] | ok |
| `regions.arrow_head.colour_delta_e` | 0.0750 | [0.0000, 3.00] | ok |
| `regions.arrow_shaft.mean_luma` | 201.62 | [193.91, 210.07] | ok |
| `regions.arrow_shaft.colour_delta_e` | 0.1171 | [0.0000, 3.00] | ok |
| `regions.crack.mean_luma` | 100.83 | [96.46, 104.50] | ok |
| `regions.crack.colour_delta_e` | 0.1759 | [0.0000, 4.00] | ok |
| `regions.floor.mean_luma` | 120.49 | [115.85, 125.51] | ok |
| `regions.floor.colour_delta_e` | 0.0859 | [0.0000, 3.00] | ok |
| `relations[0] (moss - wall chroma)` | 15.31 | >= 10.00 | ok |
| `relations[1] (floor - grate mean_luma)` | 47.80 | >= 30.00 | ok |
| `relations[2] (floor - oil mean_luma)` | 29.99 | >= 18.00 | ok |
| `relations[3] (crate_side - oil mean_luma)` | 31.32 | >= 20.00 | ok |
| `relations[4] (arrow_head - floor mean_luma)` | 94.31 | >= 60.00 | ok |
| `relations[5] (arrow_shaft - floor mean_luma)` | 81.13 | >= 55.00 | ok |
| `relations[6] (floor - crack mean_luma)` | 19.65 | >= 12.00 | ok |

</details>

<details><summary><code>rain-third-person</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 139.95 | [132.79, 147.11] | ok |
| `global.median_luma` | 121.36 | [114.84, 127.88] | ok |
| `global.p5_luma` | 61.50 | [57.50, 65.50] | ok |
| `global.p95_luma` | 232.14 | [221.04, 243.24] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2552 | [0.2337, 0.2767] | ok |
| `global.chroma` | 8.90 | [7.40, 10.40] | ok |
| `global.noise` | 5.19 | [4.13, 6.25] | ok |

</details>

<details><summary><code>rain-looking-down</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 140.81 | [133.77, 147.85] | ok |
| `global.median_luma` | 134.15 | [127.44, 140.86] | ok |
| `global.p5_luma` | 100.20 | [95.19, 105.21] | ok |
| `global.p95_luma` | 199.28 | [189.32, 209.24] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1227 | [0.1104, 0.1350] | ok |
| `global.chroma` | 13.57 | [12.07, 15.07] | ok |
| `global.noise` | 4.78 | [3.59, 5.97] | ok |

</details>

<details><summary><code>snowfall</code>: 21/21</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 137.86 | [133.74, 141.98] | ok |
| `global.median_luma` | 148.14 | [143.19, 153.09] | ok |
| `global.p5_luma` | 36.65 | [34.25, 39.05] | ok |
| `global.p95_luma` | 167.42 | [162.18, 172.66] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1395 | [0.1285, 0.1505] | ok |
| `global.chroma` | 2.73 | [1.83, 3.63] | ok |
| `global.noise` | 2.94 | [2.40, 3.48] | ok |
| `regions.sky.mean_luma` | 152.59 | [147.84, 157.34] | ok |
| `regions.sky.chroma` | 1.92 | <= 8.00 | ok |
| `regions.sky.colour_delta_e` | 0.0049 | [0.0000, 3.00] | ok |
| `regions.snow.mean_luma` | 149.04 | [142.17, 155.91] | ok |
| `regions.snow.chroma` | 0.8128 | <= 12.00 | ok |
| `regions.snow.colour_delta_e` | 0.0083 | [0.0000, 3.00] | ok |
| `regions.porch_floor.mean_luma` | 47.28 | [45.28, 49.28] | ok |
| `regions.porch_floor.chroma` | 13.92 | [12.42, 15.42] | ok |
| `regions.porch_floor.colour_delta_e` | 0.0045 | [0.0000, 5.00] | ok |
| `relations[0] (snow - porch_floor lab_l)` | 42.10 | >= 40.00 | ok |

</details>

<details><summary><code>storm-lightning</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 140.68 | [133.57, 147.79] | ok |
| `global.median_luma` | 134.45 | [127.90, 141.00] | ok |
| `global.p5_luma` | 78.66 | [74.66, 82.66] | ok |
| `global.p95_luma` | 198.28 | [187.38, 209.18] | ok |
| `global.clipped` | 0.0033 | [-0.0067, 0.0133] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1599 | [0.1412, 0.1786] | ok |
| `global.chroma` | 11.76 | [10.26, 13.26] | ok |
| `global.noise` | 3.33 | [2.35, 4.30] | ok |

</details>

<details><summary><code>procedural-village</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0023 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0136 | <= 0.2500 | ok |
| `global.mean_luma` | 139.96 | [133.11, 146.81] | ok |
| `global.median_luma` | 132.43 | [125.85, 139.01] | ok |
| `global.p5_luma` | 83.12 | [79.12, 87.12] | ok |
| `global.p95_luma` | 192.60 | [183.91, 201.39] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1095 | [0.0977, 0.1213] | ok |
| `global.chroma` | 30.93 | [27.79, 34.07] | ok |
| `global.noise` | 2.90 | [2.18, 3.61] | ok |

</details>

<details><summary><code>horizon</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 137.72 | [130.98, 144.46] | ok |
| `global.median_luma` | 133.47 | [126.49, 140.45] | ok |
| `global.p5_luma` | 72.44 | [68.44, 76.44] | ok |
| `global.p95_luma` | 223.36 | [213.60, 233.12] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1704 | [0.1538, 0.1870] | ok |
| `global.chroma` | 15.65 | [13.91, 17.39] | ok |
| `global.noise` | 7.16 | [5.09, 9.23] | ok |

</details>

<details><summary><code>terrain-edits</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 136.24 | [129.59, 142.89] | ok |
| `global.median_luma` | 139.82 | [133.00, 146.64] | ok |
| `global.p5_luma` | 47.57 | [43.57, 51.57] | ok |
| `global.p95_luma` | 225.14 | [214.84, 235.44] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1911 | [0.1725, 0.2097] | ok |
| `global.chroma` | 29.72 | [26.55, 32.89] | ok |
| `global.noise` | 13.20 | [9.52, 16.88] | ok |

</details>

<details><summary><code>season-spring</code>: 22/22</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 140.36 | [136.24, 144.48] | ok |
| `global.median_luma` | 128.00 | [124.14, 131.86] | ok |
| `global.p5_luma` | 38.72 | [36.32, 41.12] | ok |
| `global.p95_luma` | 230.35 | [223.21, 237.49] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.3014 | [0.2850, 0.3178] | ok |
| `global.chroma` | 6.76 | [5.86, 7.66] | ok |
| `global.noise` | 4.24 | [3.40, 5.08] | ok |
| `regions.sky.mean_luma` | 228.66 | [220.48, 236.84] | ok |
| `regions.sky.chroma` | 1.34 | [-0.1645, 2.84] | ok |
| `regions.sky.colour_delta_e` | 0.0079 | [0.0000, 4.00] | ok |
| `regions.peaks.mean_luma` | 122.53 | [116.52, 128.54] | ok |
| `regions.peaks.chroma` | 2.62 | [1.12, 4.12] | ok |
| `regions.peaks.colour_delta_e` | 0.0032 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 78.16 | [75.87, 80.45] | ok |
| `regions.ground.chroma` | 15.57 | [13.44, 17.70] | ok |
| `regions.ground.colour_delta_e` | 0.0024 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 123.76 | [110.00, 145.00] | ok |
| `relations[0] (peaks / ground mean_luma)` | 1.57 | >= 1.20 | ok |

</details>

<details><summary><code>season-summer</code>: 23/23</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 132.78 | [128.83, 136.73] | ok |
| `global.median_luma` | 142.92 | [138.49, 147.35] | ok |
| `global.p5_luma` | 58.35 | [55.95, 60.75] | ok |
| `global.p95_luma` | 190.38 | [184.51, 196.25] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1654 | [0.1538, 0.1770] | ok |
| `global.chroma` | 23.54 | [22.21, 24.87] | ok |
| `global.noise` | 6.27 | [5.09, 7.45] | ok |
| `regions.sky.mean_luma` | 148.41 | [142.22, 154.60] | ok |
| `regions.sky.chroma` | 30.48 | [27.53, 33.43] | ok |
| `regions.sky.colour_delta_e` | 0.0021 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 261.76 | [245.00, 275.00] | ok |
| `regions.peaks.mean_luma` | 161.90 | [155.35, 168.45] | ok |
| `regions.peaks.chroma` | 11.01 | [9.51, 12.51] | ok |
| `regions.peaks.colour_delta_e` | 0.0069 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 82.96 | [80.14, 85.78] | ok |
| `regions.ground.chroma` | 30.13 | [27.53, 32.73] | ok |
| `regions.ground.colour_delta_e` | 0.0039 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 120.51 | [100.00, 135.00] | ok |
| `relations[0] (peaks - ground mean_luma)` | 78.94 | >= 60.00 | ok |

</details>

<details><summary><code>season-autumn</code>: 22/22</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 129.80 | [125.97, 133.63] | ok |
| `global.median_luma` | 146.26 | [141.89, 150.63] | ok |
| `global.p5_luma` | 19.26 | [16.86, 21.66] | ok |
| `global.p95_luma` | 201.01 | [194.95, 207.07] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0004 | [-0.0056, 0.0064] | ok |
| `global.contrast` | 0.2428 | [0.2286, 0.2570] | ok |
| `global.chroma` | 7.48 | [6.58, 8.38] | ok |
| `global.noise` | 2.52 | [1.81, 3.24] | ok |
| `regions.sky.mean_luma` | 150.54 | [145.40, 155.68] | ok |
| `regions.sky.chroma` | 8.40 | <= 15.00 | ok |
| `regions.sky.colour_delta_e` | 0.0072 | [0.0000, 4.00] | ok |
| `regions.peaks.mean_luma` | 187.82 | [180.50, 195.14] | ok |
| `regions.peaks.chroma` | 6.89 | [5.39, 8.39] | ok |
| `regions.peaks.colour_delta_e` | 0.0044 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 49.48 | [47.48, 51.48] | ok |
| `regions.ground.chroma` | 7.70 | [6.20, 9.20] | ok |
| `regions.ground.red_minus_green` | 2.35 | >= -3.00 | ok |
| `regions.ground.colour_delta_e` | 0.0034 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 100.13 | [75.00, 115.00] | ok |

</details>

<details><summary><code>season-winter</code>: 20/20</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0101 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0251 | <= 0.1200 | ok |
| `global.mean_luma` | 138.59 | [134.45, 142.71] | ok |
| `global.median_luma` | 140.05 | [136.09, 144.01] | ok |
| `global.p5_luma` | 104.54 | [101.64, 107.32] | ok |
| `global.p95_luma` | 176.76 | [170.91, 182.61] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.0959 | [0.0888, 0.1034] | ok |
| `global.chroma` | 6.52 | [5.62, 7.42] | ok |
| `global.noise` | 3.45 | [2.64, 4.28] | ok |
| `regions.sky.mean_luma` | 152.62 | [147.94, 157.44] | ok |
| `regions.sky.chroma` | 6.80 | <= 15.00 | ok |
| `regions.sky.colour_delta_e` | 0.0245 | [0.0000, 3.00] | ok |
| `regions.peaks.mean_luma` | 159.77 | [153.32, 166.26] | ok |
| `regions.peaks.chroma` | 7.33 | [5.83, 8.83] | ok |
| `regions.peaks.colour_delta_e` | 0.0081 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 111.22 | [106.00, 116.22] | ok |
| `regions.ground.chroma` | 6.56 | <= 12.00 | ok |
| `regions.ground.colour_delta_e` | 0.0453 | [0.0000, 3.00] | ok |

</details>

<details><summary><code>scatter-curves</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0023 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0137 | <= 0.2500 | ok |
| `global.mean_luma` | 136.24 | [129.66, 142.82] | ok |
| `global.median_luma` | 138.94 | [132.23, 145.65] | ok |
| `global.p5_luma` | 93.75 | [89.29, 98.21] | ok |
| `global.p95_luma` | 146.11 | [139.06, 153.16] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0691 | [0.0591, 0.0791] | ok |
| `global.chroma` | 52.09 | [47.02, 57.14] | ok |
| `global.noise` | 5.20 | [3.79, 6.61] | ok |

</details>

<details><summary><code>foliage-backlit</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 134.16 | [127.45, 140.87] | ok |
| `global.median_luma` | 161.67 | [153.59, 169.75] | ok |
| `global.p5_luma` | 26.01 | [22.01, 30.01] | ok |
| `global.p95_luma` | 239.26 | [227.26, 251.26] | ok |
| `global.clipped` | 0.0010 | [-0.0090, 0.0110] | ok |
| `global.crushed` | 0.0001 | [-0.0099, 0.0101] | ok |
| `global.contrast` | 0.2924 | [0.2632, 0.3216] | ok |
| `global.chroma` | 16.92 | [15.23, 18.61] | ok |
| `global.noise` | 4.77 | [3.58, 5.96] | ok |

</details>

<details><summary><code>parallax-courtyard</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0122 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.1067 | <= 0.2500 | ok |
| `global.mean_luma` | 132.74 | [126.03, 139.29] | ok |
| `global.median_luma` | 122.68 | [116.56, 128.82] | ok |
| `global.p5_luma` | 59.66 | [54.88, 62.88] | ok |
| `global.p95_luma` | 225.47 | [214.19, 236.79] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2109 | [0.1903, 0.2325] | ok |
| `global.chroma` | 21.41 | [19.23, 23.51] | ok |
| `global.noise` | 9.00 | [6.80, 11.32] | ok |

</details>

<details><summary><code>parallax-courtyard-off</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0035 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0135 | <= 0.2500 | ok |
| `global.mean_luma` | 133.02 | [126.37, 139.67] | ok |
| `global.median_luma` | 122.97 | [116.82, 129.12] | ok |
| `global.p5_luma` | 60.88 | [56.89, 64.89] | ok |
| `global.p95_luma` | 225.14 | [213.84, 236.44] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2096 | [0.1886, 0.2306] | ok |
| `global.chroma` | 21.62 | [19.46, 23.78] | ok |
| `global.noise` | 8.85 | [6.64, 11.06] | ok |

</details>

<details><summary><code>parallax-closeup</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0167 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.1388 | <= 0.2500 | ok |
| `global.mean_luma` | 132.61 | [125.92, 139.18] | ok |
| `global.median_luma` | 124.03 | [117.85, 130.25] | ok |
| `global.p5_luma` | 56.67 | [52.09, 60.09] | ok |
| `global.p95_luma` | 229.49 | [218.04, 241.04] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2142 | [0.1933, 0.2363] | ok |
| `global.chroma` | 21.68 | [19.47, 23.79] | ok |
| `global.noise` | 7.90 | [5.96, 9.92] | ok |

</details>

<details><summary><code>parallax-closeup-off</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0031 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0131 | <= 0.2500 | ok |
| `global.mean_luma` | 132.90 | [126.26, 139.54] | ok |
| `global.median_luma` | 123.82 | [117.63, 130.01] | ok |
| `global.p5_luma` | 58.78 | [54.79, 62.79] | ok |
| `global.p95_luma` | 229.25 | [217.78, 240.78] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2108 | [0.1897, 0.2319] | ok |
| `global.chroma` | 22.10 | [19.89, 24.31] | ok |
| `global.noise` | 7.76 | [5.82, 9.70] | ok |

</details>

<details><summary><code>foliage-frontlit</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 133.90 | [127.20, 140.60] | ok |
| `global.median_luma` | 133.19 | [126.53, 139.85] | ok |
| `global.p5_luma` | 38.45 | [34.45, 42.45] | ok |
| `global.p95_luma` | 225.58 | [214.28, 236.88] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0001 | [-0.0099, 0.0101] | ok |
| `global.contrast` | 0.2060 | [0.1854, 0.2266] | ok |
| `global.chroma` | 26.52 | [23.87, 29.17] | ok |
| `global.noise` | 6.51 | [4.88, 8.14] | ok |

</details>

<details><summary><code>vista</code>: 23/23</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 140.62 | [136.47, 144.77] | ok |
| `global.median_luma` | 127.49 | [123.47, 131.51] | ok |
| `global.p5_luma` | 80.97 | [78.55, 83.39] | ok |
| `global.p95_luma` | 225.63 | [219.71, 231.55] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1795 | [0.1715, 0.1875] | ok |
| `global.chroma` | 14.41 | [13.37, 15.45] | ok |
| `global.noise` | 5.56 | [4.53, 6.59] | ok |
| `regions.sky.mean_luma` | 130.03 | [124.73, 135.33] | ok |
| `regions.sky.chroma` | 25.20 | [22.39, 28.01] | ok |
| `regions.sky.colour_delta_e` | 0.0047 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 274.57 | [255.00, 285.00] | ok |
| `regions.far_range.mean_luma` | 149.09 | [142.71, 155.47] | ok |
| `regions.far_range.chroma` | 8.73 | [7.23, 10.23] | ok |
| `regions.far_range.colour_delta_e` | 0.0037 | [0.0000, 4.00] | ok |
| `regions.near_slopes.mean_luma` | 107.52 | [102.66, 112.38] | ok |
| `regions.near_slopes.chroma` | 22.48 | [20.65, 24.31] | ok |
| `regions.near_slopes.colour_delta_e` | 0.0029 | [0.0000, 3.00] | ok |
| `regions.near_slopes.hue` | 128.03 | [100.00, 140.00] | ok |
| `relations[0] (far_range - near_slopes lab_b)` | -21.62 | <= -15.00 | ok |

</details>

<details><summary><code>vista-valley</code>: 29/29</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 145.11 | [140.90, 149.32] | ok |
| `global.median_luma` | 128.26 | [124.17, 132.35] | ok |
| `global.p5_luma` | 90.61 | [88.06, 93.16] | ok |
| `global.p95_luma` | 230.49 | [224.43, 236.55] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1693 | [0.1622, 0.1764] | ok |
| `global.chroma` | 21.44 | [19.86, 23.02] | ok |
| `global.noise` | 3.05 | [2.46, 3.64] | ok |
| `regions.sky.mean_luma` | 96.66 | [91.85, 101.47] | ok |
| `regions.sky.chroma` | 32.69 | [29.45, 35.93] | ok |
| `regions.sky.colour_delta_e` | 0.0012 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 274.85 | [255.00, 285.00] | ok |
| `regions.far_range.mean_luma` | 103.00 | [98.91, 107.09] | ok |
| `regions.far_range.chroma` | 11.21 | [9.12, 13.30] | ok |
| `regions.far_range.colour_delta_e` | 0.0034 | [0.0000, 4.00] | ok |
| `regions.far_range.hue` | 276.70 | [255.00, 290.00] | ok |
| `regions.valley_floor.mean_luma` | 120.63 | [115.24, 126.02] | ok |
| `regions.valley_floor.chroma` | 37.11 | [33.15, 41.07] | ok |
| `regions.valley_floor.colour_delta_e` | 0.0020 | [0.0000, 3.00] | ok |
| `regions.valley_floor.hue` | 113.92 | [100.00, 140.00] | ok |
| `regions.near_cloud.mean_luma` | 203.73 | [197.99, 209.47] | ok |
| `regions.near_cloud.chroma` | 3.69 | [2.09, 5.29] | ok |
| `regions.near_cloud.colour_delta_e` | 0.0057 | [0.0000, 4.00] | ok |
| `regions.cloud_specks.speckle` | 0.0000 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.0000 | <= 0.0500 | ok |
| `relations[0] (far_range - valley_floor lab_b)` | -43.98 | <= -30.00 | ok |

</details>

