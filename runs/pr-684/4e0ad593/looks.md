### Look targets

Renderer `lavapipe`: each capture against `tests/looks/<scene>.json` (`scripts/look_targets.py`; bless: docs/DEVELOPMENT.md, "Look targets").

| Scene | Look | Checks | FLIP mean | Failed |
|---|---|---|---|---|
| `showcase-editor` | pass | 11/11 | 0.0015 | - |
| `editor-inspector` | pass | 11/11 | 0.0017 | - |
| `showcase` | pass | 11/11 | 0.0018 | - |
| `terrain` | pass | 11/11 | 0.0031 | - |
| `physics` | pass | 11/11 | 0.0047 | - |
| `cinematic` | pass | 27/27 | 0.0000 | - |
| `sunrise` | pass | 11/11 | 0.0022 | - |
| `noon` | pass | 11/11 | 0.0016 | - |
| `sunset` | pass | 11/11 | 0.0042 | - |
| `twilight` | pass | 15/15 | 0.0017 | - |
| `night` | pass | 12/12 | 0.0040 | - |
| `editor-time-of-day` | pass | 11/11 | 0.0023 | - |
| `showcase-hdri` | pass | 11/11 | 0.0028 | - |
| `mountain-forest` | pass | 12/12 | 0.0000 | - |
| `clouds-clear` | pass | 24/24 | 0.0132 | - |
| `clouds-cumulus` | pass | 24/24 | 0.0073 | - |
| `clouds-overcast` | pass | 21/21 | 0.0079 | - |
| `clouds-sunset` | pass | 24/24 | 0.0065 | - |
| `clouds-inside-layer` | pass | 19/19 | 0.0029 | - |
| `foggy-valley` | **FAIL** | 10/11 | 0.0523 | reference.flip_mean 0.0523 outside <= 0.0300 |
| `vista-haze-noon` | pass | 26/26 | 0.0000 | - |
| `vista-haze-sunset` | pass | 30/30 | 0.0000 | - |
| `ocean-afternoon` | pass | 11/11 | 0.0245 | - |
| `ocean-buoyancy` | pass | 18/18 | 0.0134 | - |
| `ocean-coast` | **FAIL** | 10/11 | 0.0372 | reference.flip_mean 0.0372 outside <= 0.0300 |
| `ocean-sunset` | **FAIL** | 10/11 | 0.0345 | reference.flip_mean 0.0345 outside <= 0.0300 |
| `terrain-materials` | pass | 13/13 | 0.0000 | - |
| `terrain-forest` | pass | 11/11 | 0.0000 | - |
| `biome-forest` | pass | 11/11 | 0.0036 | - |
| `gi-room` | no target | 0/0 | - | - |
| `decals-courtyard` | pass | 38/38 | 0.0000 | - |
| `gi-room-off` | no target | 0/0 | - | - |
| `gi-room-media` | no target | 0/0 | - | - |
| `gi-room-media-off` | no target | 0/0 | - | - |
| `rain-third-person` | **FAIL** | 7/11 | 0.2960 | reference.flip_mean 0.2960 outside <= 0.0300; reference.flip_p99 0.8331 outside <= 0.2500; global.p5_luma 54.82 outside [57.50, 65.50]; global.chroma 6.70 outside [7.40, 10.40] |
| `rain-looking-down` | **FAIL** | 4/11 | 0.3753 | reference.flip_mean 0.3753 outside <= 0.0300; reference.flip_p99 0.7337 outside <= 0.2500; global.p5_luma 83.63 outside [95.19, 105.21]; global.p95_luma 228.37 outside [189.32, 209.24]; global.contrast 0.1697 outside [0.1104, 0.1350]; global.chroma 10.82 outside [12.07, 15.07]; global.noise 2.92 outside [3.59, 5.97] |
| `snowfall` | **FAIL** | 12/21 | 0.2336 | reference.flip_mean 0.2336 outside <= 0.0150; reference.flip_p99 0.3187 outside <= 0.1200; global.chroma 8.63 outside [1.83, 3.63]; global.noise 3.65 outside [2.40, 3.48]; regions.sky.mean_luma 140.79 outside [147.84, 157.34]; regions.sky.colour_delta_e 7.06 outside [0.0000, 3.00]; regions.snow.colour_delta_e 8.62 outside [0.0000, 3.00]; regions.porch_floor.mean_luma 50.04 outside [45.28, 49.28]; regions.porch_floor.chroma 11.49 outside [12.42, 15.42] |
| `storm-lightning` | **FAIL** | 5/11 | 0.3222 | reference.flip_mean 0.3222 outside <= 0.0300; reference.flip_p99 0.8801 outside <= 0.2500; global.p5_luma 73.06 outside [74.66, 82.66]; global.contrast 0.1911 outside [0.1412, 0.1786]; global.chroma 9.02 outside [10.26, 13.26]; global.noise 5.00 outside [2.35, 4.30] |
| `procedural-village` | pass | 11/11 | 0.0023 | - |
| `horizon` | pass | 11/11 | 0.0073 | - |
| `terrain-edits` | pass | 11/11 | 0.0000 | - |
| `season-spring` | **FAIL** | 18/22 | 0.0804 | reference.flip_mean 0.0804 outside <= 0.0150; reference.flip_p99 0.5333 outside <= 0.1200; global.median_luma 121.00 outside [124.14, 131.86]; regions.ground.mean_luma 82.16 outside [75.87, 80.45] |
| `season-summer` | **FAIL** | 15/23 | 0.2052 | reference.flip_mean 0.2052 outside <= 0.0150; reference.flip_p99 0.4962 outside <= 0.1200; global.median_luma 138.20 outside [138.49, 147.35]; global.p5_luma 61.20 outside [55.95, 60.75]; global.contrast 0.1503 outside [0.1538, 0.1770]; regions.sky.mean_luma 137.69 outside [142.22, 154.60]; regions.sky.colour_delta_e 3.62 outside [0.0000, 3.00]; regions.peaks.chroma 12.54 outside [9.51, 12.51] |
| `season-autumn` | **FAIL** | 15/22 | 0.1867 | reference.flip_mean 0.1867 outside <= 0.0150; reference.flip_p99 0.7024 outside <= 0.1200; global.chroma 5.81 outside [6.58, 8.38]; regions.sky.mean_luma 133.89 outside [145.40, 155.68]; regions.sky.colour_delta_e 5.76 outside [0.0000, 4.00]; regions.peaks.chroma 3.14 outside [5.39, 8.39]; regions.ground.mean_luma 57.36 outside [47.48, 51.48] |
| `season-winter` | **FAIL** | 16/20 | 0.1012 | reference.flip_mean 0.1012 outside <= 0.0150; reference.flip_p99 0.1702 outside <= 0.1200; global.chroma 5.17 outside [5.62, 7.42]; regions.peaks.chroma 5.02 outside [5.83, 8.83] |
| `follow-wall` | no target | 0/0 | - | - |
| `scatter-curves` | pass | 11/11 | 0.0023 | - |
| `morph-birds` | no target | 0/0 | - | - |
| `foliage-backlit` | pass | 11/11 | 0.0115 | - |
| `parallax-courtyard` | pass | 11/11 | 0.0122 | - |
| `parallax-courtyard-off` | pass | 11/11 | 0.0035 | - |
| `parallax-closeup` | pass | 11/11 | 0.0167 | - |
| `parallax-closeup-off` | pass | 11/11 | 0.0031 | - |
| `foliage-frontlit` | pass | 11/11 | 0.0080 | - |
| `vista` | pass | 23/23 | 0.0057 | - |
| `vista-valley` | pass | 29/29 | 0.0054 | - |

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
| `reference.flip_mean` | 0.0031 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0197 | <= 0.2500 | ok |
| `global.mean_luma` | 138.85 | [132.04, 145.66] | ok |
| `global.median_luma` | 158.01 | [150.27, 165.75] | ok |
| `global.p5_luma` | 84.56 | [80.55, 88.55] | ok |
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
| `reference.flip_mean` | 0.0047 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0283 | <= 0.2500 | ok |
| `global.mean_luma` | 141.88 | [135.18, 148.62] | ok |
| `global.median_luma` | 146.79 | [139.75, 153.83] | ok |
| `global.p5_luma` | 102.01 | [97.51, 106.63] | ok |
| `global.p95_luma` | 180.87 | [173.47, 188.39] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0762 | [0.0662, 0.0862] | ok |
| `global.chroma` | 7.95 | [6.44, 9.44] | ok |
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
| `reference.flip_mean` | 0.0132 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0588 | <= 0.1200 | ok |
| `global.mean_luma` | 138.90 | [134.77, 143.03] | ok |
| `global.median_luma` | 140.68 | [136.39, 144.87] | ok |
| `global.p5_luma` | 84.43 | [81.93, 87.01] | ok |
| `global.p95_luma` | 204.88 | [199.17, 210.63] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1440 | [0.1359, 0.1521] | ok |
| `global.chroma` | 27.59 | [25.87, 29.29] | ok |
| `global.noise` | 2.28 | [1.96, 2.79] | ok |
| `regions.zenith.mean_luma` | 102.43 | [98.41, 106.67] | ok |
| `regions.zenith.chroma` | 34.31 | [30.88, 37.74] | ok |
| `regions.zenith.colour_delta_e` | 0.0473 | [0.0000, 3.00] | ok |
| `regions.zenith.hue` | 274.09 | [260.00, 290.00] | ok |
| `regions.horizon.mean_luma` | 183.98 | [176.73, 191.49] | ok |
| `regions.horizon.chroma` | 17.57 | [15.80, 19.30] | ok |
| `regions.horizon.colour_delta_e` | 0.0348 | [0.0000, 3.00] | ok |
| `regions.horizon.hue` | 244.57 | [230.00, 260.00] | ok |
| `regions.ground.mean_luma` | 155.50 | [149.08, 161.90] | ok |
| `regions.ground.chroma` | 37.13 | [33.24, 41.00] | ok |
| `regions.ground.colour_delta_e` | 0.0099 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 120.17 | [100.00, 140.00] | ok |
| `relations[0] (horizon - zenith mean_luma)` | 81.56 | >= 50.00 | ok |

