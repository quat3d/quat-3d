### Look targets

Renderer `lavapipe`: each capture against `tests/looks/<scene>.json` (`scripts/look_targets.py`; bless: docs/DEVELOPMENT.md, "Look targets").

| Scene | Look | Checks | FLIP mean | Failed |
|---|---|---|---|---|
| `showcase-editor` | pass | 11/11 | 0.0014 | - |
| `editor-inspector` | pass | 11/11 | 0.0016 | - |
| `showcase` | pass | 11/11 | 0.0015 | - |
| `terrain` | **FAIL** | 10/11 | 0.0624 | reference.flip_mean 0.0624 outside <= 0.0300 |
| `physics` | pass | 11/11 | 0.0000 | - |
| `cinematic` | pass | 27/27 | 0.0082 | - |
| `sunrise` | pass | 11/11 | 0.0019 | - |
| `noon` | pass | 11/11 | 0.0009 | - |
| `sunset` | pass | 11/11 | 0.0039 | - |
| `twilight` | pass | 15/15 | 0.0000 | - |
| `night` | pass | 12/12 | 0.0054 | - |
| `editor-time-of-day` | pass | 11/11 | 0.0020 | - |
| `showcase-hdri` | pass | 11/11 | 0.0031 | - |
| `mountain-forest` | **FAIL** | 11/12 | 0.0452 | reference.flip_mean 0.0452 outside <= 0.0300 |
| `clouds-clear` | **FAIL** | 20/24 | 0.0914 | reference.flip_mean 0.0914 outside <= 0.0150; reference.flip_p99 0.2811 outside <= 0.1200; regions.ground.colour_delta_e 6.82 outside [0.0000, 3.00]; regions.ground.hue 120.55 outside [95.00, 115.00] |
| `clouds-cumulus` | **FAIL** | 20/24 | 0.0888 | reference.flip_mean 0.0888 outside <= 0.0150; reference.flip_p99 0.2746 outside <= 0.1200; regions.ground.colour_delta_e 6.77 outside [0.0000, 3.00]; regions.ground.hue 118.99 outside [95.00, 115.00] |
| `clouds-overcast` | **FAIL** | 17/21 | 0.0625 | reference.flip_mean 0.0625 outside <= 0.0150; reference.flip_p99 0.1597 outside <= 0.1200; regions.ground.mean_luma 54.16 outside [54.20, 61.12]; regions.ground.colour_delta_e 5.68 outside [0.0000, 3.00] |
| `clouds-sunset` | **FAIL** | 19/24 | 0.0626 | reference.flip_mean 0.0626 outside <= 0.0150; reference.flip_p99 0.1718 outside <= 0.1200; regions.ground.mean_luma 49.48 outside [50.48, 54.48]; regions.ground.chroma 27.92 outside [29.66, 32.66]; regions.ground.colour_delta_e 5.18 outside [0.0000, 3.00] |
| `clouds-inside-layer` | pass | 19/19 | 0.0000 | - |
| `foggy-valley` | pass | 11/11 | 0.0159 | - |
| `vista-haze-noon` | **FAIL** | 20/26 | 0.0816 | reference.flip_mean 0.0816 outside <= 0.0150; reference.flip_p99 0.1583 outside <= 0.1200; global.chroma 11.65 outside [9.49, 11.29]; regions.near_ground.chroma 15.76 outside [12.25, 15.25]; regions.near_ground.colour_delta_e 6.16 outside [0.0000, 4.00]; regions.near_ground.hue 150.27 outside [110.00, 145.00] |
| `vista-haze-sunset` | **FAIL** | 24/30 | 0.0601 | reference.flip_mean 0.0601 outside <= 0.0150; reference.flip_p99 0.1301 outside <= 0.1200; global.chroma 26.07 outside [26.11, 27.91]; regions.near_ground.chroma 21.57 outside [22.35, 25.35]; regions.near_ground.colour_delta_e 3.66 outside [0.0000, 3.00]; regions.cloud_specks.flip_p99 0.0585 outside <= 0.0500 |
| `ocean-afternoon` | pass | 11/11 | 0.0000 | - |
| `ocean-buoyancy` | pass | 18/18 | 0.0000 | - |
| `ocean-coast` | **FAIL** | 9/11 | 0.0896 | reference.flip_mean 0.0896 outside <= 0.0300; reference.flip_p99 0.2828 outside <= 0.2500 |
| `ocean-sunset` | pass | 11/11 | 0.0000 | - |
| `terrain-materials` | **FAIL** | 10/13 | 0.0869 | reference.flip_mean 0.0869 outside <= 0.0300; reference.flip_p99 0.2809 outside <= 0.2500; regions.cloud_specks.flip_p99 0.0613 outside <= 0.0500 |
| `terrain-forest` | **FAIL** | 7/11 | 0.2698 | reference.flip_mean 0.2698 outside <= 0.0300; reference.flip_p99 0.4213 outside <= 0.2500; global.p5_luma 46.31 outside [37.11, 45.11]; global.chroma 23.35 outside [23.91, 29.11] |
| `biome-forest` | **FAIL** | 6/11 | 0.4072 | reference.flip_mean 0.4072 outside <= 0.0300; reference.flip_p99 0.5561 outside <= 0.2500; global.mean_luma 121.40 outside [137.87, 152.43]; global.median_luma 105.65 outside [135.01, 149.43]; global.p5_luma 33.84 outside [46.92, 54.92] |
| `gi-room` | no target | 0/0 | - | - |
| `decals-courtyard` | **FAIL** | 34/38 | 0.0438 | reference.flip_mean 0.0438 outside <= 0.0300; reference.flip_p99 0.4561 outside <= 0.2500; regions.floor.mean_luma 95.13 outside [82.16, 91.82]; regions.floor.colour_delta_e 5.52 outside [0.0000, 3.00] |
| `gi-room-off` | no target | 0/0 | - | - |
| `gi-room-media` | no target | 0/0 | - | - |
| `gi-room-media-off` | no target | 0/0 | - | - |
| `rain-third-person` | **FAIL** | 10/11 | 0.0317 | reference.flip_mean 0.0317 outside <= 0.0300 |
| `rain-looking-down` | **FAIL** | 5/11 | 0.4257 | reference.flip_mean 0.4257 outside <= 0.0300; reference.flip_p99 0.5265 outside <= 0.2500; global.mean_luma 107.41 outside [133.77, 147.85]; global.median_luma 98.46 outside [127.44, 140.86]; global.p5_luma 70.01 outside [95.19, 105.21]; global.p95_luma 170.35 outside [189.32, 209.24] |
| `snowfall` | **FAIL** | 20/21 | 0.0167 | reference.flip_mean 0.0167 outside <= 0.0150 |
| `storm-lightning` | pass | 11/11 | 0.0267 | - |
| `procedural-village` | pass | 11/11 | 0.0000 | - |
| `horizon` | **FAIL** | 10/11 | 0.0754 | reference.flip_mean 0.0754 outside <= 0.0300 |
| `terrain-edits` | **FAIL** | 9/11 | 0.1078 | reference.flip_mean 0.1078 outside <= 0.0300; reference.flip_p99 0.3382 outside <= 0.2500 |
| `season-spring` | **FAIL** | 21/22 | 0.0308 | reference.flip_mean 0.0308 outside <= 0.0150 |
| `season-summer` | **FAIL** | 21/23 | 0.0538 | reference.flip_mean 0.0538 outside <= 0.0150; reference.flip_p99 0.2207 outside <= 0.1200 |
| `season-autumn` | **FAIL** | 20/22 | 0.0430 | reference.flip_mean 0.0430 outside <= 0.0150; reference.flip_p99 0.1547 outside <= 0.1200 |
| `season-winter` | pass | 20/20 | 0.0113 | - |
| `follow-wall` | no target | 0/0 | - | - |
| `scatter-curves` | pass | 11/11 | 0.0017 | - |
| `morph-birds` | no target | 0/0 | - | - |
| `foliage-backlit` | **FAIL** | 6/11 | 0.3318 | reference.flip_mean 0.3318 outside <= 0.0300; reference.flip_p99 0.5239 outside <= 0.2500; global.mean_luma 115.67 outside [127.45, 140.87]; global.median_luma 125.25 outside [153.59, 169.75]; global.chroma 23.49 outside [15.23, 18.61] |
| `parallax-courtyard` | pass | 11/11 | 0.0059 | - |
| `parallax-courtyard-off` | pass | 11/11 | 0.0058 | - |
| `parallax-closeup` | pass | 11/11 | 0.0053 | - |
| `parallax-closeup-off` | pass | 11/11 | 0.0055 | - |
| `foliage-frontlit` | **FAIL** | 5/11 | 0.4159 | reference.flip_mean 0.4159 outside <= 0.0300; reference.flip_p99 0.5478 outside <= 0.2500; global.mean_luma 108.37 outside [127.20, 140.60]; global.median_luma 98.46 outside [126.53, 139.85]; global.p5_luma 33.08 outside [34.45, 42.45]; global.chroma 29.32 outside [23.87, 29.17] |
| `vista` | **FAIL** | 19/23 | 0.0953 | reference.flip_mean 0.0953 outside <= 0.0150; reference.flip_p99 0.2192 outside <= 0.1200; regions.near_slopes.colour_delta_e 8.06 outside [0.0000, 3.00]; regions.near_slopes.hue 126.96 outside [90.00, 120.00] |
| `vista-valley` | **FAIL** | 24/29 | 0.1306 | reference.flip_mean 0.1306 outside <= 0.0150; reference.flip_p99 0.2300 outside <= 0.1200; regions.valley_floor.colour_delta_e 6.75 outside [0.0000, 3.00]; regions.valley_floor.hue 112.63 outside [85.00, 110.00]; regions.cloud_specks.flip_p99 0.1155 outside <= 0.0500 |

