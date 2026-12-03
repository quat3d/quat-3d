### Look targets

Each capture against `tests/looks/<scene>.json` (`scripts/look_targets.py`; bless: docs/DEVELOPMENT.md, "Look targets").

| Scene | Look | Checks | FLIP mean | Failed |
|---|---|---|---|---|
| `showcase-editor` | pass | 11/11 | 0.0052 | - |
| `editor-inspector` | pass | 11/11 | 0.0102 | - |
| `showcase` | pass | 11/11 | 0.0062 | - |
| `terrain` | pass | 11/11 | 0.0019 | - |
| `physics` | pass | 11/11 | 0.0037 | - |
| `cinematic` | **FAIL** | 25/27 | 0.0388 | reference.flip_mean 0.0388 outside <= 0.0150; reference.flip_p99 0.1695 outside <= 0.1200 |
| `sunrise` | pass | 11/11 | 0.0095 | - |
| `noon` | pass | 11/11 | 0.0065 | - |
| `sunset` | pass | 11/11 | 0.0072 | - |
| `twilight` | pass | 15/15 | 0.0048 | - |
| `night` | pass | 12/12 | 0.0068 | - |
| `editor-time-of-day` | pass | 11/11 | 0.0050 | - |
| `showcase-hdri` | pass | 11/11 | 0.0028 | - |
| `mountain-forest` | **FAIL** | 11/12 | 0.0468 | reference.flip_mean 0.0468 outside <= 0.0300 |
| `clouds-clear` | pass | 24/24 | 0.0037 | - |
| `clouds-cumulus` | pass | 24/24 | 0.0039 | - |
| `clouds-overcast` | pass | 21/21 | 0.0036 | - |
| `clouds-sunset` | pass | 24/24 | 0.0032 | - |
| `clouds-inside-layer` | pass | 19/19 | 0.0029 | - |
| `foggy-valley` | **FAIL** | 7/11 | 0.2500 | reference.flip_mean 0.2500 outside <= 0.0300; reference.flip_p99 0.5546 outside <= 0.2500; global.chroma 6.13 outside [8.55, 11.55]; global.noise 2.27 outside [1.03, 2.03] |
| `vista-haze-noon` | **FAIL** | 25/26 | 0.0364 | reference.flip_mean 0.0364 outside <= 0.0150 |
| `vista-haze-sunset` | **FAIL** | 28/30 | 0.0291 | reference.flip_mean 0.0291 outside <= 0.0150; regions.cloud_specks.flip_p99 0.0612 outside <= 0.0500 |
| `ocean-afternoon` | pass | 11/11 | 0.0049 | - |
| `ocean-buoyancy` | pass | 18/18 | 0.0129 | - |
| `ocean-coast` | pass | 11/11 | 0.0049 | - |
| `ocean-sunset` | pass | 11/11 | 0.0059 | - |
| `terrain-materials` | pass | 13/13 | 0.0050 | - |
| `terrain-forest` | **FAIL** | 10/11 | 0.0335 | reference.flip_mean 0.0335 outside <= 0.0300 |
| `gi-room` | no target | 0/0 | - | - |
| `gi-room-off` | no target | 0/0 | - | - |
| `gi-room-media` | no target | 0/0 | - | - |
| `gi-room-media-off` | no target | 0/0 | - | - |
| `rain-third-person` | **FAIL** | 9/11 | 0.0795 | reference.flip_mean 0.0795 outside <= 0.0300; reference.flip_p99 0.3712 outside <= 0.2500 |
| `snowfall` | **FAIL** | 18/21 | 0.0300 | reference.flip_mean 0.0300 outside <= 0.0150; reference.flip_p99 0.1344 outside <= 0.1200; global.noise 3.67 outside [2.48, 3.56] |
| `storm-lightning` | **FAIL** | 5/11 | 0.2159 | reference.flip_mean 0.2159 outside <= 0.0300; reference.flip_p99 0.3364 outside <= 0.2500; global.median_luma 126.01 outside [127.47, 140.57]; global.p95_luma 211.21 outside [188.10, 209.90]; global.contrast 0.1934 outside [0.1424, 0.1798]; global.chroma 10.37 outside [10.37, 13.37] |
| `procedural-village` | pass | 11/11 | 0.0076 | - |
| `horizon` | pass | 11/11 | 0.0192 | - |
| `terrain-edits` | pass | 11/11 | 0.0028 | - |
| `season-spring` | **FAIL** | 19/22 | 0.0557 | reference.flip_mean 0.0557 outside <= 0.0150; reference.flip_p99 0.2102 outside <= 0.1200; global.noise 5.35 outside [3.48, 5.16] |
| `season-summer` | **FAIL** | 13/23 | 0.1823 | reference.flip_mean 0.1823 outside <= 0.0150; reference.flip_p99 0.4702 outside <= 0.1200; global.median_luma 147.21 outside [138.18, 147.04]; global.p5_luma 44.37 outside [55.04, 59.84]; global.contrast 0.1915 outside [0.1535, 0.1767]; global.chroma 21.69 outside [22.26, 24.92]; global.noise 8.19 outside [5.23, 7.59]; regions.ground.mean_luma 69.95 outside [80.36, 86.00]; regions.ground.chroma 24.61 outside [27.27, 32.47]; regions.ground.colour_delta_e 5.66 outside [0.0000, 3.00] |
| `season-autumn` | **FAIL** | 18/22 | 0.0809 | reference.flip_mean 0.0809 outside <= 0.0150; reference.flip_p99 0.2870 outside <= 0.1200; global.p5_luma 14.21 outside [15.72, 20.52]; regions.ground.mean_luma 45.02 outside [47.13, 51.13] |
| `season-winter` | **FAIL** | 16/20 | 0.0458 | reference.flip_mean 0.0458 outside <= 0.0150; reference.flip_p99 0.1936 outside <= 0.1200; global.p5_luma 99.76 outside [101.64, 107.32]; global.noise 4.67 outside [2.64, 4.28] |
| `follow-wall` | no target | 0/0 | - | - |
| `scatter-curves` | pass | 11/11 | 0.0078 | - |
| `morph-birds` | no target | 0/0 | - | - |
| `parallax-courtyard` | pass | 11/11 | 0.0137 | - |
| `parallax-courtyard-off` | pass | 11/11 | 0.0082 | - |
| `parallax-closeup` | pass | 11/11 | 0.0175 | - |
| `parallax-closeup-off` | pass | 11/11 | 0.0081 | - |
| `vista` | pass | 23/23 | 0.0056 | - |
| `vista-valley` | pass | 29/29 | 0.0046 | - |

