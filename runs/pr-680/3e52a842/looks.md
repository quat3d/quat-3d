### Look targets

Renderer `lavapipe`: each capture against `tests/looks/<scene>.json` (`scripts/look_targets.py`; bless: docs/DEVELOPMENT.md, "Look targets").

| Scene | Look | Checks | FLIP mean | Failed |
|---|---|---|---|---|
| `showcase-editor` | pass | 11/11 | 0.0015 | - |
| `editor-inspector` | pass | 11/11 | 0.0017 | - |
| `showcase` | pass | 11/11 | 0.0018 | - |
| `terrain` | pass | 11/11 | 0.0019 | - |
| `physics` | pass | 11/11 | 0.0037 | - |
| `cinematic` | pass | 27/27 | 0.0000 | - |
| `sunrise` | pass | 11/11 | 0.0022 | - |
| `noon` | pass | 11/11 | 0.0016 | - |
| `sunset` | pass | 11/11 | 0.0042 | - |
| `twilight` | pass | 15/15 | 0.0017 | - |
| `night` | pass | 12/12 | 0.0020 | - |
| `editor-time-of-day` | pass | 11/11 | 0.0023 | - |
| `showcase-hdri` | pass | 11/11 | 0.0028 | - |
| `mountain-forest` | pass | 12/12 | 0.0000 | - |
| `clouds-clear` | pass | 24/24 | 0.0040 | - |
| `clouds-cumulus` | pass | 24/24 | 0.0045 | - |
| `clouds-overcast` | pass | 21/21 | 0.0037 | - |
| `clouds-sunset` | pass | 24/24 | 0.0033 | - |
| `clouds-inside-layer` | pass | 19/19 | 0.0029 | - |
| `foggy-valley` | pass | 11/11 | 0.0034 | - |
| `vista-haze-noon` | pass | 26/26 | 0.0035 | - |
| `vista-haze-sunset` | pass | 30/30 | 0.0025 | - |
| `ocean-afternoon` | pass | 11/11 | 0.0049 | - |
| `ocean-buoyancy` | pass | 18/18 | 0.0129 | - |
| `ocean-coast` | pass | 11/11 | 0.0049 | - |
| `ocean-sunset` | pass | 11/11 | 0.0059 | - |
| `terrain-materials` | pass | 13/13 | 0.0050 | - |
| `terrain-forest` | pass | 11/11 | 0.0116 | - |
| `biome-forest` | pass | 11/11 | 0.0000 | - |
| `gi-room` | no target | 0/0 | - | - |
| `decals-courtyard` | pass | 38/38 | 0.0000 | - |
| `gi-room-off` | no target | 0/0 | - | - |
| `gi-room-media` | no target | 0/0 | - | - |
| `gi-room-media-off` | no target | 0/0 | - | - |
| `rain-third-person` | pass | 11/11 | 0.0007 | - |
| `rain-looking-down` | pass | 11/11 | 0.0018 | - |
| `snowfall` | **FAIL** | 18/21 | 0.0499 | reference.flip_mean 0.0499 outside <= 0.0150; reference.flip_p99 0.4371 outside <= 0.1200; regions.porch_floor.mean_luma 45.17 outside [45.28, 49.28] |
| `storm-lightning` | pass | 11/11 | 0.0000 | - |
| `procedural-village` | pass | 11/11 | 0.0023 | - |
| `horizon` | pass | 11/11 | 0.0068 | - |
| `terrain-edits` | pass | 11/11 | 0.0044 | - |
| `season-spring` | pass | 22/22 | 0.0031 | - |
| `season-summer` | pass | 23/23 | 0.0000 | - |
| `season-autumn` | pass | 22/22 | 0.0033 | - |
| `season-winter` | **FAIL** | 17/20 | 0.0566 | reference.flip_mean 0.0566 outside <= 0.0150; reference.flip_p99 0.1834 outside <= 0.1200; global.p5_luma 107.62 outside [101.64, 107.32] |
| `follow-wall` | no target | 0/0 | - | - |
| `scatter-curves` | pass | 11/11 | 0.0023 | - |
| `morph-birds` | no target | 0/0 | - | - |
| `foliage-backlit` | pass | 11/11 | 0.0000 | - |
| `parallax-courtyard` | pass | 11/11 | 0.0122 | - |
| `parallax-courtyard-off` | pass | 11/11 | 0.0035 | - |
| `parallax-closeup` | pass | 11/11 | 0.0167 | - |
| `parallax-closeup-off` | pass | 11/11 | 0.0031 | - |
| `foliage-frontlit` | pass | 11/11 | 0.0000 | - |
| `vista` | pass | 23/23 | 0.0056 | - |
| `vista-valley` | pass | 29/29 | 0.0048 | - |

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
| `reference.flip_mean` | 0.0017 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0166 | <= 0.2500 | ok |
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
| `reference.flip_mean` | 0.0019 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0127 | <= 0.2500 | ok |
| `global.mean_luma` | 138.81 | [132.00, 145.62] | ok |
| `global.median_luma` | 156.80 | [149.06, 164.54] | ok |
| `global.p5_luma` | 83.33 | [79.33, 87.33] | ok |
| `global.p95_luma` | 160.23 | [152.43, 168.03] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1187 | [0.1072, 0.1302] | ok |
| `global.chroma` | 12.25 | [10.75, 13.75] | ok |
| `global.noise` | 3.53 | [2.65, 4.40] | ok |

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
| `reference.flip_mean` | 0.0020 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0156 | <= 0.2500 | ok |
| `global.mean_luma` | 25.63 | [24.14, 27.14] | ok |
| `global.median_luma` | 4.93 | [3.43, 6.43] | ok |
| `global.p5_luma` | 0.9278 | [-3.07, 4.93] | ok |
| `global.p95_luma` | 71.00 | [67.00, 75.00] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.4571 | [0.3402, 0.5722] | ok |
| `global.contrast` | 0.1153 | [0.1047, 0.1259] | ok |
| `global.chroma` | 0.5116 | [-0.9885, 2.01] | ok |
| `global.noise` | 1.65 | [1.15, 2.15] | ok |
| `regions.ground.mean_luma` | 2.55 | >= 2.00 | ok |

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
| `global.mean_luma` | 128.77 | [125.90, 135.23] | ok |
| `global.median_luma` | 132.51 | [124.83, 140.19] | ok |
| `global.p5_luma` | 27.33 | [23.33, 31.33] | ok |
| `global.p95_luma` | 239.11 | [228.51, 249.71] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2655 | [0.2395, 0.2915] | ok |
| `global.chroma` | 23.34 | [21.28, 25.40] | ok |
| `global.noise` | 8.60 | [5.83, 11.37] | ok |
| `regions.snowcaps.near_white` | 0.2891 | [0.1891, 0.3891] | ok |