</details>

<details><summary><code>clouds-cumulus</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0073 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0203 | <= 0.1200 | ok |
| `global.mean_luma` | 135.48 | [131.34, 139.62] | ok |
| `global.median_luma` | 137.11 | [132.89, 141.37] | ok |
| `global.p5_luma` | 71.53 | [68.97, 74.09] | ok |
| `global.p95_luma` | 220.35 | [214.66, 226.04] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1752 | [0.1670, 0.1834] | ok |
| `global.chroma` | 25.44 | [23.77, 27.13] | ok |
| `global.noise` | 2.28 | [1.86, 2.71] | ok |
| `regions.zenith.mean_luma` | 87.00 | [82.83, 91.11] | ok |
| `regions.zenith.chroma` | 34.05 | [30.62, 37.48] | ok |
| `regions.zenith.colour_delta_e` | 0.0163 | [0.0000, 3.00] | ok |
| `regions.zenith.hue` | 276.96 | [260.00, 290.00] | ok |
| `regions.clouds.mean_luma` | 193.74 | [187.80, 199.64] | ok |
| `regions.clouds.chroma` | 8.31 | [6.23, 10.39] | ok |
| `regions.clouds.colour_delta_e` | 0.0131 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 148.75 | [142.29, 155.27] | ok |
| `regions.ground.chroma` | 39.17 | [35.19, 43.19] | ok |
| `regions.ground.colour_delta_e` | 0.0128 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 119.06 | [100.00, 140.00] | ok |
| `relations[0] (clouds - zenith mean_luma)` | 106.74 | >= 25.00 | ok |
| `relations[1] (zenith - clouds chroma)` | 25.73 | >= 8.00 | ok |