<details><summary><code>showcase-editor</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0052 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0460 | <= 0.2500 | ok |
| `global.mean_luma` | 68.45 | [65.03, 71.77] | ok |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 143.99 | [136.34, 151.64] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2176 | [0.1962, 0.2388] | ok |
| `global.chroma` | 4.15 | [2.65, 5.65] | ok |
| `global.noise` | 9.06 | [6.78, 11.26] | ok |

</details>

<details><summary><code>editor-inspector</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0102 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.2198 | <= 0.2500 | ok |
| `global.mean_luma` | 71.23 | [67.91, 74.95] | ok |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 144.14 | [136.49, 151.79] | ok |
| `global.clipped` | 0.0022 | [-0.0078, 0.0122] | ok |
| `global.crushed` | 0.0020 | [-0.0080, 0.0120] | ok |
| `global.contrast` | 0.2202 | [0.1985, 0.2417] | ok |
| `global.chroma` | 4.65 | [3.36, 6.36] | ok |
| `global.noise` | 11.06 | [8.29, 13.79] | ok |

</details>

<details><summary><code>showcase</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0062 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0433 | <= 0.2500 | ok |
| `global.mean_luma` | 140.87 | [133.95, 147.75] | ok |
| `global.median_luma` | 142.80 | [135.95, 149.65] | ok |
| `global.p5_luma` | 121.66 | [116.09, 127.29] | ok |
| `global.p95_luma` | 153.20 | [145.53, 160.85] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0616 | [0.0515, 0.0715] | ok |
| `global.chroma` | 6.15 | [4.67, 7.67] | ok |
| `global.noise` | 2.34 | [1.83, 2.85] | ok |

</details>

<details><summary><code>terrain</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0019 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0131 | <= 0.2500 | ok |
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

<details><summary><code>cinematic</code>: 25/27</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0388 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.1695 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 117.04 | [113.61, 120.55] | ok |
| `global.median_luma` | 90.84 | [88.27, 93.53] | ok |
| `global.p5_luma` | 25.35 | [23.17, 27.97] | ok |
| `global.p95_luma` | 245.28 | [237.90, 252.66] | ok |
| `global.clipped` | 0.0123 | [0.0062, 0.0182] | ok |
| `global.crushed` | 0.0024 | [-0.0036, 0.0084] | ok |
| `global.contrast` | 0.2876 | [0.2692, 0.3050] | ok |
| `global.chroma` | 16.53 | [15.70, 17.50] | ok |
| `global.noise` | 13.19 | [10.99, 14.97] | ok |
| `regions.sun.mean_luma` | 191.51 | [183.34, 199.64] | ok |
| `regions.sun.chroma` | 10.11 | [8.62, 11.62] | ok |
| `regions.sun.colour_delta_e` | 0.0060 | [0.0000, 3.00] | ok |
| `regions.sky.mean_luma` | 123.65 | [118.60, 128.52] | ok |
| `regions.sky.chroma` | 12.91 | [11.45, 14.45] | ok |
| `regions.sky.colour_delta_e` | 0.0412 | [0.0000, 4.00] | ok |
| `regions.treeline.mean_luma` | 182.57 | [174.86, 189.96] | ok |
| `regions.treeline.chroma` | 7.77 | [6.29, 9.29] | ok |
| `regions.treeline.colour_delta_e` | 0.0437 | [0.0000, 4.00] | ok |
| `regions.foreground.mean_luma` | 55.61 | [53.93, 57.95] | ok |
| `regions.foreground.chroma` | 22.51 | [20.80, 24.54] | ok |
| `regions.foreground.colour_delta_e` | 0.1491 | [0.0000, 3.00] | ok |
| `regions.foreground.hue` | 108.81 | [100.00, 140.00] | ok |
| `relations[0] (sun - foreground mean_luma)` | 135.91 | >= 100.00 | ok |
| `relations[1] (treeline - foreground mean_luma)` | 126.96 | >= 80.00 | ok |
| `relations[2] (sun - sky lab_b)` | 5.27 | >= 4.00 | ok |

</details>

<details><summary><code>sunrise</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0095 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0359 | <= 0.2500 | ok |
| `global.mean_luma` | 117.63 | [111.52, 123.64] | ok |
| `global.median_luma` | 124.48 | [118.65, 130.31] | ok |
| `global.p5_luma` | 67.04 | [62.26, 71.98] | ok |
| `global.p95_luma` | 179.55 | [169.86, 189.26] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1278 | [0.1166, 0.1388] | ok |
| `global.chroma` | 20.42 | [18.90, 21.90] | ok |
| `global.noise` | 2.46 | [1.96, 2.96] | ok |

</details>