</details>

<details><summary><code>clouds-clear</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0040 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0141 | <= 0.1200 | ok |
| `global.mean_luma` | 138.98 | [134.86, 143.12] | ok |
| `global.median_luma` | 140.88 | [136.65, 145.13] | ok |
| `global.p5_luma` | 83.61 | [81.07, 86.15] | ok |
| `global.p95_luma` | 203.90 | [198.17, 209.63] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1466 | [0.1385, 0.1547] | ok |
| `global.chroma` | 28.01 | [26.30, 29.72] | ok |
| `global.noise` | 2.54 | [2.13, 2.96] | ok |
| `regions.zenith.mean_luma` | 101.31 | [97.18, 105.44] | ok |
| `regions.zenith.chroma` | 34.33 | [30.90, 37.76] | ok |
| `regions.zenith.colour_delta_e` | 0.0042 | [0.0000, 3.00] | ok |
| `regions.zenith.hue` | 274.31 | [260.00, 290.00] | ok |
| `regions.horizon.mean_luma` | 182.90 | [175.52, 190.28] | ok |
| `regions.horizon.chroma` | 17.73 | [15.98, 19.48] | ok |
| `regions.horizon.colour_delta_e` | 0.0052 | [0.0000, 3.00] | ok |
| `regions.horizon.hue` | 244.82 | [230.00, 260.00] | ok |
| `regions.ground.mean_luma` | 159.52 | [153.11, 165.93] | ok |
| `regions.ground.chroma` | 38.70 | [34.82, 42.58] | ok |
| `regions.ground.colour_delta_e` | 0.0040 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 105.22 | [95.00, 115.00] | ok |
| `relations[0] (horizon - zenith mean_luma)` | 81.59 | >= 50.00 | ok |

</details>