<details><summary><code>showcase-editor</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0014 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0148 | <= 0.2500 | ok |
| `global.mean_luma` | 55.71 | [52.34, 59.08] | ok |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 107.14 | [99.49, 114.79] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1534 | [0.1320, 0.1746] | ok |
| `global.chroma` | 3.96 | [2.46, 5.46] | ok |
| `global.noise` | 8.54 | [6.25, 10.73] | ok |

</details>

<details><summary><code>editor-inspector</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0016 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0153 | <= 0.2500 | ok |
| `global.mean_luma` | 58.50 | [54.98, 62.02] | ok |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 107.35 | [99.70, 115.00] | ok |
| `global.clipped` | 0.0022 | [-0.0078, 0.0122] | ok |
| `global.crushed` | 0.0020 | [-0.0080, 0.0120] | ok |
| `global.contrast` | 0.1607 | [0.1389, 0.1821] | ok |
| `global.chroma` | 4.45 | [2.95, 5.95] | ok |
| `global.noise` | 10.64 | [7.84, 13.34] | ok |

</details>

<details><summary><code>showcase</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0015 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0112 | <= 0.2500 | ok |
| `global.mean_luma` | 104.82 | [97.92, 111.72] | ok |
| `global.median_luma` | 105.94 | [99.09, 112.79] | ok |
| `global.p5_luma` | 88.04 | [82.44, 93.64] | ok |
| `global.p95_luma` | 115.68 | [108.02, 123.34] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0501 | [0.0401, 0.0601] | ok |
| `global.chroma` | 5.75 | [4.25, 7.25] | ok |
| `global.noise` | 2.02 | [1.51, 2.52] | ok |

</details>

<details><summary><code>terrain</code>: 10/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0624 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.2002 | <= 0.2500 | ok |
| `global.mean_luma` | 105.04 | [98.26, 111.88] | ok |
| `global.median_luma` | 120.01 | [111.27, 126.75] | ok |
| `global.p5_luma` | 63.46 | [59.18, 67.18] | ok |
| `global.p95_luma` | 123.61 | [114.68, 130.28] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0997 | [0.0827, 0.1057] | ok |
| `global.chroma` | 12.19 | [10.78, 13.78] | ok |
| `global.noise` | 2.75 | [1.86, 3.61] | ok |

</details>

<details><summary><code>physics</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 106.16 | [99.44, 112.88] | ok |
| `global.median_luma` | 109.46 | [102.42, 116.50] | ok |
| `global.p5_luma` | 72.24 | [67.68, 76.80] | ok |
| `global.p95_luma` | 144.58 | [137.12, 152.04] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0709 | [0.0609, 0.0809] | ok |
| `global.chroma` | 7.50 | [6.00, 9.00] | ok |
| `global.noise` | 1.66 | [1.16, 2.16] | ok |

</details>

<details><summary><code>cinematic</code>: 27/27</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0082 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0572 | <= 0.1200 | ok |
| `global.mean_luma` | 100.38 | [100.00, 103.84] | ok |
| `global.median_luma` | 67.03 | [64.35, 69.61] | ok |
| `global.p5_luma` | 27.56 | [25.16, 29.96] | ok |
| `global.p95_luma` | 241.83 | [234.45, 249.21] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0001 | [-0.0059, 0.0061] | ok |
| `global.contrast` | 0.2839 | [0.2660, 0.3018] | ok |
| `global.chroma` | 20.41 | [19.49, 21.29] | ok |
| `global.noise` | 13.60 | [11.60, 15.58] | ok |
| `regions.sun.mean_luma` | 167.92 | [159.80, 176.10] | ok |
| `regions.sun.chroma` | 14.23 | [12.73, 15.73] | ok |
| `regions.sun.colour_delta_e` | 0.0156 | [0.0000, 3.00] | ok |
| `regions.sky.mean_luma` | 99.91 | [94.99, 104.91] | ok |
| `regions.sky.chroma` | 19.22 | [17.70, 20.70] | ok |
| `regions.sky.colour_delta_e` | 0.0192 | [0.0000, 4.00] | ok |
| `regions.treeline.mean_luma` | 163.40 | [155.90, 171.00] | ok |
| `regions.treeline.chroma` | 11.88 | [10.38, 13.38] | ok |
| `regions.treeline.colour_delta_e` | 0.0158 | [0.0000, 4.00] | ok |
| `regions.foreground.mean_luma` | 47.50 | [45.42, 49.44] | ok |
| `regions.foreground.chroma` | 25.64 | [23.75, 27.49] | ok |
| `regions.foreground.colour_delta_e` | 0.0280 | [0.0000, 3.00] | ok |
| `regions.foreground.hue` | 107.16 | [100.00, 140.00] | ok |
| `relations[0] (sun - foreground mean_luma)` | 120.42 | >= 100.00 | ok |
| `relations[1] (treeline - foreground mean_luma)` | 115.91 | >= 80.00 | ok |
| `relations[2] (sun - sky lab_b)` | 12.66 | >= 4.00 | ok |

</details>