</details>

<details><summary><code>clouds-overcast</code>: 21/21</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0079 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0284 | <= 0.1200 | ok |
| `global.mean_luma` | 137.66 | [133.49, 141.83] | ok |
| `global.median_luma` | 152.63 | [148.80, 156.46] | ok |
| `global.p5_luma` | 62.85 | [60.51, 65.31] | ok |
| `global.p95_luma` | 207.28 | [200.56, 214.00] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2214 | [0.2099, 0.2327] | ok |
| `global.chroma` | 8.00 | [7.05, 8.98] | ok |
| `global.noise` | 1.46 | [1.08, 1.89] | ok |
| `regions.clouds.mean_luma` | 202.78 | [194.44, 211.08] | ok |
| `regions.clouds.chroma` | 2.88 | [1.38, 4.38] | ok |
| `regions.clouds.colour_delta_e` | 0.0074 | [0.0000, 4.00] | ok |
| `regions.zenith.mean_luma` | 195.65 | [191.60, 199.64] | ok |
| `regions.zenith.chroma` | 2.23 | <= 8.00 | ok |
| `regions.zenith.colour_delta_e` | 0.0240 | [0.0000, 3.00] | ok |
| `regions.ground.mean_luma` | 72.70 | [69.26, 76.18] | ok |
| `regions.ground.chroma` | 23.86 | [22.01, 25.77] | ok |
| `regions.ground.colour_delta_e` | 0.0135 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 125.44 | [100.00, 130.00] | ok |