<details><summary><code>clouds-cumulus</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0045 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0165 | <= 0.1200 | ok |
| `global.mean_luma` | 135.62 | [131.48, 139.76] | ok |
| `global.median_luma` | 138.26 | [134.02, 142.50] | ok |
| `global.p5_luma` | 70.46 | [67.90, 73.02] | ok |
| `global.p95_luma` | 220.07 | [214.38, 225.76] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1771 | [0.1689, 0.1853] | ok |
| `global.chroma` | 25.81 | [24.13, 27.49] | ok |
| `global.noise` | 2.48 | [2.05, 2.90] | ok |
| `regions.zenith.mean_luma` | 85.84 | [81.69, 89.97] | ok |
| `regions.zenith.chroma` | 33.99 | [30.56, 37.42] | ok |
| `regions.zenith.colour_delta_e` | 0.0039 | [0.0000, 3.00] | ok |
| `regions.zenith.hue` | 277.17 | [260.00, 290.00] | ok |
| `regions.clouds.mean_luma` | 192.82 | [186.90, 198.74] | ok |
| `regions.clouds.chroma` | 8.35 | [6.27, 10.43] | ok |
| `regions.clouds.colour_delta_e` | 0.0035 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 152.86 | [146.38, 159.36] | ok |
| `regions.ground.chroma` | 40.68 | [36.67, 44.67] | ok |
| `regions.ground.colour_delta_e` | 0.0017 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 104.40 | [95.00, 115.00] | ok |
| `relations[0] (clouds - zenith mean_luma)` | 106.99 | >= 25.00 | ok |
| `relations[1] (zenith - clouds chroma)` | 25.64 | >= 8.00 | ok |

</details>

<details><summary><code>clouds-overcast</code>: 21/21</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0037 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0142 | <= 0.1200 | ok |
| `global.mean_luma` | 137.67 | [133.50, 141.84] | ok |
| `global.median_luma` | 151.63 | [147.80, 155.46] | ok |
| `global.p5_luma` | 62.07 | [59.67, 64.47] | ok |
| `global.p95_luma` | 206.49 | [199.77, 213.21] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2171 | [0.2057, 0.2285] | ok |
| `global.chroma` | 8.00 | [7.04, 8.97] | ok |
| `global.noise` | 1.58 | [1.18, 1.98] | ok |
| `regions.clouds.mean_luma` | 201.95 | [193.63, 210.27] | ok |
| `regions.clouds.chroma` | 2.92 | [1.42, 4.42] | ok |
| `regions.clouds.colour_delta_e` | 0.0044 | [0.0000, 4.00] | ok |
| `regions.zenith.mean_luma` | 194.75 | [190.73, 198.77] | ok |
| `regions.zenith.chroma` | 2.26 | <= 8.00 | ok |
| `regions.zenith.colour_delta_e` | 0.0059 | [0.0000, 3.00] | ok |
| `regions.ground.mean_luma` | 75.62 | [72.16, 79.08] | ok |
| `regions.ground.chroma` | 23.80 | [21.92, 25.68] | ok |
| `regions.ground.colour_delta_e` | 0.0038 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 107.74 | [100.00, 130.00] | ok |

</details>

<details><summary><code>clouds-sunset</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0033 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0117 | <= 0.1200 | ok |
| `global.mean_luma` | 114.74 | [111.21, 118.27] | ok |
| `global.median_luma` | 107.84 | [103.87, 111.81] | ok |
| `global.p5_luma` | 55.42 | [53.02, 57.82] | ok |
| `global.p95_luma` | 218.04 | [211.98, 224.10] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2081 | [0.1941, 0.2221] | ok |
| `global.chroma` | 25.31 | [24.41, 26.21] | ok |
| `global.noise` | 1.87 | [1.56, 2.18] | ok |
| `regions.sky.mean_luma` | 104.30 | [98.78, 109.82] | ok |
| `regions.sky.chroma` | 20.88 | [18.88, 22.88] | ok |
| `regions.sky.colour_delta_e` | 0.0037 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 278.04 | [260.00, 290.00] | ok |
| `regions.lit_clouds.mean_luma` | 223.14 | [216.06, 230.22] | ok |
| `regions.lit_clouds.chroma` | 38.84 | [37.18, 40.50] | ok |
| `regions.lit_clouds.colour_delta_e` | 0.0017 | [0.0000, 4.00] | ok |
| `regions.lit_clouds.hue` | 94.32 | [20.00, 100.00] | ok |
| `regions.ground.mean_luma` | 60.31 | [58.31, 62.31] | ok |
| `regions.ground.chroma` | 29.74 | [28.24, 31.24] | ok |
| `regions.ground.colour_delta_e` | 0.0050 | [0.0000, 3.00] | ok |
| `relations[0] (lit_clouds - sky lab_b)` | 59.31 | >= 40.00 | ok |
| `relations[1] (sky - ground mean_luma)` | 43.99 | >= 30.00 | ok |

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
| `reference.flip_mean` | 0.0034 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0238 | <= 0.2500 | ok |
| `global.mean_luma` | 133.98 | [127.21, 140.73] | ok |
| `global.median_luma` | 148.83 | [141.61, 156.05] | ok |
| `global.p5_luma` | 41.83 | [37.83, 45.83] | ok |
| `global.p95_luma` | 209.60 | [198.50, 220.70] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2145 | [0.1910, 0.2380] | ok |
| `global.chroma` | 10.05 | [8.55, 11.55] | ok |
| `global.noise` | 1.53 | [1.03, 2.03] | ok |