<details><summary><code>sunrise</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0019 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0094 | <= 0.2500 | ok |
| `global.mean_luma` | 85.96 | [79.90, 92.02] | ok |
| `global.median_luma` | 91.21 | [85.38, 97.04] | ok |
| `global.p5_luma` | 40.61 | [35.75, 45.47] | ok |
| `global.p95_luma` | 147.73 | [138.03, 157.43] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1199 | [0.1088, 0.1310] | ok |
| `global.chroma` | 20.26 | [18.76, 21.76] | ok |
| `global.noise` | 2.49 | [2.00, 3.00] | ok |

</details>

<details><summary><code>noon</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0009 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0090 | <= 0.2500 | ok |
| `global.mean_luma` | 101.93 | [95.02, 108.84] | ok |
| `global.median_luma` | 103.01 | [96.11, 109.91] | ok |
| `global.p5_luma` | 85.82 | [80.17, 91.47] | ok |
| `global.p95_luma` | 111.45 | [103.88, 119.00] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0487 | [0.0387, 0.0587] | ok |
| `global.chroma` | 5.66 | [4.16, 7.16] | ok |
| `global.noise` | 1.95 | [1.45, 2.45] | ok |

</details>

<details><summary><code>sunset</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0039 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0187 | <= 0.2500 | ok |
| `global.mean_luma` | 89.57 | [83.35, 95.79] | ok |
| `global.median_luma` | 84.72 | [79.21, 90.23] | ok |
| `global.p5_luma` | 44.40 | [39.65, 49.15] | ok |
| `global.p95_luma` | 184.61 | [173.01, 196.21] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1418 | [0.1258, 0.1578] | ok |
| `global.chroma` | 20.74 | [19.03, 22.45] | ok |
| `global.noise` | 2.16 | [1.66, 2.66] | ok |

</details>

<details><summary><code>twilight</code>: 15/15</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 43.79 | [40.40, 47.18] | ok |
| `global.median_luma` | 31.58 | [28.78, 34.38] | ok |
| `global.p5_luma` | 22.43 | [18.43, 26.43] | ok |
| `global.p95_luma` | 106.87 | [99.83, 113.91] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1344 | [0.1202, 0.1486] | ok |
| `global.chroma` | 31.31 | [28.34, 34.28] | ok |
| `global.noise` | 1.80 | [1.30, 2.30] | ok |
| `regions.ground.mean_luma` | 34.90 | <= 120.00 | ok |
| `regions.lamp.glow_peak` | 247.55 | >= 245.00 | ok |
| `regions.lamp.glow_halo` | 1.38 | >= 1.10 | ok |
| `regions.lamp.glare` | 0.1035 | <= 0.4000 | ok |

</details>

<details><summary><code>night</code>: 12/12</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0054 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0328 | <= 0.2500 | ok |
| `global.mean_luma` | 15.80 | [14.38, 17.38] | ok |
| `global.median_luma` | 5.86 | [4.78, 7.78] | ok |
| `global.p5_luma` | 1.86 | [-2.14, 5.86] | ok |
| `global.p95_luma` | 43.00 | [39.00, 47.00] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.3335 | [0.2160, 0.4480] | ok |
| `global.contrast` | 0.0677 | [0.0568, 0.0780] | ok |
| `global.chroma` | 1.31 | [-0.1992, 2.80] | ok |
| `global.noise` | 1.59 | [1.11, 2.11] | ok |
| `regions.ground.mean_luma` | 4.20 | >= 2.00 | ok |

</details>

<details><summary><code>editor-time-of-day</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0020 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0191 | <= 0.2500 | ok |
| `global.mean_luma` | 51.92 | [48.71, 55.11] | ok |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 129.61 | [120.67, 138.01] | ok |
| `global.clipped` | 0.0001 | [-0.0099, 0.0101] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1502 | [0.1295, 0.1705] | ok |
| `global.chroma` | 9.68 | [8.18, 11.18] | ok |
| `global.noise` | 10.15 | [7.46, 12.72] | ok |

</details>

<details><summary><code>showcase-hdri</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0031 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0282 | <= 0.2500 | ok |
| `global.mean_luma` | 106.84 | [100.03, 113.63] | ok |
| `global.median_luma` | 143.31 | [134.31, 152.31] | ok |
| `global.p5_luma` | 17.23 | [13.23, 21.23] | ok |
| `global.p95_luma` | 147.10 | [137.94, 156.26] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0007 | [-0.0093, 0.0107] | ok |
| `global.contrast` | 0.2043 | [0.1796, 0.2290] | ok |
| `global.chroma` | 10.09 | [8.60, 11.60] | ok |
| `global.noise` | 3.10 | [2.18, 4.02] | ok |

</details>

<details><summary><code>mountain-forest</code>: 11/12</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0452 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.1871 | <= 0.2500 | ok |
| `global.mean_luma` | 106.95 | [101.50, 112.20] | ok |
| `global.median_luma` | 98.52 | [90.47, 105.83] | ok |
| `global.p5_luma` | 31.11 | [27.46, 35.46] | ok |
| `global.p95_luma` | 213.39 | [202.08, 223.28] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2322 | [0.2045, 0.2565] | ok |
| `global.chroma` | 27.84 | [25.99, 30.11] | ok |
| `global.noise` | 6.72 | [3.99, 9.53] | ok |
| `regions.snowcaps.near_white` | 0.4046 | [0.3040, 0.5040] | ok |

</details>

<details><summary><code>clouds-clear</code>: 20/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0914 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.2811 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 107.18 | [103.17, 111.43] | ok |
| `global.median_luma` | 104.89 | [100.94, 109.42] | ok |
| `global.p5_luma` | 61.18 | [57.78, 62.86] | ok |
| `global.p95_luma` | 180.12 | [172.68, 184.14] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1469 | [0.1397, 0.1559] | ok |
| `global.chroma` | 27.17 | [25.70, 29.12] | ok |
| `global.noise` | 2.41 | [2.13, 2.96] | ok |
| `regions.zenith.mean_luma` | 74.15 | [69.09, 77.35] | ok |
| `regions.zenith.chroma` | 31.20 | [27.63, 34.49] | ok |
| `regions.zenith.colour_delta_e` | 0.3177 | [0.0000, 3.00] | ok |
| `regions.zenith.hue` | 274.47 | [260.00, 290.00] | ok |
| `regions.horizon.mean_luma` | 150.86 | [141.91, 156.67] | ok |
| `regions.horizon.chroma` | 25.38 | [23.50, 27.00] | ok |
| `regions.horizon.colour_delta_e` | 0.5083 | [0.0000, 3.00] | ok |
| `regions.horizon.hue` | 260.78 | [230.00, 270.00] | ok |
| `regions.ground.mean_luma` | 118.72 | [116.23, 129.05] | ok |
| `regions.ground.chroma` | 34.65 | [32.08, 39.84] | ok |
| `regions.ground.colour_delta_e` | 6.82 | [0.0000, 3.00] | **FAIL** |
| `regions.ground.hue` | 120.55 | [95.00, 115.00] | **FAIL** |
| `relations[0] (horizon - zenith mean_luma)` | 76.71 | >= 50.00 | ok |

</details>