<details><summary><code>noon</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0065 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0455 | <= 0.2500 | ok |
| `global.mean_luma` | 137.63 | [130.69, 144.51] | ok |
| `global.median_luma` | 139.80 | [132.90, 146.70] | ok |
| `global.p5_luma` | 119.12 | [113.47, 124.77] | ok |
| `global.p95_luma` | 148.69 | [141.11, 156.23] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0608 | [0.0507, 0.0707] | ok |
| `global.chroma` | 5.98 | [4.50, 7.50] | ok |
| `global.noise` | 2.29 | [1.79, 2.79] | ok |

</details>

<details><summary><code>sunset</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0072 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0313 | <= 0.2500 | ok |
| `global.mean_luma` | 120.87 | [114.65, 127.09] | ok |
| `global.median_luma` | 117.13 | [111.62, 122.64] | ok |
| `global.p5_luma` | 70.47 | [65.72, 75.22] | ok |
| `global.p95_luma` | 217.04 | [205.44, 228.64] | ok |
| `global.clipped` | 0.0001 | [-0.0099, 0.0101] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1460 | [0.1301, 0.1621] | ok |
| `global.chroma` | 20.93 | [19.21, 22.63] | ok |
| `global.noise` | 2.17 | [1.67, 2.67] | ok |

</details>

<details><summary><code>twilight</code>: 15/15</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0048 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0247 | <= 0.2500 | ok |
| `global.mean_luma` | 67.58 | [64.19, 70.97] | ok |
| `global.median_luma` | 54.44 | [51.64, 57.24] | ok |
| `global.p5_luma` | 41.57 | [37.44, 45.44] | ok |
| `global.p95_luma` | 143.38 | [136.34, 150.42] | ok |
| `global.clipped` | 0.0064 | [-0.0036, 0.0164] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1463 | [0.1321, 0.1605] | ok |
| `global.chroma` | 29.08 | [26.11, 32.05] | ok |
| `global.noise` | 1.92 | [1.41, 2.41] | ok |
| `regions.ground.mean_luma` | 57.95 | <= 120.00 | ok |
| `regions.lamp.glow_peak` | 254.86 | >= 245.00 | ok |
| `regions.lamp.glow_halo` | 1.27 | >= 1.10 | ok |
| `regions.lamp.glare` | 0.1779 | <= 0.4000 | ok |

</details>

<details><summary><code>night</code>: 12/12</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0068 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0502 | <= 0.2500 | ok |
| `global.mean_luma` | 25.68 | [24.14, 27.14] | ok |
| `global.median_luma` | 4.93 | [3.43, 6.43] | ok |
| `global.p5_luma` | 0.9278 | [-3.07, 4.93] | ok |
| `global.p95_luma` | 71.00 | [67.00, 75.00] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.4542 | [0.3402, 0.5722] | ok |
| `global.contrast` | 0.1155 | [0.1047, 0.1259] | ok |
| `global.chroma` | 0.5196 | [-0.9885, 2.01] | ok |
| `global.noise` | 1.58 | [1.15, 2.15] | ok |
| `regions.ground.mean_luma` | 2.51 | >= 2.00 | ok |

</details>

<details><summary><code>editor-time-of-day</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0050 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0400 | <= 0.2500 | ok |
| `global.mean_luma` | 62.97 | [59.74, 66.14] | ok |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 155.00 | [146.17, 163.51] | ok |
| `global.clipped` | 0.0001 | [-0.0099, 0.0101] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1968 | [0.1762, 0.2172] | ok |
| `global.chroma` | 9.85 | [8.33, 11.33] | ok |
| `global.noise` | 10.55 | [7.89, 13.15] | ok |

</details>

<details><summary><code>showcase-hdri</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0028 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0197 | <= 0.2500 | ok |
| `global.mean_luma` | 135.96 | [129.16, 142.76] | ok |
| `global.median_luma` | 180.09 | [171.09, 189.09] | ok |
| `global.p5_luma` | 25.43 | [21.43, 29.43] | ok |
| `global.p95_luma` | 183.23 | [174.07, 192.39] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2469 | [0.2222, 0.2716] | ok |
| `global.chroma` | 8.20 | [6.70, 9.70] | ok |
| `global.noise` | 3.69 | [2.77, 4.61] | ok |

</details>

<details><summary><code>mountain-forest</code>: 11/12</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0468 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.1771 | <= 0.2500 | ok |
| `global.mean_luma` | 128.68 | [125.90, 135.18] | ok |
| `global.median_luma` | 133.07 | [124.74, 140.10] | ok |
| `global.p5_luma` | 26.54 | [23.11, 31.11] | ok |
| `global.p95_luma` | 239.18 | [228.37, 249.57] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2671 | [0.2391, 0.2911] | ok |
| `global.chroma` | 23.72 | [21.35, 25.47] | ok |
| `global.noise` | 9.49 | [5.90, 11.44] | ok |
| `regions.snowcaps.near_white` | 0.2892 | [0.1870, 0.3870] | ok |

</details>