</details>

<details><summary><code>vista-haze-noon</code>: 26/26</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0035 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0137 | <= 0.1200 | ok |
| `global.mean_luma` | 140.37 | [136.25, 144.49] | ok |
| `global.median_luma` | 120.66 | [116.64, 124.68] | ok |
| `global.p5_luma` | 87.88 | [84.96, 90.80] | ok |
| `global.p95_luma` | 207.01 | [201.63, 212.39] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1580 | [0.1520, 0.1640] | ok |
| `global.chroma` | 10.94 | [10.04, 11.84] | ok |
| `global.noise` | 1.34 | [1.04, 1.64] | ok |
| `global.horizon_step` | 11.79 | <= 40.00 | ok |
| `regions.sky.mean_luma` | 137.90 | [133.36, 142.44] | ok |
| `regions.sky.chroma` | 15.49 | [13.28, 17.68] | ok |
| `regions.sky.colour_delta_e` | 0.0042 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 279.39 | [260.00, 290.00] | ok |
| `regions.far_haze.mean_luma` | 156.74 | [150.18, 163.30] | ok |
| `regions.far_haze.chroma` | 11.76 | [10.26, 13.26] | ok |
| `regions.far_haze.colour_delta_e` | 0.0052 | [0.0000, 3.00] | ok |
| `regions.far_haze.hue` | 262.90 | [245.00, 275.00] | ok |
| `regions.near_ground.mean_luma` | 108.42 | [103.42, 113.42] | ok |
| `regions.near_ground.chroma` | 14.86 | [13.36, 16.36] | ok |
| `regions.near_ground.colour_delta_e` | 0.0022 | [0.0000, 4.00] | ok |
| `regions.near_ground.hue` | 124.79 | [110.00, 145.00] | ok |
| `relations[0] (far_haze - near_ground lab_b)` | -23.12 | <= -15.00 | ok |
| `relations[1] (far_haze - near_ground mean_luma)` | 48.32 | >= 20.00 | ok |

</details>

<details><summary><code>vista-haze-sunset</code>: 30/30</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0025 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0107 | <= 0.1200 | ok |
| `global.mean_luma` | 119.49 | [115.97, 123.01] | ok |
| `global.median_luma` | 96.61 | [93.48, 99.76] | ok |
| `global.p5_luma` | 53.17 | [50.77, 55.57] | ok |
| `global.p95_luma` | 213.69 | [207.68, 219.68] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2201 | [0.2095, 0.2307] | ok |
| `global.chroma` | 23.57 | [22.67, 24.47] | ok |
| `global.noise` | 1.49 | [1.19, 1.79] | ok |
| `global.horizon_step` | 20.44 | <= 40.00 | ok |
| `regions.sky_sun.mean_luma` | 225.01 | [217.76, 232.26] | ok |
| `regions.sky_sun.chroma` | 30.00 | [28.11, 31.89] | ok |
| `regions.sky_sun.colour_delta_e` | 0.0015 | [0.0000, 4.00] | ok |
| `regions.sky_sun.hue` | 93.54 | [60.00, 95.00] | ok |
| `regions.far_haze.mean_luma` | 110.71 | [105.32, 116.10] | ok |
| `regions.far_haze.chroma` | 18.74 | [17.24, 20.24] | ok |
| `regions.far_haze.colour_delta_e` | 0.0029 | [0.0000, 4.00] | ok |
| `regions.far_haze.hue` | 65.61 | [45.00, 85.00] | ok |
| `regions.near_ground.mean_luma` | 59.76 | [56.89, 62.63] | ok |
| `regions.near_ground.chroma` | 20.53 | [19.03, 22.03] | ok |
| `regions.near_ground.colour_delta_e` | 0.0047 | [0.0000, 3.00] | ok |
| `regions.near_ground.hue` | 68.69 | [55.00, 95.00] | ok |
| `regions.near_clouds.mean_luma` | 156.90 | [151.71, 162.09] | ok |
| `regions.near_clouds.chroma` | 29.64 | [28.02, 31.26] | ok |
| `regions.near_clouds.colour_delta_e` | 0.0046 | [0.0000, 4.00] | ok |
| `regions.cloud_specks.speckle` | 0.0000 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.0117 | <= 0.0500 | ok |
| `relations[0] (sky_sun - near_ground mean_luma)` | 165.25 | >= 70.00 | ok |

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
| `reference.flip_mean` | 0.0049 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0185 | <= 0.2500 | ok |
| `global.mean_luma` | 147.88 | [140.61, 155.15] | ok |
| `global.median_luma` | 129.25 | [123.02, 135.52] | ok |
| `global.p5_luma` | 94.22 | [89.79, 98.65] | ok |
| `global.p95_luma` | 242.00 | [229.90, 254.10] | ok |
| `global.clipped` | 0.0140 | [0.0040, 0.0240] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1903 | [0.1706, 0.2100] | ok |
| `global.chroma` | 13.16 | [11.43, 14.89] | ok |
| `global.noise` | 6.43 | [4.82, 8.04] | ok |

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
| `reference.flip_mean` | 0.0050 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0151 | <= 0.2500 | ok |
| `global.mean_luma` | 137.73 | [130.91, 144.55] | ok |
| `global.median_luma` | 142.86 | [135.94, 149.78] | ok |
| `global.p5_luma` | 48.15 | [44.15, 52.15] | ok |
| `global.p95_luma` | 216.42 | [205.72, 227.12] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1897 | [0.1698, 0.2096] | ok |
| `global.chroma` | 17.79 | [15.55, 20.03] | ok |
| `global.noise` | 4.90 | [3.56, 6.24] | ok |
| `regions.cloud_specks.speckle` | 0.0000 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.0147 | <= 0.0500 | ok |