<details><summary><code>clouds-cumulus</code>: 20/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0888 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.2746 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 106.55 | [102.52, 110.80] | ok |
| `global.median_luma` | 101.56 | [98.50, 106.98] | ok |
| `global.p5_luma` | 52.53 | [48.97, 54.09] | ok |
| `global.p95_luma` | 213.70 | [206.01, 217.39] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1832 | [0.1746, 0.1910] | ok |
| `global.chroma` | 23.67 | [22.24, 25.60] | ok |
| `global.noise` | 2.26 | [1.99, 2.84] | ok |
| `regions.zenith.mean_luma` | 62.89 | [57.97, 66.25] | ok |
| `regions.zenith.chroma` | 29.39 | [25.82, 32.68] | ok |
| `regions.zenith.colour_delta_e` | 0.2634 | [0.0000, 3.00] | ok |
| `regions.zenith.hue` | 274.53 | [260.00, 290.00] | ok |
| `regions.clouds.mean_luma` | 181.69 | [174.23, 186.07] | ok |
| `regions.clouds.chroma` | 9.86 | [7.74, 11.90] | ok |
| `regions.clouds.colour_delta_e` | 0.4251 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 112.26 | [109.75, 122.73] | ok |
| `regions.ground.chroma` | 36.12 | [33.42, 41.42] | ok |
| `regions.ground.colour_delta_e` | 6.77 | [0.0000, 3.00] | **FAIL** |
| `regions.ground.hue` | 118.99 | [95.00, 115.00] | **FAIL** |
| `relations[0] (clouds - zenith mean_luma)` | 118.80 | >= 25.00 | ok |
| `relations[1] (zenith - clouds chroma)` | 19.53 | >= 8.00 | ok |

</details>

<details><summary><code>clouds-overcast</code>: 17/21</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0625 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.1597 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 109.27 | [105.12, 113.46] | ok |
| `global.median_luma` | 114.70 | [109.87, 117.53] | ok |
| `global.p5_luma` | 38.78 | [35.45, 40.25] | ok |
| `global.p95_luma` | 182.98 | [175.19, 188.63] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2052 | [0.1886, 0.2114] | ok |
| `global.chroma` | 9.26 | [8.32, 10.25] | ok |
| `global.noise` | 1.30 | [1.01, 1.81] | ok |
| `regions.clouds.mean_luma` | 175.76 | [166.06, 182.70] | ok |
| `regions.clouds.chroma` | 4.91 | [3.39, 6.39] | ok |
| `regions.clouds.colour_delta_e` | 0.3881 | [0.0000, 4.00] | ok |
| `regions.zenith.mean_luma` | 163.84 | [158.53, 166.57] | ok |
| `regions.zenith.chroma` | 3.35 | <= 8.00 | ok |
| `regions.zenith.colour_delta_e` | 0.3933 | [0.0000, 3.00] | ok |
| `regions.ground.mean_luma` | 54.16 | [54.20, 61.12] | **FAIL** |
| `regions.ground.chroma` | 26.20 | [24.45, 28.21] | ok |
| `regions.ground.colour_delta_e` | 5.68 | [0.0000, 3.00] | **FAIL** |
| `regions.ground.hue` | 121.57 | [100.00, 130.00] | ok |

</details>

<details><summary><code>clouds-sunset</code>: 19/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0626 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.1718 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 90.09 | [86.70, 93.76] | ok |
| `global.median_luma` | 77.18 | [72.29, 80.23] | ok |
| `global.p5_luma` | 45.42 | [42.94, 47.74] | ok |
| `global.p95_luma` | 185.83 | [179.12, 191.24] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1775 | [0.1600, 0.1880] | ok |
| `global.chroma` | 25.55 | [25.47, 27.27] | ok |
| `global.noise` | 1.61 | [1.33, 1.95] | ok |
| `regions.sky.mean_luma` | 74.26 | [67.91, 78.95] | ok |
| `regions.sky.chroma` | 18.99 | [16.97, 20.97] | ok |
| `regions.sky.colour_delta_e` | 0.2796 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 278.13 | [260.00, 290.00] | ok |
| `regions.lit_clouds.mean_luma` | 189.65 | [182.05, 196.21] | ok |
| `regions.lit_clouds.chroma` | 42.36 | [41.06, 44.38] | ok |
| `regions.lit_clouds.colour_delta_e` | 0.1738 | [0.0000, 4.00] | ok |
| `regions.lit_clouds.hue` | 61.39 | [20.00, 100.00] | ok |
| `regions.ground.mean_luma` | 49.48 | [50.48, 54.48] | **FAIL** |
| `regions.ground.chroma` | 27.92 | [29.66, 32.66] | **FAIL** |
| `regions.ground.colour_delta_e` | 5.18 | [0.0000, 3.00] | **FAIL** |
| `relations[0] (lit_clouds - sky lab_b)` | 55.97 | >= 40.00 | ok |
| `relations[1] (sky - ground mean_luma)` | 24.78 | >= 15.00 | ok |

</details>

<details><summary><code>clouds-inside-layer</code>: 19/19</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 104.00 | [99.82, 108.18] | ok |
| `global.median_luma` | 110.71 | [106.29, 115.13] | ok |
| `global.p5_luma` | 57.16 | [54.46, 59.86] | ok |
| `global.p95_luma` | 132.91 | [127.74, 138.08] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.0992 | [0.0932, 0.1052] | ok |
| `global.chroma` | 4.49 | [3.59, 5.39] | ok |
| `global.noise` | 0.2133 | [-0.0867, 0.5133] | ok |
| `regions.above.mean_luma` | 74.01 | [69.50, 78.52] | ok |
| `regions.above.chroma` | 7.19 | [5.50, 8.88] | ok |
| `regions.above.colour_delta_e` | 0.0041 | [0.0000, 3.00] | ok |
| `regions.above.hue` | 281.09 | [260.00, 290.00] | ok |
| `regions.deck.mean_luma` | 129.43 | [123.28, 135.58] | ok |
| `regions.deck.colour_delta_e` | 0.0083 | [0.0000, 3.00] | ok |
| `relations[0] (above - deck chroma)` | 3.84 | >= 3.00 | ok |
| `relations[1] (deck - above mean_luma)` | 55.43 | >= 20.00 | ok |

</details>

<details><summary><code>foggy-valley</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0159 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0852 | <= 0.2500 | ok |
| `global.mean_luma` | 105.45 | [98.80, 112.32] | ok |
| `global.median_luma` | 111.63 | [104.27, 118.71] | ok |
| `global.p5_luma` | 32.33 | [29.25, 37.25] | ok |
| `global.p95_luma` | 188.92 | [177.82, 200.02] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1889 | [0.1644, 0.2114] | ok |
| `global.chroma` | 12.45 | [11.07, 14.07] | ok |
| `global.noise` | 1.32 | [0.7856, 1.79] | ok |

</details>

<details><summary><code>vista-haze-noon</code>: 20/26</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0816 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.1583 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 108.76 | [104.75, 112.99] | ok |
| `global.median_luma` | 86.40 | [83.14, 91.18] | ok |
| `global.p5_luma` | 63.39 | [59.40, 65.24] | ok |
| `global.p95_luma` | 185.07 | [177.62, 188.38] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1651 | [0.1534, 0.1654] | ok |
| `global.chroma` | 11.65 | [9.49, 11.29] | **FAIL** |
| `global.noise` | 1.25 | [0.9515, 1.55] | ok |
| `global.horizon_step` | 14.93 | <= 40.00 | ok |
| `regions.sky.mean_luma` | 113.30 | [107.36, 116.44] | ok |
| `regions.sky.chroma` | 13.35 | [11.06, 15.46] | ok |
| `regions.sky.colour_delta_e` | 0.5404 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 274.86 | [260.00, 290.00] | ok |
| `regions.far_haze.mean_luma` | 123.42 | [115.41, 128.53] | ok |
| `regions.far_haze.chroma` | 13.18 | [11.49, 14.49] | ok |
| `regions.far_haze.colour_delta_e` | 0.6280 | [0.0000, 3.00] | ok |
| `regions.far_haze.hue` | 264.95 | [245.00, 275.00] | ok |
| `regions.near_ground.mean_luma` | 74.14 | [71.90, 81.90] | ok |
| `regions.near_ground.chroma` | 15.76 | [12.25, 15.25] | **FAIL** |
| `regions.near_ground.colour_delta_e` | 6.16 | [0.0000, 4.00] | **FAIL** |
| `regions.near_ground.hue` | 150.27 | [110.00, 145.00] | **FAIL** |
| `relations[0] (far_haze - near_ground lab_b)` | -20.49 | <= -15.00 | ok |
| `relations[1] (far_haze - near_ground mean_luma)` | 49.28 | >= 20.00 | ok |