</details>

<details><summary><code>clouds-sunset</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0065 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0205 | <= 0.1200 | ok |
| `global.mean_luma` | 114.61 | [111.07, 118.13] | ok |
| `global.median_luma` | 108.91 | [104.87, 112.81] | ok |
| `global.p5_luma` | 53.23 | [50.84, 55.64] | ok |
| `global.p95_luma` | 218.69 | [212.62, 224.74] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2124 | [0.1983, 0.2263] | ok |
| `global.chroma` | 23.90 | [23.03, 24.83] | ok |
| `global.noise` | 1.84 | [1.54, 2.15] | ok |
| `regions.sky.mean_luma` | 105.33 | [99.78, 110.82] | ok |
| `regions.sky.chroma` | 20.90 | [18.90, 22.90] | ok |
| `regions.sky.colour_delta_e` | 0.0134 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 277.96 | [260.00, 290.00] | ok |
| `regions.lit_clouds.mean_luma` | 223.71 | [216.61, 230.77] | ok |
| `regions.lit_clouds.chroma` | 38.46 | [36.81, 40.13] | ok |
| `regions.lit_clouds.colour_delta_e` | 0.0077 | [0.0000, 4.00] | ok |
| `regions.lit_clouds.hue` | 94.46 | [20.00, 100.00] | ok |
| `regions.ground.mean_luma` | 56.97 | [54.99, 58.99] | ok |
| `regions.ground.chroma` | 24.30 | [22.84, 25.84] | ok |
| `regions.ground.colour_delta_e` | 0.0199 | [0.0000, 3.00] | ok |
| `relations[0] (lit_clouds - sky lab_b)` | 58.94 | >= 40.00 | ok |
| `relations[1] (sky - ground mean_luma)` | 48.36 | >= 30.00 | ok |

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

<details><summary><code>foggy-valley</code>: 10/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0523 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.1670 | <= 0.2500 | ok |
| `global.mean_luma` | 134.11 | [127.21, 140.73] | ok |
| `global.median_luma` | 148.63 | [141.61, 156.05] | ok |
| `global.p5_luma` | 43.76 | [37.83, 45.83] | ok |
| `global.p95_luma` | 208.60 | [198.50, 220.70] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2101 | [0.1910, 0.2380] | ok |
| `global.chroma` | 10.72 | [8.55, 11.55] | ok |
| `global.noise` | 1.71 | [1.03, 2.03] | ok |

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
| `reference.flip_mean` | 0.0245 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.1157 | <= 0.2500 | ok |
| `global.mean_luma` | 134.48 | [127.77, 141.23] | ok |
| `global.median_luma` | 138.58 | [131.48, 145.96] | ok |
| `global.p5_luma` | 31.77 | [27.56, 35.56] | ok |
| `global.p95_luma` | 225.35 | [214.25, 236.45] | ok |
| `global.clipped` | 0.0002 | [-0.0098, 0.0102] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2430 | [0.2207, 0.2659] | ok |
| `global.chroma` | 9.54 | [8.13, 11.13] | ok |
| `global.noise` | 7.32 | [5.72, 9.10] | ok |

</details>

<details><summary><code>ocean-buoyancy</code>: 18/18</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0134 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.1716 | <= 0.2500 | ok |
| `global.mean_luma` | 140.62 | [133.56, 147.64] | ok |
| `global.median_luma` | 131.51 | [125.00, 138.08] | ok |
| `global.p5_luma` | 51.34 | [47.34, 55.34] | ok |
| `global.p95_luma` | 242.72 | [230.62, 254.82] | ok |
| `global.clipped` | 0.0004 | [-0.0096, 0.0104] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2796 | [0.2518, 0.3076] | ok |
| `global.chroma` | 20.77 | [18.67, 22.85] | ok |
| `global.noise` | 8.38 | [6.30, 10.48] | ok |
| `regions.barge.mean_luma` | 132.44 | [123.41, 143.41] | ok |
| `regions.barge.chroma` | 36.19 | [29.72, 41.72] | ok |
| `regions.barge.colour_delta_e` | 0.3391 | [0.0000, 8.00] | ok |
| `regions.barge.hue` | 44.19 | [20.00, 70.00] | ok |
| `regions.sea.mean_luma` | 72.01 | [61.95, 81.95] | ok |
| `regions.sea.chroma` | 33.73 | [27.73, 39.73] | ok |
| `regions.sea.hue` | 275.33 | [245.00, 300.00] | ok |