</details>

<details><summary><code>terrain-forest</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0116 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0319 | <= 0.2500 | ok |
| `global.mean_luma` | 141.82 | [134.90, 148.74] | ok |
| `global.median_luma` | 154.84 | [146.98, 162.72] | ok |
| `global.p5_luma` | 49.98 | [45.97, 53.97] | ok |
| `global.p95_luma` | 233.07 | [223.10, 243.04] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1965 | [0.1772, 0.2156] | ok |
| `global.chroma` | 25.52 | [22.87, 28.07] | ok |
| `global.noise` | 11.80 | [8.74, 14.76] | ok |

</details>

<details><summary><code>biome-forest</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 145.64 | [138.36, 152.92] | ok |
| `global.median_luma` | 144.13 | [136.92, 151.34] | ok |
| `global.p5_luma` | 54.30 | [50.30, 58.30] | ok |
| `global.p95_luma` | 238.07 | [226.17, 249.97] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2356 | [0.2120, 0.2592] | ok |
| `global.chroma` | 20.03 | [18.03, 22.03] | ok |
| `global.noise` | 7.58 | [5.68, 9.48] | ok |

</details>

<details><summary><code>decals-courtyard</code>: 38/38</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 144.93 | [137.68, 152.18] | ok |
| `global.median_luma` | 120.77 | [114.69, 126.85] | ok |
| `global.p5_luma` | 117.70 | [111.77, 123.63] | ok |
| `global.p95_luma` | 209.37 | [198.87, 219.87] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1564 | [0.1409, 0.1719] | ok |
| `global.chroma` | 7.09 | [5.59, 8.59] | ok |
| `global.noise` | 2.89 | [2.22, 3.57] | ok |
| `regions.moss.mean_luma` | 91.09 | [87.42, 94.76] | ok |
| `regions.moss.colour_delta_e` | 0.0034 | [0.0000, 4.00] | ok |
| `regions.moss.hue` | 127.72 | [110.00, 145.00] | ok |
| `regions.wall.mean_luma` | 186.58 | [179.08, 194.08] | ok |
| `regions.wall.colour_delta_e` | 0.0040 | [0.0000, 3.00] | ok |
| `regions.grate.mean_luma` | 72.07 | [69.17, 74.97] | ok |
| `regions.grate.colour_delta_e` | 0.0035 | [0.0000, 4.00] | ok |
| `regions.oil.mean_luma` | 90.21 | [86.59, 93.83] | ok |
| `regions.oil.colour_delta_e` | 0.0041 | [0.0000, 4.00] | ok |
| `regions.crate_side.mean_luma` | 121.05 | [116.17, 125.93] | ok |
| `regions.crate_side.chroma` | 35.74 | >= 25.00 | ok |
| `regions.crate_side.colour_delta_e` | 0.0036 | [0.0000, 3.00] | ok |
| `regions.arrow_head.mean_luma` | 214.24 | [205.64, 222.84] | ok |
| `regions.arrow_head.colour_delta_e` | 0.0044 | [0.0000, 3.00] | ok |
| `regions.arrow_shaft.mean_luma` | 201.04 | [192.96, 209.12] | ok |
| `regions.arrow_shaft.colour_delta_e` | 0.0041 | [0.0000, 3.00] | ok |
| `regions.crack.mean_luma` | 100.14 | [96.12, 104.16] | ok |
| `regions.crack.colour_delta_e` | 0.0080 | [0.0000, 4.00] | ok |
| `regions.floor.mean_luma` | 128.85 | [124.02, 133.68] | ok |
| `regions.floor.colour_delta_e` | 0.0049 | [0.0000, 3.00] | ok |
| `relations[0] (moss - wall chroma)` | 15.32 | >= 10.00 | ok |
| `relations[1] (floor - grate mean_luma)` | 56.78 | >= 30.00 | ok |
| `relations[2] (floor - oil mean_luma)` | 38.65 | >= 18.00 | ok |
| `relations[3] (crate_side - oil mean_luma)` | 30.84 | >= 20.00 | ok |
| `relations[4] (arrow_head - floor mean_luma)` | 85.38 | >= 60.00 | ok |
| `relations[5] (arrow_shaft - floor mean_luma)` | 72.18 | >= 55.00 | ok |
| `relations[6] (floor - crack mean_luma)` | 28.71 | >= 12.00 | ok |