</details>

<details><summary><code>vista-haze-sunset</code>: 24/30</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0601 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.1301 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 93.98 | [90.52, 97.56] | ok |
| `global.median_luma` | 68.76 | [65.28, 71.56] | ok |
| `global.p5_luma` | 39.46 | [39.05, 43.85] | ok |
| `global.p95_luma` | 185.76 | [179.55, 191.55] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2010 | [0.1868, 0.2080] | ok |
| `global.chroma` | 26.07 | [26.11, 27.91] | **FAIL** |
| `global.noise` | 1.46 | [1.17, 1.77] | ok |
| `global.horizon_step` | 31.23 | <= 40.00 | ok |
| `regions.sky_sun.mean_luma` | 193.45 | [185.74, 200.24] | ok |
| `regions.sky_sun.chroma` | 40.90 | [39.37, 43.15] | ok |
| `regions.sky_sun.colour_delta_e` | 0.1698 | [0.0000, 4.00] | ok |
| `regions.sky_sun.hue` | 64.34 | [60.00, 95.00] | ok |
| `regions.far_haze.mean_luma` | 81.67 | [75.54, 86.32] | ok |
| `regions.far_haze.chroma` | 19.14 | [17.83, 20.83] | ok |
| `regions.far_haze.colour_delta_e` | 0.3170 | [0.0000, 4.00] | ok |
| `regions.far_haze.hue` | 64.47 | [45.00, 85.00] | ok |
| `regions.near_ground.mean_luma` | 44.71 | [43.63, 49.37] | ok |
| `regions.near_ground.chroma` | 21.57 | [22.35, 25.35] | **FAIL** |
| `regions.near_ground.colour_delta_e` | 3.66 | [0.0000, 3.00] | **FAIL** |
| `regions.near_ground.hue` | 84.65 | [55.00, 95.00] | ok |
| `regions.near_clouds.mean_luma` | 125.53 | [119.30, 129.68] | ok |
| `regions.near_clouds.chroma` | 32.98 | [31.32, 34.56] | ok |
| `regions.near_clouds.colour_delta_e` | 0.3985 | [0.0000, 4.00] | ok |
| `regions.cloud_specks.speckle` | 0.0000 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.0585 | <= 0.0500 | **FAIL** |
| `relations[0] (sky_sun - near_ground mean_luma)` | 148.75 | >= 70.00 | ok |

</details>

<details><summary><code>ocean-afternoon</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 110.07 | [103.34, 116.80] | ok |
| `global.median_luma` | 102.80 | [95.56, 110.04] | ok |
| `global.p5_luma` | 27.13 | [23.13, 31.13] | ok |
| `global.p95_luma` | 226.91 | [215.81, 238.01] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2442 | [0.2216, 0.2668] | ok |
| `global.chroma` | 10.22 | [8.72, 11.72] | ok |
| `global.noise` | 7.35 | [5.66, 9.04] | ok |

</details>

<details><summary><code>ocean-buoyancy</code>: 18/18</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 122.07 | [115.03, 129.11] | ok |
| `global.median_luma` | 96.96 | [90.42, 103.50] | ok |
| `global.p5_luma` | 47.69 | [43.69, 51.69] | ok |
| `global.p95_luma` | 234.74 | [222.64, 246.84] | ok |
| `global.clipped` | 0.0032 | [-0.0068, 0.0132] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2771 | [0.2492, 0.3050] | ok |
| `global.chroma` | 20.97 | [18.88, 23.06] | ok |
| `global.noise` | 8.97 | [6.88, 11.06] | ok |
| `regions.barge.mean_luma` | 104.43 | [94.43, 114.43] | ok |
| `regions.barge.chroma` | 38.26 | [32.26, 44.26] | ok |
| `regions.barge.colour_delta_e` | 0.0040 | [0.0000, 8.00] | ok |
| `regions.barge.hue` | 44.37 | [20.00, 70.00] | ok |
| `regions.sea.mean_luma` | 57.67 | [47.67, 67.67] | ok |
| `regions.sea.chroma` | 26.80 | [20.80, 32.80] | ok |
| `regions.sea.hue` | 266.93 | [245.00, 300.00] | ok |

</details>

<details><summary><code>ocean-coast</code>: 9/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0896 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.2828 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 120.78 | [113.69, 128.23] | ok |
| `global.median_luma` | 94.59 | [88.17, 100.67] | ok |
| `global.p5_luma` | 68.02 | [62.99, 71.85] | ok |
| `global.p95_luma` | 245.70 | [233.60, 257.80] | ok |
| `global.clipped` | 0.0017 | [-0.0083, 0.0117] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2286 | [0.2090, 0.2484] | ok |
| `global.chroma` | 13.29 | [11.08, 14.54] | ok |
| `global.noise` | 7.60 | [6.10, 9.32] | ok |

</details>

<details><summary><code>ocean-sunset</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 99.56 | [93.24, 105.88] | ok |
| `global.median_luma` | 97.76 | [91.38, 104.14] | ok |
| `global.p5_luma` | 23.20 | [19.20, 27.20] | ok |
| `global.p95_luma` | 198.86 | [187.46, 210.26] | ok |
| `global.clipped` | 0.0033 | [-0.0067, 0.0133] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2225 | [0.1981, 0.2469] | ok |
| `global.chroma` | 15.05 | [13.55, 16.55] | ok |
| `global.noise` | 5.68 | [4.32, 7.04] | ok |

</details>

<details><summary><code>terrain-materials</code>: 10/13</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0869 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.2809 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 107.57 | [100.78, 114.42] | ok |
| `global.median_luma` | 105.40 | [99.94, 113.78] | ok |
| `global.p5_luma` | 26.36 | [21.94, 29.94] | ok |
| `global.p95_luma` | 205.12 | [192.42, 213.82] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1902 | [0.1682, 0.2080] | ok |
| `global.chroma` | 17.46 | [15.50, 19.98] | ok |
| `global.noise` | 4.90 | [3.58, 6.26] | ok |
| `regions.cloud_specks.speckle` | 0.0000 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.0613 | <= 0.0500 | **FAIL** |

</details>

<details><summary><code>terrain-forest</code>: 7/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.2698 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.4213 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 113.95 | [106.95, 120.79] | ok |
| `global.median_luma` | 110.23 | [110.01, 125.75] | ok |
| `global.p5_luma` | 46.31 | [37.11, 45.11] | **FAIL** |
| `global.p95_luma` | 240.84 | [226.86, 246.80] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1915 | [0.1735, 0.2119] | ok |
| `global.chroma` | 23.35 | [23.91, 29.11] | **FAIL** |
| `global.noise` | 11.21 | [7.81, 13.83] | ok |

</details>

<details><summary><code>biome-forest</code>: 6/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4072 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5561 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 121.40 | [137.87, 152.43] | **FAIL** |
| `global.median_luma` | 105.65 | [135.01, 149.43] | **FAIL** |
| `global.p5_luma` | 33.84 | [46.92, 54.92] | **FAIL** |
| `global.p95_luma` | 242.84 | [228.24, 252.04] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2623 | [0.2184, 0.2656] | ok |
| `global.chroma` | 19.72 | [16.10, 20.10] | ok |
| `global.noise` | 6.59 | [5.58, 9.38] | ok |