</details>

<details><summary><code>ocean-coast</code>: 10/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0372 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.1265 | <= 0.2500 | ok |
| `global.mean_luma` | 147.71 | [140.53, 155.07] | ok |
| `global.median_luma` | 129.44 | [123.15, 135.65] | ok |
| `global.p5_luma` | 95.73 | [91.37, 100.23] | ok |
| `global.p95_luma` | 241.93 | [229.90, 254.10] | ok |
| `global.clipped` | 0.0134 | [0.0037, 0.0237] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1892 | [0.1700, 0.2094] | ok |
| `global.chroma` | 13.58 | [11.90, 15.36] | ok |
| `global.noise` | 6.26 | [4.72, 7.94] | ok |

</details>

<details><summary><code>ocean-sunset</code>: 10/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0345 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.1268 | <= 0.2500 | ok |
| `global.mean_luma` | 126.43 | [120.01, 132.65] | ok |
| `global.median_luma` | 132.38 | [126.69, 139.45] | ok |
| `global.p5_luma` | 28.46 | [24.20, 32.20] | ok |
| `global.p95_luma` | 219.73 | [208.02, 230.82] | ok |
| `global.clipped` | 0.0115 | [0.0014, 0.0214] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2384 | [0.2134, 0.2622] | ok |
| `global.chroma` | 13.41 | [11.83, 14.83] | ok |
| `global.noise` | 5.81 | [4.52, 7.24] | ok |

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
| `reference.flip_mean` | 0.0036 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0144 | <= 0.2500 | ok |
| `global.mean_luma` | 145.15 | [137.87, 152.43] | ok |
| `global.median_luma` | 142.21 | [135.01, 149.43] | ok |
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

<details><summary><code>rain-third-person</code>: 7/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.2960 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.8331 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 138.45 | [132.79, 147.11] | ok |
| `global.median_luma` | 119.80 | [114.84, 127.88] | ok |
| `global.p5_luma` | 54.82 | [57.50, 65.50] | **FAIL** |
| `global.p95_luma` | 228.72 | [221.04, 243.24] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2660 | [0.2337, 0.2767] | ok |
| `global.chroma` | 6.70 | [7.40, 10.40] | **FAIL** |
| `global.noise` | 5.70 | [4.13, 6.25] | ok |

</details>

<details><summary><code>rain-looking-down</code>: 4/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3753 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.7337 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 142.77 | [133.77, 147.85] | ok |
| `global.median_luma` | 130.46 | [127.44, 140.86] | ok |
| `global.p5_luma` | 83.63 | [95.19, 105.21] | **FAIL** |
| `global.p95_luma` | 228.37 | [189.32, 209.24] | **FAIL** |
| `global.clipped` | 0.0063 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1697 | [0.1104, 0.1350] | **FAIL** |
| `global.chroma` | 10.82 | [12.07, 15.07] | **FAIL** |
| `global.noise` | 2.92 | [3.59, 5.97] | **FAIL** |

</details>

<details><summary><code>snowfall</code>: 12/21</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.2336 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.3187 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 136.77 | [133.74, 141.98] | ok |
| `global.median_luma` | 148.31 | [143.19, 153.09] | ok |
| `global.p5_luma` | 36.87 | [34.25, 39.05] | ok |
| `global.p95_luma` | 164.59 | [162.18, 172.66] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1333 | [0.1285, 0.1505] | ok |
| `global.chroma` | 8.63 | [1.83, 3.63] | **FAIL** |
| `global.noise` | 3.65 | [2.40, 3.48] | **FAIL** |
| `regions.sky.mean_luma` | 140.79 | [147.84, 157.34] | **FAIL** |
| `regions.sky.chroma` | 4.68 | <= 8.00 | ok |
| `regions.sky.colour_delta_e` | 7.06 | [0.0000, 3.00] | **FAIL** |
| `regions.snow.mean_luma` | 148.85 | [142.17, 155.91] | ok |
| `regions.snow.chroma` | 9.70 | <= 12.00 | ok |
| `regions.snow.colour_delta_e` | 8.62 | [0.0000, 3.00] | **FAIL** |
| `regions.porch_floor.mean_luma` | 50.04 | [45.28, 49.28] | **FAIL** |
| `regions.porch_floor.chroma` | 11.49 | [12.42, 15.42] | **FAIL** |
| `regions.porch_floor.colour_delta_e` | 2.90 | [0.0000, 5.00] | ok |
| `relations[0] (snow - porch_floor lab_l)` | 40.95 | >= 40.00 | ok |