<details><summary><code>clouds-clear</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0037 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0134 | <= 0.1200 | ok |
| `global.mean_luma` | 138.98 | [134.86, 143.12] | ok |
| `global.median_luma` | 140.89 | [136.65, 145.13] | ok |
| `global.p5_luma` | 83.61 | [81.07, 86.15] | ok |
| `global.p95_luma` | 203.90 | [198.17, 209.63] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1466 | [0.1385, 0.1547] | ok |
| `global.chroma` | 28.01 | [26.30, 29.72] | ok |
| `global.noise` | 2.54 | [2.13, 2.96] | ok |
| `regions.zenith.mean_luma` | 101.31 | [97.18, 105.44] | ok |
| `regions.zenith.chroma` | 34.33 | [30.90, 37.76] | ok |
| `regions.zenith.colour_delta_e` | 0.0046 | [0.0000, 3.00] | ok |
| `regions.zenith.hue` | 274.31 | [260.00, 290.00] | ok |
| `regions.horizon.mean_luma` | 182.90 | [175.52, 190.28] | ok |
| `regions.horizon.chroma` | 17.73 | [15.98, 19.48] | ok |
| `regions.horizon.colour_delta_e` | 0.0090 | [0.0000, 3.00] | ok |
| `regions.horizon.hue` | 244.81 | [230.00, 260.00] | ok |
| `regions.ground.mean_luma` | 159.52 | [153.11, 165.93] | ok |
| `regions.ground.chroma` | 38.70 | [34.82, 42.58] | ok |
| `regions.ground.colour_delta_e` | 0.0036 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 105.22 | [95.00, 115.00] | ok |
| `relations[0] (horizon - zenith mean_luma)` | 81.59 | >= 50.00 | ok |

</details>

<details><summary><code>clouds-cumulus</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0039 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0155 | <= 0.1200 | ok |
| `global.mean_luma` | 135.62 | [131.48, 139.76] | ok |
| `global.median_luma` | 138.26 | [134.02, 142.50] | ok |
| `global.p5_luma` | 70.46 | [67.90, 73.02] | ok |
| `global.p95_luma` | 220.07 | [214.38, 225.76] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1771 | [0.1689, 0.1853] | ok |
| `global.chroma` | 25.81 | [24.13, 27.49] | ok |
| `global.noise` | 2.47 | [2.05, 2.90] | ok |
| `regions.zenith.mean_luma` | 85.83 | [81.69, 89.97] | ok |
| `regions.zenith.chroma` | 33.99 | [30.56, 37.42] | ok |
| `regions.zenith.colour_delta_e` | 0.0048 | [0.0000, 3.00] | ok |
| `regions.zenith.hue` | 277.17 | [260.00, 290.00] | ok |
| `regions.clouds.mean_luma` | 192.82 | [186.90, 198.74] | ok |
| `regions.clouds.chroma` | 8.35 | [6.27, 10.43] | ok |
| `regions.clouds.colour_delta_e` | 0.0041 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 152.87 | [146.38, 159.36] | ok |
| `regions.ground.chroma` | 40.67 | [36.67, 44.67] | ok |
| `regions.ground.colour_delta_e` | 0.0018 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 104.40 | [95.00, 115.00] | ok |
| `relations[0] (clouds - zenith mean_luma)` | 106.99 | >= 25.00 | ok |
| `relations[1] (zenith - clouds chroma)` | 25.64 | >= 8.00 | ok |

</details>

<details><summary><code>clouds-overcast</code>: 21/21</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0036 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0138 | <= 0.1200 | ok |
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
| `regions.clouds.colour_delta_e` | 0.0062 | [0.0000, 4.00] | ok |
| `regions.zenith.mean_luma` | 194.75 | [190.73, 198.77] | ok |
| `regions.zenith.chroma` | 2.26 | <= 8.00 | ok |
| `regions.zenith.colour_delta_e` | 0.0049 | [0.0000, 3.00] | ok |
| `regions.ground.mean_luma` | 75.62 | [72.16, 79.08] | ok |
| `regions.ground.chroma` | 23.80 | [21.92, 25.68] | ok |
| `regions.ground.colour_delta_e` | 0.0040 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 107.74 | [100.00, 130.00] | ok |

</details>

<details><summary><code>clouds-sunset</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0032 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0116 | <= 0.1200 | ok |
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
| `regions.sky.colour_delta_e` | 0.0034 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 278.04 | [260.00, 290.00] | ok |
| `regions.lit_clouds.mean_luma` | 223.14 | [216.06, 230.22] | ok |
| `regions.lit_clouds.chroma` | 38.83 | [37.18, 40.50] | ok |
| `regions.lit_clouds.colour_delta_e` | 0.0012 | [0.0000, 4.00] | ok |
| `regions.lit_clouds.hue` | 94.32 | [20.00, 100.00] | ok |
| `regions.ground.mean_luma` | 60.31 | [58.31, 62.31] | ok |
| `regions.ground.chroma` | 29.74 | [28.24, 31.24] | ok |
| `regions.ground.colour_delta_e` | 0.0047 | [0.0000, 3.00] | ok |
| `relations[0] (lit_clouds - sky lab_b)` | 59.30 | >= 40.00 | ok |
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

<details><summary><code>foggy-valley</code>: 7/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.2500 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5546 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 135.95 | [127.21, 140.73] | ok |
| `global.median_luma` | 152.07 | [141.61, 156.05] | ok |
| `global.p5_luma` | 43.35 | [37.83, 45.83] | ok |
| `global.p95_luma` | 218.47 | [198.50, 220.70] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2173 | [0.1910, 0.2380] | ok |
| `global.chroma` | 6.13 | [8.55, 11.55] | **FAIL** |
| `global.noise` | 2.27 | [1.03, 2.03] | **FAIL** |

</details>