</details>

<details><summary><code>decals-courtyard</code>: 34/38</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0438 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.4561 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 113.93 | [106.58, 121.08] | ok |
| `global.median_luma` | 87.63 | [81.55, 93.71] | ok |
| `global.p5_luma` | 84.63 | [78.92, 90.78] | ok |
| `global.p95_luma` | 187.08 | [176.94, 197.94] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1682 | [0.1527, 0.1837] | ok |
| `global.chroma` | 7.86 | [5.98, 8.98] | ok |
| `global.noise` | 3.11 | [2.35, 3.70] | ok |
| `regions.moss.mean_luma` | 73.14 | [69.80, 77.14] | ok |
| `regions.moss.colour_delta_e` | 0.1299 | [0.0000, 4.00] | ok |
| `regions.moss.hue` | 123.82 | [110.00, 145.00] | ok |
| `regions.wall.mean_luma` | 152.40 | [145.77, 160.77] | ok |
| `regions.wall.colour_delta_e` | 0.2890 | [0.0000, 3.00] | ok |
| `regions.grate.mean_luma` | 45.15 | [42.67, 48.47] | ok |
| `regions.grate.colour_delta_e` | 0.1569 | [0.0000, 4.00] | ok |
| `regions.oil.mean_luma` | 65.16 | [61.79, 69.03] | ok |
| `regions.oil.colour_delta_e` | 0.3004 | [0.0000, 4.00] | ok |
| `regions.crate_side.mean_luma` | 88.79 | [84.58, 94.34] | ok |
| `regions.crate_side.chroma` | 34.06 | >= 25.00 | ok |
| `regions.crate_side.colour_delta_e` | 0.3227 | [0.0000, 3.00] | ok |
| `regions.arrow_head.mean_luma` | 203.29 | [195.52, 212.72] | ok |
| `regions.arrow_head.colour_delta_e` | 0.2015 | [0.0000, 3.00] | ok |
| `regions.arrow_shaft.mean_luma` | 187.97 | [180.94, 197.10] | ok |
| `regions.arrow_shaft.colour_delta_e` | 0.2786 | [0.0000, 3.00] | ok |
| `regions.crack.mean_luma` | 70.51 | [66.86, 74.90] | ok |
| `regions.crack.colour_delta_e` | 0.2158 | [0.0000, 4.00] | ok |
| `regions.floor.mean_luma` | 95.13 | [82.16, 91.82] | **FAIL** |
| `regions.floor.colour_delta_e` | 5.52 | [0.0000, 3.00] | **FAIL** |
| `relations[0] (moss - wall chroma)` | 13.48 | >= 10.00 | ok |
| `relations[1] (floor - grate mean_luma)` | 49.98 | >= 30.00 | ok |
| `relations[2] (floor - oil mean_luma)` | 29.97 | >= 18.00 | ok |
| `relations[3] (crate_side - oil mean_luma)` | 23.63 | >= 20.00 | ok |
| `relations[4] (arrow_head - floor mean_luma)` | 108.16 | >= 60.00 | ok |
| `relations[5] (arrow_shaft - floor mean_luma)` | 92.84 | >= 55.00 | ok |
| `relations[6] (floor - crack mean_luma)` | 24.62 | >= 12.00 | ok |

</details>

<details><summary><code>rain-third-person</code>: 10/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0317 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.1350 | <= 0.2500 | ok |
| `global.mean_luma` | 120.57 | [113.52, 127.84] | ok |
| `global.median_luma` | 87.99 | [80.69, 93.73] | ok |
| `global.p5_luma` | 42.47 | [38.72, 46.72] | ok |
| `global.p95_luma` | 237.63 | [226.60, 248.80] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2976 | [0.2771, 0.3201] | ok |
| `global.chroma` | 10.26 | [8.89, 11.89] | ok |
| `global.noise` | 5.43 | [4.42, 6.54] | ok |

</details>

<details><summary><code>rain-looking-down</code>: 5/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4257 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5265 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 107.41 | [133.77, 147.85] | **FAIL** |
| `global.median_luma` | 98.46 | [127.44, 140.86] | **FAIL** |
| `global.p5_luma` | 70.01 | [95.19, 105.21] | **FAIL** |
| `global.p95_luma` | 170.35 | [189.32, 209.24] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1293 | [0.1104, 0.1350] | ok |
| `global.chroma` | 13.04 | [12.07, 15.07] | ok |
| `global.noise` | 5.33 | [3.59, 5.97] | ok |

</details>

<details><summary><code>snowfall</code>: 20/21</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0167 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.0689 | <= 0.1200 | ok |
| `global.mean_luma` | 103.65 | [99.54, 107.78] | ok |
| `global.median_luma` | 110.43 | [106.12, 116.02] | ok |
| `global.p5_luma` | 29.07 | [26.26, 31.06] | ok |
| `global.p95_luma` | 129.42 | [124.18, 134.66] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1066 | [0.0964, 0.1184] | ok |
| `global.chroma` | 3.06 | [2.19, 3.99] | ok |
| `global.noise` | 2.28 | [1.79, 2.87] | ok |
| `regions.sky.mean_luma` | 116.03 | [111.53, 121.03] | ok |
| `regions.sky.chroma` | 1.96 | <= 8.00 | ok |
| `regions.sky.colour_delta_e` | 0.0987 | [0.0000, 3.00] | ok |
| `regions.snow.mean_luma` | 111.59 | [104.84, 118.58] | ok |
| `regions.snow.chroma` | 0.7867 | <= 12.00 | ok |
| `regions.snow.colour_delta_e` | 0.0449 | [0.0000, 3.00] | ok |
| `regions.porch_floor.mean_luma` | 37.76 | [35.38, 39.38] | ok |
| `regions.porch_floor.chroma` | 17.50 | [16.15, 19.15] | ok |
| `regions.porch_floor.colour_delta_e` | 0.1246 | [0.0000, 5.00] | ok |
| `relations[0] (snow - porch_floor lab_l)` | 31.57 | >= 25.00 | ok |

</details>

<details><summary><code>storm-lightning</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0267 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.1029 | <= 0.2500 | ok |
| `global.mean_luma` | 108.69 | [101.63, 115.85] | ok |
| `global.median_luma` | 98.87 | [92.10, 105.20] | ok |
| `global.p5_luma` | 56.52 | [52.45, 60.45] | ok |
| `global.p95_luma` | 168.34 | [157.66, 179.46] | ok |
| `global.clipped` | 0.0009 | [-0.0091, 0.0109] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1578 | [0.1401, 0.1775] | ok |
| `global.chroma` | 11.76 | [10.38, 13.38] | ok |
| `global.noise` | 3.10 | [2.22, 4.17] | ok |

</details>

<details><summary><code>procedural-village</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 107.06 | [100.21, 113.91] | ok |
| `global.median_luma` | 99.14 | [92.56, 105.72] | ok |
| `global.p5_luma` | 56.12 | [52.12, 60.12] | ok |
| `global.p95_luma` | 159.88 | [151.14, 168.62] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1008 | [0.0890, 0.1126] | ok |
| `global.chroma` | 28.93 | [25.79, 32.07] | ok |
| `global.noise` | 2.68 | [1.96, 3.39] | ok |

</details>