</details>

<details><summary><code>storm-lightning</code>: 5/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3222 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.8801 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 139.78 | [133.57, 147.79] | ok |
| `global.median_luma` | 129.60 | [127.90, 141.00] | ok |
| `global.p5_luma` | 73.06 | [74.66, 82.66] | **FAIL** |
| `global.p95_luma` | 206.73 | [187.38, 209.18] | ok |
| `global.clipped` | 0.0027 | [-0.0067, 0.0133] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1911 | [0.1412, 0.1786] | **FAIL** |
| `global.chroma` | 9.02 | [10.26, 13.26] | **FAIL** |
| `global.noise` | 5.00 | [2.35, 4.30] | **FAIL** |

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
| `reference.flip_mean` | 0.0073 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0190 | <= 0.2500 | ok |
| `global.mean_luma` | 137.72 | [130.98, 144.46] | ok |
| `global.median_luma` | 133.47 | [126.49, 140.45] | ok |
| `global.p5_luma` | 72.44 | [68.44, 76.44] | ok |
| `global.p95_luma` | 223.35 | [213.60, 233.12] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1704 | [0.1538, 0.1870] | ok |
| `global.chroma` | 15.66 | [13.91, 17.39] | ok |
| `global.noise` | 7.14 | [5.09, 9.23] | ok |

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

<details><summary><code>season-spring</code>: 18/22</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0804 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.5333 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 140.66 | [136.24, 144.48] | ok |
| `global.median_luma` | 121.00 | [124.14, 131.86] | **FAIL** |
| `global.p5_luma` | 38.29 | [36.32, 41.12] | ok |
| `global.p95_luma` | 231.21 | [223.21, 237.49] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.3077 | [0.2850, 0.3178] | ok |
| `global.chroma` | 6.84 | [5.86, 7.66] | ok |
| `global.noise` | 4.65 | [3.40, 5.08] | ok |
| `regions.sky.mean_luma` | 229.02 | [220.48, 236.84] | ok |
| `regions.sky.chroma` | 1.32 | [-0.1645, 2.84] | ok |
| `regions.sky.colour_delta_e` | 0.0822 | [0.0000, 4.00] | ok |
| `regions.peaks.mean_luma` | 121.50 | [116.52, 128.54] | ok |
| `regions.peaks.chroma` | 3.28 | [1.12, 4.12] | ok |
| `regions.peaks.colour_delta_e` | 0.8917 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 82.16 | [75.87, 80.45] | **FAIL** |
| `regions.ground.chroma` | 15.21 | [13.44, 17.70] | ok |
| `regions.ground.colour_delta_e` | 1.70 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 127.98 | [110.00, 145.00] | ok |
| `relations[0] (peaks / ground mean_luma)` | 1.48 | >= 1.20 | ok |

</details>

<details><summary><code>season-summer</code>: 15/23</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.2052 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.4962 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 131.85 | [128.83, 136.73] | ok |
| `global.median_luma` | 138.20 | [138.49, 147.35] | **FAIL** |
| `global.p5_luma` | 61.20 | [55.95, 60.75] | **FAIL** |
| `global.p95_luma` | 185.20 | [184.51, 196.25] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1503 | [0.1538, 0.1770] | **FAIL** |
| `global.chroma` | 24.52 | [22.21, 24.87] | ok |
| `global.noise` | 7.21 | [5.09, 7.45] | ok |
| `regions.sky.mean_luma` | 137.69 | [142.22, 154.60] | **FAIL** |
| `regions.sky.chroma` | 32.00 | [27.53, 33.43] | ok |
| `regions.sky.colour_delta_e` | 3.62 | [0.0000, 3.00] | **FAIL** |
| `regions.sky.hue` | 264.87 | [245.00, 275.00] | ok |
| `regions.peaks.mean_luma` | 165.78 | [155.35, 168.45] | ok |
| `regions.peaks.chroma` | 12.54 | [9.51, 12.51] | **FAIL** |
| `regions.peaks.colour_delta_e` | 3.39 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 83.76 | [80.14, 85.78] | ok |
| `regions.ground.chroma` | 31.42 | [27.53, 32.73] | ok |
| `regions.ground.colour_delta_e` | 1.02 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 118.38 | [100.00, 135.00] | ok |
| `relations[0] (peaks - ground mean_luma)` | 82.01 | >= 60.00 | ok |