</details>

<details><summary><code>rain-third-person</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0007 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0075 | <= 0.2500 | ok |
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
| `reference.flip_mean` | 0.0018 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0103 | <= 0.2500 | ok |
| `global.mean_luma` | 140.81 | [133.77, 147.85] | ok |
| `global.median_luma` | 134.15 | [127.44, 140.86] | ok |
| `global.p5_luma` | 100.21 | [95.19, 105.21] | ok |
| `global.p95_luma` | 199.28 | [189.32, 209.24] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1227 | [0.1104, 0.1350] | ok |
| `global.chroma` | 13.57 | [12.07, 15.07] | ok |
| `global.noise` | 4.78 | [3.59, 5.97] | ok |

</details>

<details><summary><code>snowfall</code>: 18/21</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0499 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.4371 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 138.27 | [133.74, 141.98] | ok |
| `global.median_luma` | 148.43 | [143.19, 153.09] | ok |
| `global.p5_luma` | 38.14 | [34.25, 39.05] | ok |
| `global.p95_luma` | 168.42 | [162.18, 172.66] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1388 | [0.1285, 0.1505] | ok |
| `global.chroma` | 2.73 | [1.83, 3.63] | ok |
| `global.noise` | 2.65 | [2.40, 3.48] | ok |
| `regions.sky.mean_luma` | 153.30 | [147.84, 157.34] | ok |
| `regions.sky.chroma` | 1.91 | <= 8.00 | ok |
| `regions.sky.colour_delta_e` | 0.2291 | [0.0000, 3.00] | ok |
| `regions.snow.mean_luma` | 149.73 | [142.17, 155.91] | ok |
| `regions.snow.chroma` | 0.7902 | <= 12.00 | ok |
| `regions.snow.colour_delta_e` | 0.2249 | [0.0000, 3.00] | ok |
| `regions.porch_floor.mean_luma` | 45.17 | [45.28, 49.28] | **FAIL** |
| `regions.porch_floor.chroma` | 14.41 | [12.42, 15.42] | ok |
| `regions.porch_floor.colour_delta_e` | 0.6569 | [0.0000, 5.00] | ok |
| `relations[0] (snow - porch_floor lab_l)` | 43.23 | >= 40.00 | ok |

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
| `reference.flip_mean` | 0.0068 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0213 | <= 0.2500 | ok |
| `global.mean_luma` | 137.51 | [130.77, 144.25] | ok |
| `global.median_luma` | 134.67 | [127.69, 141.65] | ok |
| `global.p5_luma` | 71.44 | [67.44, 75.44] | ok |
| `global.p95_luma` | 222.49 | [212.73, 232.25] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1701 | [0.1535, 0.1867] | ok |
| `global.chroma` | 15.27 | [13.52, 17.00] | ok |
| `global.noise` | 7.20 | [5.13, 9.27] | ok |

</details>

<details><summary><code>terrain-edits</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0044 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0164 | <= 0.2500 | ok |
| `global.mean_luma` | 136.47 | [129.82, 143.12] | ok |
| `global.median_luma` | 139.89 | [133.07, 146.71] | ok |
| `global.p5_luma` | 48.49 | [44.42, 52.42] | ok |
| `global.p95_luma` | 224.58 | [214.14, 234.74] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1919 | [0.1733, 0.2105] | ok |
| `global.chroma` | 30.19 | [27.02, 33.36] | ok |
| `global.noise` | 13.16 | [9.48, 16.84] | ok |

</details>