<details><summary><code>horizon</code>: 10/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0754 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.2130 | <= 0.2500 | ok |
| `global.mean_luma` | 107.04 | [99.93, 113.41] | ok |
| `global.median_luma` | 98.23 | [92.26, 106.22] | ok |
| `global.p5_luma` | 45.51 | [40.51, 48.51] | ok |
| `global.p95_luma` | 219.90 | [208.16, 227.68] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1834 | [0.1658, 0.1990] | ok |
| `global.chroma` | 16.08 | [13.90, 17.38] | ok |
| `global.noise` | 7.22 | [5.16, 9.30] | ok |

</details>

<details><summary><code>terrain-edits</code>: 9/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.1078 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.3382 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 109.94 | [103.80, 117.10] | ok |
| `global.median_luma` | 104.40 | [97.99, 111.63] | ok |
| `global.p5_luma` | 41.48 | [39.26, 47.26] | ok |
| `global.p95_luma` | 225.96 | [214.40, 235.00] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1890 | [0.1696, 0.2068] | ok |
| `global.chroma` | 29.51 | [26.74, 33.08] | ok |
| `global.noise` | 9.26 | [5.49, 12.85] | ok |

</details>

<details><summary><code>season-spring</code>: 21/22</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0308 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.1172 | <= 0.1200 | ok |
| `global.mean_luma` | 125.98 | [121.97, 130.21] | ok |
| `global.median_luma` | 93.36 | [90.48, 98.20] | ok |
| `global.p5_luma` | 32.25 | [30.63, 35.43] | ok |
| `global.p95_luma` | 234.77 | [226.91, 241.19] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.3255 | [0.3078, 0.3406] | ok |
| `global.chroma` | 9.05 | [8.14, 9.94] | ok |
| `global.noise` | 3.53 | [2.74, 4.42] | ok |
| `regions.sky.mean_luma` | 230.64 | [222.26, 238.62] | ok |
| `regions.sky.chroma` | 4.58 | [3.08, 6.08] | ok |
| `regions.sky.colour_delta_e` | 0.0467 | [0.0000, 4.00] | ok |
| `regions.peaks.mean_luma` | 94.78 | [88.49, 100.51] | ok |
| `regions.peaks.chroma` | 3.18 | [1.68, 4.68] | ok |
| `regions.peaks.colour_delta_e` | 0.1086 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 62.00 | [60.67, 65.25] | ok |
| `regions.ground.chroma` | 18.57 | [16.43, 20.69] | ok |
| `regions.ground.colour_delta_e` | 1.81 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 120.92 | [110.00, 145.00] | ok |
| `relations[0] (peaks / ground mean_luma)` | 1.53 | >= 1.20 | ok |

</details>

<details><summary><code>season-summer</code>: 21/23</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0538 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.2207 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 102.85 | [98.88, 106.78] | ok |
| `global.median_luma` | 107.27 | [102.54, 111.40] | ok |
| `global.p5_luma` | 46.83 | [44.14, 48.94] | ok |
| `global.p95_luma` | 159.83 | [153.33, 165.07] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1423 | [0.1294, 0.1526] | ok |
| `global.chroma` | 27.92 | [26.58, 29.24] | ok |
| `global.noise` | 4.88 | [3.81, 6.17] | ok |
| `regions.sky.mean_luma` | 113.20 | [106.32, 118.70] | ok |
| `regions.sky.chroma` | 36.73 | [33.70, 39.60] | ok |
| `regions.sky.colour_delta_e` | 0.2799 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 274.08 | [245.00, 275.00] | ok |
| `regions.peaks.mean_luma` | 127.73 | [120.54, 133.64] | ok |
| `regions.peaks.chroma` | 14.72 | [13.21, 16.21] | ok |
| `regions.peaks.colour_delta_e` | 0.2449 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 63.60 | [61.48, 67.12] | ok |
| `regions.ground.chroma` | 31.06 | [28.33, 33.53] | ok |
| `regions.ground.colour_delta_e` | 1.80 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 118.36 | [100.00, 135.00] | ok |
| `relations[0] (peaks - ground mean_luma)` | 64.12 | >= 60.00 | ok |

</details>

<details><summary><code>season-autumn</code>: 20/22</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0430 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.1547 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 102.82 | [99.05, 106.71] | ok |
| `global.median_luma` | 109.19 | [104.82, 113.56] | ok |
| `global.p5_luma` | 20.70 | [18.72, 23.52] | ok |
| `global.p95_luma` | 172.83 | [166.62, 178.74] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2043 | [0.1892, 0.2176] | ok |
| `global.chroma` | 9.15 | [8.30, 10.10] | ok |
| `global.noise` | 2.12 | [1.41, 2.84] | ok |
| `regions.sky.mean_luma` | 116.99 | [111.47, 121.75] | ok |
| `regions.sky.chroma` | 9.07 | <= 15.00 | ok |
| `regions.sky.colour_delta_e` | 0.1549 | [0.0000, 4.00] | ok |
| `regions.peaks.mean_luma` | 154.54 | [147.10, 161.74] | ok |
| `regions.peaks.chroma` | 9.16 | [7.65, 10.65] | ok |
| `regions.peaks.colour_delta_e` | 0.0379 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 40.20 | [38.72, 42.72] | ok |
| `regions.ground.chroma` | 10.98 | [9.68, 12.68] | ok |
| `regions.ground.red_minus_green` | 2.21 | >= -3.00 | ok |
| `regions.ground.colour_delta_e` | 1.20 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 102.56 | [75.00, 115.00] | ok |

</details>

<details><summary><code>season-winter</code>: 20/20</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0113 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0600 | <= 0.1200 | ok |
| `global.mean_luma` | 103.59 | [99.46, 107.72] | ok |
| `global.median_luma` | 103.76 | [99.80, 107.72] | ok |
| `global.p5_luma` | 73.41 | [70.50, 76.18] | ok |
| `global.p95_luma` | 139.39 | [133.54, 145.24] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.0889 | [0.0818, 0.0964] | ok |
| `global.chroma` | 6.41 | [5.51, 7.31] | ok |
| `global.noise` | 2.70 | [1.89, 3.53] | ok |
| `regions.sky.mean_luma` | 116.27 | [111.59, 121.09] | ok |
| `regions.sky.chroma` | 7.06 | <= 15.00 | ok |
| `regions.sky.colour_delta_e` | 0.0276 | [0.0000, 3.00] | ok |
| `regions.peaks.mean_luma` | 121.90 | [115.44, 128.38] | ok |
| `regions.peaks.chroma` | 7.49 | [5.99, 8.99] | ok |
| `regions.peaks.colour_delta_e` | 0.0045 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 79.49 | [74.29, 84.51] | ok |
| `regions.ground.chroma` | 6.08 | <= 12.00 | ok |
| `regions.ground.colour_delta_e` | 0.0288 | [0.0000, 3.00] | ok |

</details>

<details><summary><code>scatter-curves</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0017 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0132 | <= 0.2500 | ok |
| `global.mean_luma` | 103.36 | [96.78, 109.94] | ok |
| `global.median_luma` | 105.07 | [98.44, 111.86] | ok |
| `global.p5_luma` | 70.88 | [66.42, 75.34] | ok |
| `global.p95_luma` | 113.59 | [106.54, 120.64] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0545 | [0.0445, 0.0645] | ok |
| `global.chroma` | 47.75 | [42.69, 52.81] | ok |
| `global.noise` | 4.33 | [2.92, 5.74] | ok |

</details>