</details>

<details><summary><code>season-autumn</code>: 15/22</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.1867 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.7024 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 128.87 | [125.97, 133.63] | ok |
| `global.median_luma` | 142.84 | [141.89, 150.63] | ok |
| `global.p5_luma` | 17.92 | [16.86, 21.66] | ok |
| `global.p95_luma` | 203.22 | [194.95, 207.07] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0007 | [-0.0056, 0.0064] | ok |
| `global.contrast` | 0.2496 | [0.2286, 0.2570] | ok |
| `global.chroma` | 5.81 | [6.58, 8.38] | **FAIL** |
| `global.noise` | 2.82 | [1.81, 3.24] | ok |
| `regions.sky.mean_luma` | 133.89 | [145.40, 155.68] | **FAIL** |
| `regions.sky.chroma` | 8.74 | <= 15.00 | ok |
| `regions.sky.colour_delta_e` | 5.76 | [0.0000, 4.00] | **FAIL** |
| `regions.peaks.mean_luma` | 192.51 | [180.50, 195.14] | ok |
| `regions.peaks.chroma` | 3.14 | [5.39, 8.39] | **FAIL** |
| `regions.peaks.colour_delta_e` | 3.57 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 57.36 | [47.48, 51.48] | **FAIL** |
| `regions.ground.chroma` | 7.37 | [6.20, 9.20] | ok |
| `regions.ground.red_minus_green` | 1.39 | >= -3.00 | ok |
| `regions.ground.colour_delta_e` | 2.42 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 101.81 | [75.00, 115.00] | ok |

</details>

<details><summary><code>season-winter</code>: 16/20</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.1012 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.1702 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 138.45 | [134.45, 142.71] | ok |
| `global.median_luma` | 138.12 | [136.09, 144.01] | ok |
| `global.p5_luma` | 106.34 | [101.64, 107.32] | ok |
| `global.p95_luma` | 174.62 | [170.91, 182.61] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.0944 | [0.0888, 0.1034] | ok |
| `global.chroma` | 5.17 | [5.62, 7.42] | **FAIL** |
| `global.noise` | 4.01 | [2.64, 4.28] | ok |
| `regions.sky.mean_luma` | 149.66 | [147.94, 157.44] | ok |
| `regions.sky.chroma` | 6.88 | <= 15.00 | ok |
| `regions.sky.colour_delta_e` | 0.9846 | [0.0000, 3.00] | ok |
| `regions.peaks.mean_luma` | 160.34 | [153.32, 166.26] | ok |
| `regions.peaks.chroma` | 5.02 | [5.83, 8.83] | **FAIL** |
| `regions.peaks.colour_delta_e` | 2.13 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 113.07 | [106.00, 116.22] | ok |
| `regions.ground.chroma` | 5.00 | <= 12.00 | ok |
| `regions.ground.colour_delta_e` | 1.75 | [0.0000, 3.00] | ok |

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
| `reference.flip_mean` | 0.0115 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0448 | <= 0.2500 | ok |
| `global.mean_luma` | 134.16 | [127.45, 140.87] | ok |
| `global.median_luma` | 161.66 | [153.59, 169.75] | ok |
| `global.p5_luma` | 26.00 | [22.01, 30.01] | ok |
| `global.p95_luma` | 239.21 | [227.26, 251.26] | ok |
| `global.clipped` | 0.0010 | [-0.0090, 0.0110] | ok |
| `global.crushed` | 0.0001 | [-0.0099, 0.0101] | ok |
| `global.contrast` | 0.2922 | [0.2632, 0.3216] | ok |
| `global.chroma` | 16.96 | [15.23, 18.61] | ok |
| `global.noise` | 4.76 | [3.58, 5.96] | ok |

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
| `reference.flip_mean` | 0.0080 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0234 | <= 0.2500 | ok |
| `global.mean_luma` | 133.90 | [127.20, 140.60] | ok |
| `global.median_luma` | 133.18 | [126.53, 139.85] | ok |
| `global.p5_luma` | 38.50 | [34.45, 42.45] | ok |
| `global.p95_luma` | 225.58 | [214.28, 236.88] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0001 | [-0.0099, 0.0101] | ok |
| `global.contrast` | 0.2060 | [0.1854, 0.2266] | ok |
| `global.chroma` | 26.55 | [23.87, 29.17] | ok |
| `global.noise` | 6.50 | [4.88, 8.14] | ok |