<details><summary><code>season-spring</code>: 22/22</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0031 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0152 | <= 0.1200 | ok |
| `global.mean_luma` | 140.46 | [136.34, 144.58] | ok |
| `global.median_luma` | 129.20 | [125.34, 133.06] | ok |
| `global.p5_luma` | 39.35 | [36.95, 41.75] | ok |
| `global.p95_luma` | 230.28 | [223.14, 237.42] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.3008 | [0.2844, 0.3172] | ok |
| `global.chroma` | 6.74 | [5.84, 7.64] | ok |
| `global.noise` | 4.30 | [3.46, 5.14] | ok |
| `regions.sky.mean_luma` | 228.57 | [220.39, 236.75] | ok |
| `regions.sky.chroma` | 1.34 | [-0.1624, 2.84] | ok |
| `regions.sky.colour_delta_e` | 0.0063 | [0.0000, 4.00] | ok |
| `regions.peaks.mean_luma` | 122.34 | [116.33, 128.35] | ok |
| `regions.peaks.chroma` | 2.61 | [1.11, 4.11] | ok |
| `regions.peaks.colour_delta_e` | 0.0031 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 78.87 | [76.57, 81.15] | ok |
| `regions.ground.chroma` | 15.58 | [13.45, 17.71] | ok |
| `regions.ground.colour_delta_e` | 0.0076 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 117.32 | [110.00, 145.00] | ok |
| `relations[0] (peaks / ground mean_luma)` | 1.55 | >= 1.20 | ok |

</details>

<details><summary><code>season-summer</code>: 23/23</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 132.79 | [128.84, 136.74] | ok |
| `global.median_luma` | 142.92 | [138.49, 147.35] | ok |
| `global.p5_luma` | 58.42 | [56.02, 60.82] | ok |
| `global.p95_luma` | 189.53 | [183.66, 195.40] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1647 | [0.1531, 0.1763] | ok |
| `global.chroma` | 23.57 | [22.24, 24.90] | ok |
| `global.noise` | 6.37 | [5.19, 7.55] | ok |
| `regions.sky.mean_luma` | 147.89 | [141.70, 154.08] | ok |
| `regions.sky.chroma` | 30.56 | [27.61, 33.51] | ok |
| `regions.sky.colour_delta_e` | 0.0017 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 261.91 | [245.00, 275.00] | ok |
| `regions.peaks.mean_luma` | 161.46 | [154.91, 168.01] | ok |
| `regions.peaks.chroma` | 11.04 | [9.54, 12.54] | ok |
| `regions.peaks.colour_delta_e` | 0.0028 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 83.62 | [80.80, 86.44] | ok |
| `regions.ground.chroma` | 30.01 | [27.41, 32.61] | ok |
| `regions.ground.colour_delta_e` | 0.0043 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 115.26 | [100.00, 135.00] | ok |
| `relations[0] (peaks - ground mean_luma)` | 77.84 | >= 60.00 | ok |

</details>

<details><summary><code>season-autumn</code>: 22/22</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0033 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0137 | <= 0.1200 | ok |
| `global.mean_luma` | 129.84 | [126.01, 133.67] | ok |
| `global.median_luma` | 146.19 | [141.82, 150.56] | ok |
| `global.p5_luma` | 19.70 | [17.30, 22.10] | ok |
| `global.p95_luma` | 200.98 | [194.92, 207.04] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0004 | [-0.0056, 0.0064] | ok |
| `global.contrast` | 0.2421 | [0.2279, 0.2563] | ok |
| `global.chroma` | 7.55 | [6.65, 8.45] | ok |
| `global.noise` | 2.49 | [1.77, 3.20] | ok |
| `regions.sky.mean_luma` | 150.44 | [145.30, 155.58] | ok |
| `regions.sky.chroma` | 8.40 | <= 15.00 | ok |
| `regions.sky.colour_delta_e` | 0.0062 | [0.0000, 4.00] | ok |
| `regions.peaks.mean_luma` | 187.74 | [180.42, 195.06] | ok |
| `regions.peaks.chroma` | 6.89 | [5.39, 8.39] | ok |
| `regions.peaks.colour_delta_e` | 0.0019 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 49.88 | [47.88, 51.88] | ok |
| `regions.ground.chroma` | 7.92 | [6.42, 9.42] | ok |
| `regions.ground.red_minus_green` | 4.00 | >= -3.00 | ok |
| `regions.ground.colour_delta_e` | 0.0059 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 94.47 | [75.00, 115.00] | ok |

</details>