<details><summary><code>foliage-backlit</code>: 6/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3318 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5239 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 115.67 | [127.45, 140.87] | **FAIL** |
| `global.median_luma` | 125.25 | [153.59, 169.75] | **FAIL** |
| `global.p5_luma` | 24.86 | [22.01, 30.01] | ok |
| `global.p95_luma` | 239.17 | [227.26, 251.26] | ok |
| `global.clipped` | 0.0000 | [-0.0090, 0.0110] | ok |
| `global.crushed` | 0.0000 | [-0.0099, 0.0101] | ok |
| `global.contrast` | 0.2803 | [0.2632, 0.3216] | ok |
| `global.chroma` | 23.49 | [15.23, 18.61] | **FAIL** |
| `global.noise` | 4.33 | [3.58, 5.96] | ok |

</details>

<details><summary><code>parallax-courtyard</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0059 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0172 | <= 0.2500 | ok |
| `global.mean_luma` | 106.82 | [100.20, 113.46] | ok |
| `global.median_luma` | 89.55 | [83.42, 95.68] | ok |
| `global.p5_luma` | 44.28 | [40.30, 48.30] | ok |
| `global.p95_luma` | 215.76 | [204.46, 227.06] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2091 | [0.1881, 0.2303] | ok |
| `global.chroma` | 22.00 | [19.86, 24.14] | ok |
| `global.noise` | 7.61 | [5.35, 9.87] | ok |

</details>

<details><summary><code>parallax-courtyard-off</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0058 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0174 | <= 0.2500 | ok |
| `global.mean_luma` | 107.00 | [100.35, 113.65] | ok |
| `global.median_luma` | 89.77 | [83.62, 95.92] | ok |
| `global.p5_luma` | 46.27 | [42.26, 50.26] | ok |
| `global.p95_luma` | 214.90 | [203.60, 226.20] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2072 | [0.1862, 0.2282] | ok |
| `global.chroma` | 22.21 | [20.05, 24.37] | ok |
| `global.noise` | 7.44 | [5.23, 9.65] | ok |

</details>

<details><summary><code>parallax-closeup</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0053 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0171 | <= 0.2500 | ok |
| `global.mean_luma` | 106.65 | [100.02, 113.28] | ok |
| `global.median_luma` | 90.48 | [84.28, 96.68] | ok |
| `global.p5_luma` | 43.02 | [39.02, 47.02] | ok |
| `global.p95_luma` | 218.69 | [207.19, 230.19] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2116 | [0.1901, 0.2331] | ok |
| `global.chroma` | 22.54 | [20.38, 24.70] | ok |
| `global.noise` | 7.02 | [5.04, 9.00] | ok |

</details>

<details><summary><code>parallax-closeup-off</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0055 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0172 | <= 0.2500 | ok |
| `global.mean_luma` | 106.77 | [100.13, 113.41] | ok |
| `global.median_luma` | 90.27 | [84.08, 96.46] | ok |
| `global.p5_luma` | 46.20 | [42.21, 50.21] | ok |
| `global.p95_luma` | 217.62 | [206.12, 229.12] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0001 | [-0.0099, 0.0101] | ok |
| `global.contrast` | 0.2071 | [0.1860, 0.2282] | ok |
| `global.chroma` | 22.95 | [20.74, 25.16] | ok |
| `global.noise` | 6.85 | [4.91, 8.79] | ok |

</details>

<details><summary><code>foliage-frontlit</code>: 5/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4159 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5478 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 108.37 | [127.20, 140.60] | **FAIL** |
| `global.median_luma` | 98.46 | [126.53, 139.85] | **FAIL** |
| `global.p5_luma` | 33.08 | [34.45, 42.45] | **FAIL** |
| `global.p95_luma` | 223.12 | [214.28, 236.88] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0099, 0.0101] | ok |
| `global.contrast` | 0.2032 | [0.1854, 0.2266] | ok |
| `global.chroma` | 29.32 | [23.87, 29.17] | **FAIL** |
| `global.noise` | 5.12 | [4.88, 8.14] | ok |

</details>

<details><summary><code>vista</code>: 19/23</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0953 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.2192 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 111.56 | [107.26, 115.56] | ok |
| `global.median_luma` | 92.99 | [89.75, 97.79] | ok |
| `global.p5_luma` | 54.11 | [50.62, 55.46] | ok |
| `global.p95_luma` | 223.40 | [216.33, 228.17] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2009 | [0.1891, 0.2051] | ok |
| `global.chroma` | 14.51 | [13.34, 15.42] | ok |
| `global.noise` | 5.03 | [4.10, 6.16] | ok |
| `regions.sky.mean_luma` | 104.69 | [98.02, 108.62] | ok |
| `regions.sky.chroma` | 24.23 | [21.31, 26.93] | ok |
| `regions.sky.colour_delta_e` | 0.5250 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 276.46 | [255.00, 285.00] | ok |
| `regions.far_range.mean_luma` | 115.58 | [107.93, 120.69] | ok |
| `regions.far_range.chroma` | 8.96 | [7.15, 10.15] | ok |
| `regions.far_range.colour_delta_e` | 1.25 | [0.0000, 4.00] | ok |
| `regions.near_slopes.mean_luma` | 76.32 | [74.97, 84.69] | ok |
| `regions.near_slopes.chroma` | 21.10 | [19.53, 23.19] | ok |
| `regions.near_slopes.colour_delta_e` | 8.06 | [0.0000, 3.00] | **FAIL** |
| `regions.near_slopes.hue` | 126.96 | [90.00, 120.00] | **FAIL** |
| `relations[0] (far_range - near_slopes lab_b)` | -20.53 | <= -15.00 | ok |

</details>

<details><summary><code>vista-valley</code>: 24/29</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.1306 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.2300 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 116.11 | [111.46, 119.88] | ok |
| `global.median_luma` | 93.69 | [91.64, 99.82] | ok |
| `global.p5_luma` | 61.93 | [57.71, 62.81] | ok |
| `global.p95_luma` | 229.19 | [221.33, 233.45] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1975 | [0.1853, 0.1995] | ok |
| `global.chroma` | 20.88 | [20.00, 23.16] | ok |
| `global.noise` | 2.71 | [2.19, 3.36] | ok |
| `regions.sky.mean_luma` | 68.83 | [61.82, 71.44] | ok |
| `regions.sky.chroma` | 28.90 | [25.35, 31.83] | ok |
| `regions.sky.colour_delta_e` | 0.7421 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 273.98 | [255.00, 285.00] | ok |
| `regions.far_range.mean_luma` | 72.13 | [65.38, 73.56] | ok |
| `regions.far_range.chroma` | 10.35 | [8.17, 12.35] | ok |
| `regions.far_range.colour_delta_e` | 0.9912 | [0.0000, 4.00] | ok |
| `regions.far_range.hue` | 276.37 | [255.00, 290.00] | ok |
| `regions.valley_floor.mean_luma` | 88.83 | [86.30, 97.08] | ok |
| `regions.valley_floor.chroma` | 34.56 | [32.20, 40.12] | ok |
| `regions.valley_floor.colour_delta_e` | 6.75 | [0.0000, 3.00] | **FAIL** |
| `regions.valley_floor.hue` | 112.63 | [85.00, 110.00] | **FAIL** |
| `regions.near_cloud.mean_luma` | 184.08 | [175.09, 186.57] | ok |
| `regions.near_cloud.chroma` | 7.36 | [5.74, 8.94] | ok |
| `regions.near_cloud.colour_delta_e` | 0.8951 | [0.0000, 4.00] | ok |
| `regions.cloud_specks.speckle` | 0.0000 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.1155 | <= 0.0500 | **FAIL** |
| `relations[0] (far_range - valley_floor lab_b)` | -41.13 | <= -30.00 | ok |

</details>