</details>

<details><summary><code>vista</code>: 23/23</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0057 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0188 | <= 0.1200 | ok |
| `global.mean_luma` | 140.63 | [136.47, 144.77] | ok |
| `global.median_luma` | 127.49 | [123.47, 131.51] | ok |
| `global.p5_luma` | 81.03 | [78.55, 83.39] | ok |
| `global.p95_luma` | 225.63 | [219.71, 231.55] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1795 | [0.1715, 0.1875] | ok |
| `global.chroma` | 14.41 | [13.37, 15.45] | ok |
| `global.noise` | 5.56 | [4.53, 6.59] | ok |
| `regions.sky.mean_luma` | 130.03 | [124.73, 135.33] | ok |
| `regions.sky.chroma` | 25.20 | [22.39, 28.01] | ok |
| `regions.sky.colour_delta_e` | 0.0055 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 274.57 | [255.00, 285.00] | ok |
| `regions.far_range.mean_luma` | 149.10 | [142.71, 155.47] | ok |
| `regions.far_range.chroma` | 8.73 | [7.23, 10.23] | ok |
| `regions.far_range.colour_delta_e` | 0.0013 | [0.0000, 4.00] | ok |
| `regions.near_slopes.mean_luma` | 107.53 | [102.66, 112.38] | ok |
| `regions.near_slopes.chroma` | 22.48 | [20.65, 24.31] | ok |
| `regions.near_slopes.colour_delta_e` | 0.0017 | [0.0000, 3.00] | ok |
| `regions.near_slopes.hue` | 128.03 | [100.00, 140.00] | ok |
| `relations[0] (far_range - near_slopes lab_b)` | -21.62 | <= -15.00 | ok |

</details>

<details><summary><code>vista-valley</code>: 29/29</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0054 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0165 | <= 0.1200 | ok |
| `global.mean_luma` | 145.11 | [140.90, 149.32] | ok |
| `global.median_luma` | 128.26 | [124.17, 132.35] | ok |
| `global.p5_luma` | 90.61 | [88.06, 93.16] | ok |
| `global.p95_luma` | 230.49 | [224.43, 236.55] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1693 | [0.1622, 0.1764] | ok |
| `global.chroma` | 21.44 | [19.86, 23.02] | ok |
| `global.noise` | 3.05 | [2.46, 3.64] | ok |
| `regions.sky.mean_luma` | 96.64 | [91.85, 101.47] | ok |
| `regions.sky.chroma` | 32.69 | [29.45, 35.93] | ok |
| `regions.sky.colour_delta_e` | 0.0066 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 274.85 | [255.00, 285.00] | ok |
| `regions.far_range.mean_luma` | 103.02 | [98.91, 107.09] | ok |
| `regions.far_range.chroma` | 11.20 | [9.12, 13.30] | ok |
| `regions.far_range.colour_delta_e` | 0.0102 | [0.0000, 4.00] | ok |
| `regions.far_range.hue` | 276.72 | [255.00, 290.00] | ok |
| `regions.valley_floor.mean_luma` | 120.64 | [115.24, 126.02] | ok |
| `regions.valley_floor.chroma` | 37.12 | [33.15, 41.07] | ok |
| `regions.valley_floor.colour_delta_e` | 0.0073 | [0.0000, 3.00] | ok |
| `regions.valley_floor.hue` | 113.92 | [100.00, 140.00] | ok |
| `regions.near_cloud.mean_luma` | 203.72 | [197.99, 209.47] | ok |
| `regions.near_cloud.chroma` | 3.69 | [2.09, 5.29] | ok |
| `regions.near_cloud.colour_delta_e` | 0.0073 | [0.0000, 4.00] | ok |
| `regions.cloud_specks.speckle` | 0.0000 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.0164 | <= 0.0500 | ok |
| `relations[0] (far_range - valley_floor lab_b)` | -43.97 | <= -30.00 | ok |

</details>