<details><summary><code>season-winter</code>: 17/20</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0566 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.1834 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 138.84 | [134.45, 142.71] | ok |
| `global.median_luma` | 139.12 | [136.09, 144.01] | ok |
| `global.p5_luma` | 107.62 | [101.64, 107.32] | **FAIL** |
| `global.p95_luma` | 174.97 | [170.91, 182.61] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.0916 | [0.0888, 0.1034] | ok |
| `global.chroma` | 6.54 | [5.62, 7.42] | ok |
| `global.noise` | 2.84 | [2.64, 4.28] | ok |
| `regions.sky.mean_luma` | 150.96 | [147.94, 157.44] | ok |
| `regions.sky.chroma` | 6.84 | <= 15.00 | ok |
| `regions.sky.colour_delta_e` | 0.5606 | [0.0000, 3.00] | ok |
| `regions.peaks.mean_luma` | 160.89 | [153.32, 166.26] | ok |
| `regions.peaks.chroma` | 7.27 | [5.83, 8.83] | ok |
| `regions.peaks.colour_delta_e` | 0.3330 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 113.04 | [106.00, 116.22] | ok |
| `regions.ground.chroma` | 6.61 | <= 12.00 | ok |
| `regions.ground.colour_delta_e` | 0.7916 | [0.0000, 3.00] | ok |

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
| `reference.flip_mean` | 0.0056 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0188 | <= 0.1200 | ok |
| `global.mean_luma` | 140.76 | [136.61, 144.91] | ok |
| `global.median_luma` | 128.44 | [124.44, 132.48] | ok |
| `global.p5_luma` | 80.39 | [77.96, 82.80] | ok |
| `global.p95_luma` | 224.70 | [218.78, 230.62] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1766 | [0.1686, 0.1846] | ok |
| `global.chroma` | 14.29 | [13.25, 15.33] | ok |
| `global.noise` | 5.67 | [4.64, 6.70] | ok |
| `regions.sky.mean_luma` | 128.40 | [123.10, 133.70] | ok |
| `regions.sky.chroma` | 25.24 | [22.43, 28.05] | ok |
| `regions.sky.colour_delta_e` | 0.0045 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 274.93 | [255.00, 285.00] | ok |
| `regions.far_range.mean_luma` | 147.96 | [141.57, 154.33] | ok |
| `regions.far_range.chroma` | 8.43 | [6.93, 9.93] | ok |
| `regions.far_range.colour_delta_e` | 0.0025 | [0.0000, 4.00] | ok |
| `regions.near_slopes.mean_luma` | 111.39 | [106.53, 116.25] | ok |
| `regions.near_slopes.chroma` | 22.51 | [20.69, 24.35] | ok |
| `regions.near_slopes.colour_delta_e` | 0.0028 | [0.0000, 3.00] | ok |
| `regions.near_slopes.hue` | 102.70 | [90.00, 120.00] | ok |
| `relations[0] (far_range - near_slopes lab_b)` | -25.50 | <= -15.00 | ok |

</details>

<details><summary><code>vista-valley</code>: 29/29</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0048 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0160 | <= 0.1200 | ok |
| `global.mean_luma` | 144.79 | [140.58, 149.00] | ok |
| `global.median_luma` | 129.79 | [125.70, 133.88] | ok |
| `global.p5_luma` | 88.36 | [85.77, 90.87] | ok |
| `global.p95_luma` | 228.63 | [222.57, 234.69] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1664 | [0.1593, 0.1735] | ok |
| `global.chroma` | 22.17 | [20.59, 23.75] | ok |
| `global.noise` | 3.15 | [2.56, 3.74] | ok |
| `regions.sky.mean_luma` | 93.57 | [88.75, 98.37] | ok |
| `regions.sky.chroma` | 32.63 | [29.39, 35.87] | ok |
| `regions.sky.colour_delta_e` | 0.0041 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 275.41 | [255.00, 285.00] | ok |
| `regions.far_range.mean_luma` | 100.01 | [95.92, 104.10] | ok |
| `regions.far_range.chroma` | 11.02 | [8.93, 13.11] | ok |
| `regions.far_range.colour_delta_e` | 0.0092 | [0.0000, 4.00] | ok |
| `regions.far_range.hue` | 278.59 | [255.00, 290.00] | ok |
| `regions.valley_floor.mean_luma` | 123.27 | [117.88, 128.66] | ok |
| `regions.valley_floor.chroma` | 38.68 | [34.72, 42.64] | ok |
| `regions.valley_floor.colour_delta_e` | 0.0018 | [0.0000, 3.00] | ok |
| `regions.valley_floor.hue` | 97.81 | [85.00, 110.00] | ok |
| `regions.near_cloud.mean_luma` | 201.34 | [195.60, 207.08] | ok |
| `regions.near_cloud.chroma` | 3.81 | [2.21, 5.41] | ok |
| `regions.near_cloud.colour_delta_e` | 0.0042 | [0.0000, 4.00] | ok |
| `regions.cloud_specks.speckle` | 0.0000 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.0149 | <= 0.0500 | ok |
| `relations[0] (far_range - valley_floor lab_b)` | -48.14 | <= -30.00 | ok |

</details>