<details><summary><code>vista-haze-noon</code>: 25/26</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0364 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.0633 | <= 0.1200 | ok |
| `global.mean_luma` | 140.38 | [136.25, 144.49] | ok |
| `global.median_luma` | 120.31 | [116.64, 124.68] | ok |
| `global.p5_luma` | 88.66 | [84.96, 90.80] | ok |
| `global.p95_luma` | 207.93 | [201.63, 212.39] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1599 | [0.1520, 0.1640] | ok |
| `global.chroma` | 10.81 | [10.04, 11.84] | ok |
| `global.noise` | 1.42 | [1.04, 1.64] | ok |
| `global.horizon_step` | 11.79 | <= 40.00 | ok |
| `regions.sky.mean_luma` | 138.66 | [133.36, 142.44] | ok |
| `regions.sky.chroma` | 15.52 | [13.28, 17.68] | ok |
| `regions.sky.colour_delta_e` | 0.2804 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 279.27 | [260.00, 290.00] | ok |
| `regions.far_haze.mean_luma` | 156.90 | [150.18, 163.30] | ok |
| `regions.far_haze.chroma` | 11.88 | [10.26, 13.26] | ok |
| `regions.far_haze.colour_delta_e` | 0.1280 | [0.0000, 3.00] | ok |
| `regions.far_haze.hue` | 263.31 | [245.00, 275.00] | ok |
| `regions.near_ground.mean_luma` | 107.60 | [103.42, 113.42] | ok |
| `regions.near_ground.chroma` | 14.41 | [13.36, 16.36] | ok |
| `regions.near_ground.colour_delta_e` | 0.4727 | [0.0000, 4.00] | ok |
| `regions.near_ground.hue` | 124.62 | [110.00, 145.00] | ok |
| `relations[0] (far_haze - near_ground lab_b)` | -22.86 | <= -15.00 | ok |
| `relations[1] (far_haze - near_ground mean_luma)` | 49.30 | >= 20.00 | ok |

</details>

<details><summary><code>vista-haze-sunset</code>: 28/30</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0291 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.0819 | <= 0.1200 | ok |
| `global.mean_luma` | 119.47 | [115.97, 123.01] | ok |
| `global.median_luma` | 96.82 | [93.48, 99.76] | ok |
| `global.p5_luma` | 52.96 | [50.77, 55.57] | ok |
| `global.p95_luma` | 213.77 | [207.68, 219.68] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2202 | [0.2095, 0.2307] | ok |
| `global.chroma` | 23.11 | [22.67, 24.47] | ok |
| `global.noise` | 1.59 | [1.19, 1.79] | ok |
| `global.horizon_step` | 20.87 | <= 40.00 | ok |
| `regions.sky_sun.mean_luma` | 225.07 | [217.76, 232.26] | ok |
| `regions.sky_sun.chroma` | 29.99 | [28.11, 31.89] | ok |
| `regions.sky_sun.colour_delta_e` | 0.0135 | [0.0000, 4.00] | ok |
| `regions.sky_sun.hue` | 93.55 | [60.00, 95.00] | ok |
| `regions.far_haze.mean_luma` | 110.69 | [105.32, 116.10] | ok |
| `regions.far_haze.chroma` | 18.27 | [17.24, 20.24] | ok |
| `regions.far_haze.colour_delta_e` | 0.3046 | [0.0000, 4.00] | ok |
| `regions.far_haze.hue` | 65.15 | [45.00, 85.00] | ok |
| `regions.near_ground.mean_luma` | 59.59 | [56.89, 62.63] | ok |
| `regions.near_ground.chroma` | 19.54 | [19.03, 22.03] | ok |
| `regions.near_ground.colour_delta_e` | 0.5559 | [0.0000, 3.00] | ok |
| `regions.near_ground.hue` | 68.17 | [55.00, 95.00] | ok |
| `regions.near_clouds.mean_luma` | 156.85 | [151.71, 162.09] | ok |
| `regions.near_clouds.chroma` | 29.62 | [28.02, 31.26] | ok |
| `regions.near_clouds.colour_delta_e` | 0.0229 | [0.0000, 4.00] | ok |
| `regions.cloud_specks.speckle` | 0.0000 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.0612 | <= 0.0500 | **FAIL** |
| `relations[0] (sky_sun - near_ground mean_luma)` | 165.47 | >= 70.00 | ok |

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
| `reference.flip_p99` | 0.1720 | <= 0.2500 | ok |
| `global.mean_luma` | 140.64 | [133.58, 147.66] | ok |
| `global.median_luma` | 131.59 | [125.07, 138.15] | ok |
| `global.p5_luma` | 51.34 | [47.34, 55.34] | ok |
| `global.p95_luma` | 242.72 | [230.62, 254.82] | ok |
| `global.clipped` | 0.0004 | [-0.0096, 0.0104] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2798 | [0.2519, 0.3077] | ok |
| `global.chroma` | 20.78 | [18.68, 22.86] | ok |
| `global.noise` | 8.40 | [6.32, 10.50] | ok |
| `regions.barge.mean_luma` | 132.51 | [123.50, 143.50] | ok |
| `regions.barge.chroma` | 36.16 | [29.73, 41.73] | ok |
| `regions.barge.colour_delta_e` | 0.3440 | [0.0000, 8.00] | ok |
| `regions.barge.hue` | 44.19 | [20.00, 70.00] | ok |
| `regions.sea.mean_luma` | 72.07 | [62.03, 82.03] | ok |
| `regions.sea.chroma` | 33.75 | [27.74, 39.74] | ok |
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

<details><summary><code>terrain-forest</code>: 10/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0335 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.1266 | <= 0.2500 | ok |
| `global.mean_luma` | 141.88 | [134.90, 148.74] | ok |
| `global.median_luma` | 155.11 | [146.98, 162.72] | ok |
| `global.p5_luma` | 50.04 | [45.97, 53.97] | ok |
| `global.p95_luma` | 233.21 | [223.10, 243.04] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1970 | [0.1772, 0.2156] | ok |
| `global.chroma` | 25.57 | [22.87, 28.07] | ok |
| `global.noise` | 12.09 | [8.74, 14.76] | ok |

</details>

<details><summary><code>rain-third-person</code>: 9/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0795 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.3712 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 139.93 | [132.76, 147.08] | ok |
| `global.median_luma` | 117.78 | [113.88, 126.92] | ok |
| `global.p5_luma` | 62.29 | [57.50, 65.50] | ok |
| `global.p95_luma` | 234.14 | [221.97, 244.17] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2584 | [0.2343, 0.2773] | ok |
| `global.chroma` | 9.30 | [7.53, 10.53] | ok |
| `global.noise` | 4.32 | [4.20, 6.32] | ok |

</details>

<details><summary><code>snowfall</code>: 18/21</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0300 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.1344 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 137.80 | [133.63, 141.87] | ok |
| `global.median_luma` | 148.35 | [143.19, 153.09] | ok |
| `global.p5_luma` | 34.07 | [31.79, 36.59] | ok |
| `global.p95_luma` | 167.71 | [162.18, 172.66] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1441 | [0.1306, 0.1526] | ok |
| `global.chroma` | 2.78 | [1.84, 3.64] | ok |
| `global.noise` | 3.67 | [2.48, 3.56] | **FAIL** |
| `regions.sky.mean_luma` | 152.95 | [148.11, 157.61] | ok |
| `regions.sky.chroma` | 1.95 | <= 8.00 | ok |
| `regions.sky.colour_delta_e` | 0.0484 | [0.0000, 3.00] | ok |
| `regions.snow.mean_luma` | 149.61 | [142.29, 156.03] | ok |
| `regions.snow.chroma` | 0.8047 | <= 12.00 | ok |
| `regions.snow.colour_delta_e` | 0.1596 | [0.0000, 3.00] | ok |
| `regions.porch_floor.mean_luma` | 45.48 | [44.03, 48.03] | ok |
| `regions.porch_floor.chroma` | 14.27 | [12.70, 15.70] | ok |
| `regions.porch_floor.colour_delta_e` | 0.1896 | [0.0000, 5.00] | ok |
| `relations[0] (snow - porch_floor lab_l)` | 43.13 | >= 40.00 | ok |

</details>

<details><summary><code>storm-lightning</code>: 5/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.2159 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.3364 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 141.01 | [133.52, 147.74] | ok |
| `global.median_luma` | 126.01 | [127.47, 140.57] | **FAIL** |
| `global.p5_luma` | 79.54 | [74.16, 82.16] | ok |
| `global.p95_luma` | 211.21 | [188.10, 209.90] | **FAIL** |
| `global.clipped` | 0.0031 | [-0.0067, 0.0133] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1934 | [0.1424, 0.1798] | **FAIL** |
| `global.chroma` | 10.37 | [10.37, 13.37] | **FAIL** |
| `global.noise` | 3.80 | [2.45, 4.40] | ok |

</details>

<details><summary><code>procedural-village</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0076 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0404 | <= 0.2500 | ok |
| `global.mean_luma` | 139.93 | [133.11, 146.81] | ok |
| `global.median_luma` | 132.43 | [125.85, 139.01] | ok |
| `global.p5_luma` | 83.12 | [79.12, 87.12] | ok |
| `global.p95_luma` | 192.51 | [183.91, 201.39] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1095 | [0.0977, 0.1213] | ok |
| `global.chroma` | 30.92 | [27.79, 34.07] | ok |
| `global.noise` | 2.91 | [2.18, 3.61] | ok |

</details>

<details><summary><code>horizon</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0192 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.1065 | <= 0.2500 | ok |
| `global.mean_luma` | 137.50 | [130.77, 144.25] | ok |
| `global.median_luma` | 134.69 | [127.69, 141.65] | ok |
| `global.p5_luma` | 71.44 | [67.44, 75.44] | ok |
| `global.p95_luma` | 222.56 | [212.73, 232.25] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1704 | [0.1535, 0.1867] | ok |
| `global.chroma` | 15.25 | [13.52, 17.00] | ok |
| `global.noise` | 7.52 | [5.13, 9.27] | ok |

</details>

<details><summary><code>terrain-edits</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0028 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0145 | <= 0.2500 | ok |
| `global.mean_luma` | 136.47 | [129.82, 143.12] | ok |
| `global.median_luma` | 139.89 | [133.07, 146.71] | ok |
| `global.p5_luma` | 48.42 | [44.42, 52.42] | ok |
| `global.p95_luma` | 224.58 | [214.14, 234.74] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1920 | [0.1733, 0.2105] | ok |
| `global.chroma` | 30.19 | [27.02, 33.36] | ok |
| `global.noise` | 13.16 | [9.48, 16.84] | ok |

</details>

<details><summary><code>season-spring</code>: 19/22</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0557 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.2102 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 140.45 | [136.34, 144.58] | ok |
| `global.median_luma` | 126.77 | [125.34, 133.06] | ok |
| `global.p5_luma` | 39.05 | [36.87, 41.67] | ok |
| `global.p95_luma` | 230.28 | [223.14, 237.42] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2989 | [0.2843, 0.3171] | ok |
| `global.chroma` | 6.92 | [5.85, 7.65] | ok |
| `global.noise` | 5.35 | [3.48, 5.16] | **FAIL** |
| `regions.sky.mean_luma` | 228.15 | [220.36, 236.72] | ok |
| `regions.sky.chroma` | 1.36 | [-0.1611, 2.84] | ok |
| `regions.sky.colour_delta_e` | 0.0880 | [0.0000, 4.00] | ok |
| `regions.peaks.mean_luma` | 121.57 | [116.28, 128.30] | ok |
| `regions.peaks.chroma` | 2.51 | [1.11, 4.11] | ok |
| `regions.peaks.colour_delta_e` | 0.3600 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 78.99 | [76.53, 81.11] | ok |
| `regions.ground.chroma` | 16.16 | [13.44, 17.70] | ok |
| `regions.ground.colour_delta_e` | 0.6737 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 115.01 | [110.00, 145.00] | ok |
| `relations[0] (peaks / ground mean_luma)` | 1.54 | >= 1.20 | ok |

</details>

<details><summary><code>season-summer</code>: 13/23</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.1823 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.4702 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 131.63 | [128.72, 136.62] | ok |
| `global.median_luma` | 147.21 | [138.18, 147.04] | **FAIL** |
| `global.p5_luma` | 44.37 | [55.04, 59.84] | **FAIL** |
| `global.p95_luma` | 194.74 | [183.66, 195.40] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1915 | [0.1535, 0.1767] | **FAIL** |
| `global.chroma` | 21.69 | [22.26, 24.92] | **FAIL** |
| `global.noise` | 8.19 | [5.23, 7.59] | **FAIL** |
| `regions.sky.mean_luma` | 153.86 | [141.52, 153.90] | ok |
| `regions.sky.chroma` | 29.61 | [27.64, 33.54] | ok |
| `regions.sky.colour_delta_e` | 1.99 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 260.13 | [245.00, 275.00] | ok |
| `regions.peaks.mean_luma` | 163.61 | [154.76, 167.86] | ok |
| `regions.peaks.chroma` | 11.04 | [9.56, 12.56] | ok |
| `regions.peaks.colour_delta_e` | 0.8408 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 69.95 | [80.36, 86.00] | **FAIL** |
| `regions.ground.chroma` | 24.61 | [27.27, 32.47] | **FAIL** |
| `regions.ground.colour_delta_e` | 5.66 | [0.0000, 3.00] | **FAIL** |
| `regions.ground.hue` | 122.08 | [100.00, 135.00] | ok |
| `relations[0] (peaks - ground mean_luma)` | 93.66 | >= 60.00 | ok |

</details>

<details><summary><code>season-autumn</code>: 18/22</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0809 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.2870 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 129.68 | [125.83, 133.49] | ok |
| `global.median_luma` | 147.25 | [141.89, 150.63] | ok |
| `global.p5_luma` | 14.21 | [15.72, 20.52] | **FAIL** |
| `global.p95_luma` | 203.15 | [194.92, 207.04] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0024 | [-0.0051, 0.0069] | ok |
| `global.contrast` | 0.2531 | [0.2293, 0.2577] | ok |
| `global.chroma` | 7.39 | [6.60, 8.40] | ok |
| `global.noise` | 3.14 | [1.85, 3.28] | ok |
| `regions.sky.mean_luma` | 152.28 | [144.97, 155.25] | ok |
| `regions.sky.chroma` | 8.28 | <= 15.00 | ok |
| `regions.sky.colour_delta_e` | 0.7216 | [0.0000, 4.00] | ok |
| `regions.peaks.mean_luma` | 189.88 | [180.43, 195.07] | ok |
| `regions.peaks.chroma` | 6.84 | [5.38, 8.38] | ok |
| `regions.peaks.colour_delta_e` | 0.5583 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 45.02 | [47.13, 51.13] | **FAIL** |
| `regions.ground.chroma` | 7.14 | [6.23, 9.23] | ok |
| `regions.ground.red_minus_green` | 4.05 | >= -3.00 | ok |
| `regions.ground.colour_delta_e` | 1.30 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 93.45 | [75.00, 115.00] | ok |

</details>

<details><summary><code>season-winter</code>: 16/20</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0458 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.1936 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 137.93 | [134.45, 142.71] | ok |
| `global.median_luma` | 140.19 | [136.09, 144.01] | ok |
| `global.p5_luma` | 99.76 | [101.64, 107.32] | **FAIL** |
| `global.p95_luma` | 176.97 | [170.91, 182.61] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1022 | [0.0888, 0.1034] | ok |
| `global.chroma` | 6.83 | [5.62, 7.42] | ok |
| `global.noise` | 4.67 | [2.64, 4.28] | **FAIL** |
| `regions.sky.mean_luma` | 152.78 | [147.94, 157.44] | ok |
| `regions.sky.chroma` | 6.79 | <= 15.00 | ok |
| `regions.sky.colour_delta_e` | 0.0305 | [0.0000, 3.00] | ok |
| `regions.peaks.mean_luma` | 159.92 | [153.32, 166.26] | ok |
| `regions.peaks.chroma` | 7.45 | [5.83, 8.83] | ok |
| `regions.peaks.colour_delta_e` | 0.1151 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 108.49 | [106.00, 116.22] | ok |
| `regions.ground.chroma` | 7.27 | <= 12.00 | ok |
| `regions.ground.colour_delta_e` | 1.20 | [0.0000, 3.00] | ok |

</details>

<details><summary><code>scatter-curves</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0078 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0412 | <= 0.2500 | ok |
| `global.mean_luma` | 136.29 | [129.66, 142.82] | ok |
| `global.median_luma` | 139.22 | [132.23, 145.65] | ok |
| `global.p5_luma` | 93.89 | [89.29, 98.21] | ok |
| `global.p95_luma` | 146.09 | [139.06, 153.16] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0691 | [0.0591, 0.0791] | ok |
| `global.chroma` | 52.07 | [47.02, 57.14] | ok |
| `global.noise` | 5.21 | [3.79, 6.61] | ok |

</details>

<details><summary><code>parallax-courtyard</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0137 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.1068 | <= 0.2500 | ok |
| `global.mean_luma` | 132.75 | [126.03, 139.29] | ok |
| `global.median_luma` | 122.68 | [116.56, 128.82] | ok |
| `global.p5_luma` | 59.68 | [54.88, 62.88] | ok |
| `global.p95_luma` | 225.47 | [214.19, 236.79] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2109 | [0.1903, 0.2325] | ok |
| `global.chroma` | 21.42 | [19.23, 23.51] | ok |
| `global.noise` | 8.99 | [6.80, 11.32] | ok |

</details>

<details><summary><code>parallax-courtyard-off</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0082 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0270 | <= 0.2500 | ok |
| `global.mean_luma` | 133.03 | [126.37, 139.67] | ok |
| `global.median_luma` | 122.97 | [116.82, 129.12] | ok |
| `global.p5_luma` | 60.89 | [56.89, 64.89] | ok |
| `global.p95_luma` | 225.21 | [213.84, 236.44] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2096 | [0.1886, 0.2306] | ok |
| `global.chroma` | 21.62 | [19.46, 23.78] | ok |
| `global.noise` | 8.85 | [6.64, 11.06] | ok |

</details>

<details><summary><code>parallax-closeup</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0175 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.1386 | <= 0.2500 | ok |
| `global.mean_luma` | 132.62 | [125.92, 139.18] | ok |
| `global.median_luma` | 124.03 | [117.85, 130.25] | ok |
| `global.p5_luma` | 56.68 | [52.09, 60.09] | ok |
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
| `reference.flip_mean` | 0.0081 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0251 | <= 0.2500 | ok |
| `global.mean_luma` | 132.90 | [126.26, 139.54] | ok |
| `global.median_luma` | 123.82 | [117.63, 130.01] | ok |
| `global.p5_luma` | 58.79 | [54.79, 62.79] | ok |
| `global.p95_luma` | 229.28 | [217.78, 240.78] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2108 | [0.1897, 0.2319] | ok |
| `global.chroma` | 22.11 | [19.89, 24.31] | ok |
| `global.noise` | 7.76 | [5.82, 9.70] | ok |

</details>

<details><summary><code>vista</code>: 23/23</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0056 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0191 | <= 0.1200 | ok |
| `global.mean_luma` | 140.76 | [136.61, 144.91] | ok |
| `global.median_luma` | 128.45 | [124.44, 132.48] | ok |
| `global.p5_luma` | 80.40 | [77.96, 82.80] | ok |
| `global.p95_luma` | 224.70 | [218.78, 230.62] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1766 | [0.1686, 0.1846] | ok |
| `global.chroma` | 14.29 | [13.25, 15.33] | ok |
| `global.noise` | 5.67 | [4.64, 6.70] | ok |
| `regions.sky.mean_luma` | 128.40 | [123.10, 133.70] | ok |
| `regions.sky.chroma` | 25.24 | [22.43, 28.05] | ok |
| `regions.sky.colour_delta_e` | 0.0035 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 274.92 | [255.00, 285.00] | ok |
| `regions.far_range.mean_luma` | 147.96 | [141.57, 154.33] | ok |
| `regions.far_range.chroma` | 8.43 | [6.93, 9.93] | ok |
| `regions.far_range.colour_delta_e` | 0.0056 | [0.0000, 4.00] | ok |
| `regions.near_slopes.mean_luma` | 111.39 | [106.53, 116.25] | ok |
| `regions.near_slopes.chroma` | 22.52 | [20.69, 24.35] | ok |
| `regions.near_slopes.colour_delta_e` | 0.0016 | [0.0000, 3.00] | ok |
| `regions.near_slopes.hue` | 102.70 | [90.00, 120.00] | ok |
| `relations[0] (far_range - near_slopes lab_b)` | -25.51 | <= -15.00 | ok |

</details>

<details><summary><code>vista-valley</code>: 29/29</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0046 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0157 | <= 0.1200 | ok |
| `global.mean_luma` | 144.79 | [140.58, 149.00] | ok |
| `global.median_luma` | 129.79 | [125.70, 133.88] | ok |
| `global.p5_luma` | 88.32 | [85.77, 90.87] | ok |
| `global.p95_luma` | 228.63 | [222.57, 234.69] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1664 | [0.1593, 0.1735] | ok |
| `global.chroma` | 22.17 | [20.59, 23.75] | ok |
| `global.noise` | 3.15 | [2.56, 3.74] | ok |
| `regions.sky.mean_luma` | 93.57 | [88.75, 98.37] | ok |
| `regions.sky.chroma` | 32.63 | [29.39, 35.87] | ok |
| `regions.sky.colour_delta_e` | 0.0021 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 275.41 | [255.00, 285.00] | ok |
| `regions.far_range.mean_luma` | 100.01 | [95.92, 104.10] | ok |
| `regions.far_range.chroma` | 11.02 | [8.93, 13.11] | ok |
| `regions.far_range.colour_delta_e` | 0.0058 | [0.0000, 4.00] | ok |
| `regions.far_range.hue` | 278.61 | [255.00, 290.00] | ok |
| `regions.valley_floor.mean_luma` | 123.27 | [117.88, 128.66] | ok |
| `regions.valley_floor.chroma` | 38.68 | [34.72, 42.64] | ok |
| `regions.valley_floor.colour_delta_e` | 0.0032 | [0.0000, 3.00] | ok |
| `regions.valley_floor.hue` | 97.81 | [85.00, 110.00] | ok |
| `regions.near_cloud.mean_luma` | 201.34 | [195.60, 207.08] | ok |
| `regions.near_cloud.chroma` | 3.81 | [2.21, 5.41] | ok |
| `regions.near_cloud.colour_delta_e` | 0.0037 | [0.0000, 4.00] | ok |
| `regions.cloud_specks.speckle` | 0.0000 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.0159 | <= 0.0500 | ok |
| `relations[0] (far_range - valley_floor lab_b)` | -48.14 | <= -30.00 | ok |

</details>

