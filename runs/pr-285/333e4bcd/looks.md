### Look targets

Each capture against `tests/looks/<scene>.json` (`scripts/look_targets.py`; bless: docs/DEVELOPMENT.md, "Look targets").

| Scene | Look | Checks | FLIP mean | Failed |
|---|---|---|---|---|
| `showcase-editor` | pass | 11/11 | 0.0021 | - |
| `editor-inspector` | pass | 11/11 | 0.0021 | - |
| `showcase` | pass | 11/11 | 0.0000 | - |
| `terrain` | pass | 11/11 | 0.0000 | - |
| `physics` | pass | 11/11 | 0.0000 | - |
| `cinematic` | pass | 27/27 | 0.0042 | - |
| `sunrise` | pass | 11/11 | 0.0000 | - |
| `noon` | pass | 11/11 | 0.0000 | - |
| `sunset` | pass | 11/11 | 0.0000 | - |
| `twilight` | pass | 15/15 | 0.0000 | - |
| `night` | pass | 12/12 | 0.0000 | - |
| `editor-time-of-day` | pass | 11/11 | 0.0021 | - |
| `showcase-hdri` | pass | 11/11 | 0.0000 | - |
| `mountain-forest` | pass | 12/12 | 0.0000 | - |
| `clouds-clear` | pass | 24/24 | 0.0000 | - |
| `clouds-cumulus` | pass | 24/24 | 0.0000 | - |
| `clouds-overcast` | pass | 23/23 | 0.0000 | - |
| `clouds-sunset` | pass | 24/24 | 0.0000 | - |
| `clouds-inside-layer` | pass | 19/19 | 0.0000 | - |
| `foggy-valley` | pass | 11/11 | 0.0027 | - |
| `vista-haze-noon` | pass | 26/26 | 0.0000 | - |
| `vista-haze-sunset` | pass | 30/30 | 0.0000 | - |
| `ocean-afternoon` | pass | 11/11 | 0.0000 | - |
| `ocean-coast` | pass | 11/11 | 0.0000 | - |
| `ocean-sunset` | pass | 11/11 | 0.0000 | - |
| `terrain-materials` | pass | 13/13 | 0.0000 | - |
| `terrain-forest` | pass | 11/11 | 0.0028 | - |
| `gi-room` | no target | 0/0 | - | - |
| `gi-room-off` | no target | 0/0 | - | - |
| `rain-third-person` | pass | 11/11 | 0.0000 | - |
| `snowfall` | pass | 22/22 | 0.0019 | - |
| `storm-lightning` | pass | 11/11 | 0.0000 | - |
| `procedural-village` | pass | 11/11 | 0.0000 | - |
| `horizon` | pass | 11/11 | 0.0000 | - |
| `terrain-edits` | pass | 11/11 | 0.0000 | - |
| `season-spring` | pass | 22/22 | 0.0000 | - |
| `season-summer` | pass | 23/23 | 0.0108 | - |
| `season-autumn` | pass | 23/23 | 0.0000 | - |
| `season-winter` | pass | 21/21 | 0.0050 | - |
| `follow-wall` | no target | 0/0 | - | - |
| `scatter-curves` | pass | 11/11 | 0.0020 | - |
| `morph-birds` | no target | 0/0 | - | - |
| `vista` | pass | 23/23 | 0.0000 | - |
| `vista-valley` | pass | 29/29 | 0.0000 | - |

<details><summary><code>showcase-editor</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0021 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0014 | <= 0.2500 | ok |
| `global.mean_luma` | 67.44 | [64.04, 70.78] | ok |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 152.99 | [145.34, 160.64] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2133 | [0.1919, 0.2345] | ok |
| `global.chroma` | 4.81 | [3.30, 6.30] | ok |
| `global.noise` | 8.99 | [6.72, 11.20] | ok |

</details>

<details><summary><code>editor-inspector</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0021 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0016 | <= 0.2500 | ok |
| `global.mean_luma` | 70.48 | [66.93, 73.97] | ok |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 152.99 | [145.34, 160.64] | ok |
| `global.clipped` | 0.0022 | [-0.0078, 0.0122] | ok |
| `global.crushed` | 0.0020 | [-0.0080, 0.0120] | ok |
| `global.contrast` | 0.2162 | [0.1946, 0.2378] | ok |
| `global.chroma` | 5.52 | [4.02, 7.02] | ok |
| `global.noise` | 11.02 | [8.24, 13.74] | ok |

</details>

<details><summary><code>showcase</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 138.08 | [131.18, 144.98] | ok |
| `global.median_luma` | 137.01 | [130.16, 143.86] | ok |
| `global.p5_luma` | 111.91 | [106.31, 117.51] | ok |
| `global.p95_luma` | 153.21 | [145.55, 160.87] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0688 | [0.0588, 0.0788] | ok |
| `global.chroma` | 8.12 | [6.62, 9.62] | ok |
| `global.noise` | 2.03 | [1.52, 2.54] | ok |

</details>

<details><summary><code>terrain</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 136.23 | [129.42, 143.04] | ok |
| `global.median_luma` | 154.80 | [147.06, 162.54] | ok |
| `global.p5_luma` | 79.84 | [75.84, 83.84] | ok |
| `global.p95_luma` | 156.01 | [148.21, 163.81] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1149 | [0.1034, 0.1264] | ok |
| `global.chroma` | 13.86 | [12.36, 15.36] | ok |
| `global.noise` | 3.49 | [2.62, 4.37] | ok |

</details>

<details><summary><code>physics</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 134.45 | [127.73, 141.17] | ok |
| `global.median_luma` | 140.79 | [133.75, 147.83] | ok |
| `global.p5_luma` | 91.20 | [86.64, 95.76] | ok |
| `global.p95_luma` | 149.21 | [141.75, 156.67] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0722 | [0.0622, 0.0822] | ok |
| `global.chroma` | 10.76 | [9.26, 12.26] | ok |
| `global.noise` | 1.46 | [0.9575, 1.96] | ok |

</details>

<details><summary><code>cinematic</code>: 27/27</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0042 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0190 | <= 0.1200 | ok |
| `global.mean_luma` | 115.86 | [112.40, 119.34] | ok |
| `global.median_luma` | 87.64 | [85.01, 90.27] | ok |
| `global.p5_luma` | 21.58 | [19.17, 23.97] | ok |
| `global.p95_luma` | 245.65 | [238.26, 253.02] | ok |
| `global.clipped` | 0.0225 | [0.0165, 0.0285] | ok |
| `global.crushed` | 0.0036 | [-0.0024, 0.0096] | ok |
| `global.contrast` | 0.2976 | [0.2797, 0.3155] | ok |
| `global.chroma` | 13.56 | [12.66, 14.46] | ok |
| `global.noise` | 13.29 | [11.29, 15.27] | ok |
| `regions.sun.mean_luma` | 203.59 | [195.55, 211.85] | ok |
| `regions.sun.chroma` | 7.91 | [6.40, 9.40] | ok |
| `regions.sun.colour_delta_e` | 0.0261 | [0.0000, 3.00] | ok |
| `regions.sky.mean_luma` | 123.92 | [118.96, 128.88] | ok |
| `regions.sky.chroma` | 8.53 | [7.03, 10.03] | ok |
| `regions.sky.colour_delta_e` | 0.0077 | [0.0000, 4.00] | ok |
| `regions.treeline.mean_luma` | 188.76 | [181.20, 196.30] | ok |
| `regions.treeline.chroma` | 5.60 | [4.10, 7.10] | ok |
| `regions.treeline.colour_delta_e` | 0.0034 | [0.0000, 4.00] | ok |
| `regions.foreground.mean_luma` | 50.20 | [48.19, 52.21] | ok |
| `regions.foreground.chroma` | 18.69 | [16.82, 20.56] | ok |
| `regions.foreground.colour_delta_e` | 0.0024 | [0.0000, 3.00] | ok |
| `regions.foreground.hue` | 118.60 | [100.00, 140.00] | ok |
| `relations[0] (sun - foreground mean_luma)` | 153.39 | >= 100.00 | ok |
| `relations[1] (treeline - foreground mean_luma)` | 138.56 | >= 80.00 | ok |
| `relations[2] (sun - sky lab_b)` | 7.62 | >= 4.00 | ok |

</details>

<details><summary><code>sunrise</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 121.17 | [115.11, 127.23] | ok |
| `global.median_luma` | 116.63 | [110.80, 122.46] | ok |
| `global.p5_luma` | 97.18 | [92.32, 102.04] | ok |
| `global.p95_luma` | 194.03 | [184.33, 203.73] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1106 | [0.0995, 0.1217] | ok |
| `global.chroma` | 13.02 | [11.52, 14.52] | ok |
| `global.noise` | 1.82 | [1.32, 2.32] | ok |

</details>

<details><summary><code>noon</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 138.13 | [131.22, 145.04] | ok |
| `global.median_luma` | 138.01 | [131.11, 144.91] | ok |
| `global.p5_luma` | 112.91 | [107.26, 118.56] | ok |
| `global.p95_luma` | 151.21 | [143.65, 158.77] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0660 | [0.0560, 0.0760] | ok |
| `global.chroma` | 7.94 | [6.44, 9.44] | ok |
| `global.noise` | 1.98 | [1.48, 2.48] | ok |

</details>

<details><summary><code>sunset</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 124.34 | [118.12, 130.56] | ok |
| `global.median_luma` | 110.28 | [104.77, 115.79] | ok |
| `global.p5_luma` | 94.97 | [90.22, 99.72] | ok |
| `global.p95_luma` | 231.16 | [219.56, 242.76] | ok |
| `global.clipped` | 0.0001 | [-0.0099, 0.0101] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1596 | [0.1436, 0.1756] | ok |
| `global.chroma` | 17.09 | [15.38, 18.80] | ok |
| `global.noise` | 1.84 | [1.34, 2.34] | ok |

</details>

<details><summary><code>twilight</code>: 15/15</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 67.85 | [64.46, 71.24] | ok |
| `global.median_luma` | 55.94 | [53.14, 58.74] | ok |
| `global.p5_luma` | 40.64 | [36.64, 44.64] | ok |
| `global.p95_luma` | 140.75 | [133.71, 147.79] | ok |
| `global.clipped` | 0.0064 | [-0.0036, 0.0164] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1416 | [0.1274, 0.1558] | ok |
| `global.chroma` | 29.72 | [26.75, 32.69] | ok |
| `global.noise` | 1.83 | [1.33, 2.33] | ok |
| `regions.ground.mean_luma` | 59.68 | <= 120.00 | ok |
| `regions.lamp.glow_peak` | 254.86 | >= 245.00 | ok |
| `regions.lamp.glow_halo` | 1.26 | >= 1.10 | ok |
| `regions.lamp.glare` | 0.1755 | <= 0.4000 | ok |

</details>

<details><summary><code>night</code>: 12/12</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 24.78 | [23.28, 26.28] | ok |
| `global.median_luma` | 4.93 | [3.43, 6.43] | ok |
| `global.p5_luma` | 0.9278 | [-3.07, 4.93] | ok |
| `global.p95_luma` | 61.00 | [57.00, 65.00] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.4631 | [0.3471, 0.5791] | ok |
| `global.contrast` | 0.1063 | [0.0957, 0.1169] | ok |
| `global.chroma` | 0.3217 | [-1.18, 1.82] | ok |
| `global.noise` | 1.70 | [1.20, 2.20] | ok |
| `regions.ground.mean_luma` | 2.42 | >= 2.00 | ok |

</details>

<details><summary><code>editor-time-of-day</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0021 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0016 | <= 0.2500 | ok |
| `global.mean_luma` | 64.11 | [60.88, 67.28] | ok |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 173.35 | [164.67, 182.01] | ok |
| `global.clipped` | 0.0001 | [-0.0099, 0.0101] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2054 | [0.1849, 0.2259] | ok |
| `global.chroma` | 8.57 | [7.06, 10.06] | ok |
| `global.noise` | 10.53 | [7.87, 13.13] | ok |

</details>

<details><summary><code>showcase-hdri</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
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

<details><summary><code>mountain-forest</code>: 12/12</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 129.14 | [125.90, 135.60] | ok |
| `global.median_luma` | 153.54 | [145.86, 161.22] | ok |
| `global.p5_luma` | 20.07 | [16.07, 24.07] | ok |
| `global.p95_luma` | 212.39 | [201.79, 222.99] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0002 | [-0.0098, 0.0102] | ok |
| `global.contrast` | 0.2603 | [0.2343, 0.2863] | ok |
| `global.chroma` | 20.62 | [18.56, 22.68] | ok |
| `global.noise` | 11.08 | [8.31, 13.85] | ok |
| `regions.snowcaps.near_white` | 0.3145 | [0.2145, 0.4145] | ok |

</details>

<details><summary><code>clouds-clear</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 137.82 | [133.69, 141.95] | ok |
| `global.median_luma` | 141.37 | [137.13, 145.61] | ok |
| `global.p5_luma` | 84.68 | [82.14, 87.22] | ok |
| `global.p95_luma` | 191.07 | [185.34, 196.80] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1354 | [0.1273, 0.1435] | ok |
| `global.chroma` | 28.49 | [26.78, 30.20] | ok |
| `global.noise` | 2.77 | [2.35, 3.18] | ok |
| `regions.zenith.mean_luma` | 103.14 | [99.01, 107.27] | ok |
| `regions.zenith.chroma` | 34.30 | [30.87, 37.73] | ok |
| `regions.zenith.colour_delta_e` | 0.0008 | [0.0000, 3.00] | ok |
| `regions.zenith.hue` | 273.94 | [260.00, 290.00] | ok |
| `regions.horizon.mean_luma` | 184.61 | [177.23, 191.99] | ok |
| `regions.horizon.chroma` | 17.49 | [15.74, 19.24] | ok |
| `regions.horizon.colour_delta_e` | 0.0057 | [0.0000, 3.00] | ok |
| `regions.horizon.hue` | 244.41 | [230.00, 260.00] | ok |
| `regions.ground.mean_luma` | 160.14 | [153.73, 166.55] | ok |
| `regions.ground.chroma` | 38.81 | [34.93, 42.69] | ok |
| `regions.ground.colour_delta_e` | 0.0021 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 105.20 | [95.00, 115.00] | ok |
| `relations[0] (horizon - zenith mean_luma)` | 81.47 | >= 50.00 | ok |

</details>

<details><summary><code>clouds-cumulus</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 137.98 | [133.84, 142.12] | ok |
| `global.median_luma` | 141.47 | [137.23, 145.71] | ok |
| `global.p5_luma` | 85.40 | [82.84, 87.96] | ok |
| `global.p95_luma` | 189.88 | [184.19, 195.57] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1363 | [0.1281, 0.1445] | ok |
| `global.chroma` | 28.00 | [26.32, 29.68] | ok |
| `global.noise` | 2.83 | [2.41, 3.26] | ok |
| `regions.zenith.mean_luma` | 103.40 | [99.26, 107.54] | ok |
| `regions.zenith.chroma` | 34.32 | [30.89, 37.75] | ok |
| `regions.zenith.colour_delta_e` | 0.0033 | [0.0000, 3.00] | ok |
| `regions.zenith.hue` | 273.87 | [260.00, 290.00] | ok |
| `regions.clouds.mean_luma` | 147.88 | [141.96, 153.80] | ok |
| `regions.clouds.chroma` | 20.77 | [18.69, 22.85] | ok |
| `regions.clouds.colour_delta_e` | 0.0048 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 162.25 | [155.76, 168.74] | ok |
| `regions.ground.chroma` | 39.97 | [35.97, 43.97] | ok |
| `regions.ground.colour_delta_e` | 0.0035 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 104.71 | [95.00, 115.00] | ok |
| `relations[0] (clouds - zenith mean_luma)` | 44.48 | >= 25.00 | ok |
| `relations[1] (zenith - clouds chroma)` | 13.55 | >= 8.00 | ok |

</details>

<details><summary><code>clouds-overcast</code>: 23/23</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 139.08 | [134.91, 143.25] | ok |
| `global.median_luma` | 127.57 | [123.74, 131.40] | ok |
| `global.p5_luma` | 74.14 | [71.74, 76.54] | ok |
| `global.p95_luma` | 224.00 | [217.28, 230.72] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1903 | [0.1789, 0.2017] | ok |
| `global.chroma` | 16.12 | [15.15, 17.09] | ok |
| `global.noise` | 2.67 | [2.27, 3.07] | ok |
| `regions.clouds.mean_luma` | 207.98 | [199.66, 216.30] | ok |
| `regions.clouds.chroma` | 5.45 | [3.95, 6.95] | ok |
| `regions.clouds.colour_delta_e` | 0.0030 | [0.0000, 4.00] | ok |
| `regions.gap.mean_luma` | 100.62 | [96.60, 104.64] | ok |
| `regions.gap.chroma` | 35.68 | [32.11, 39.25] | ok |
| `regions.gap.colour_delta_e` | 0.0017 | [0.0000, 3.00] | ok |
| `regions.gap.hue` | 275.17 | [260.00, 290.00] | ok |
| `regions.ground.mean_luma` | 86.60 | [83.14, 90.06] | ok |
| `regions.ground.chroma` | 18.83 | [16.95, 20.71] | ok |
| `regions.ground.colour_delta_e` | 0.0040 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 116.19 | [100.00, 130.00] | ok |
| `relations[0] (clouds - gap lab_l)` | 39.28 | >= 25.00 | ok |

</details>

<details><summary><code>clouds-sunset</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 117.58 | [114.05, 121.11] | ok |
| `global.median_luma` | 132.49 | [128.52, 136.46] | ok |
| `global.p5_luma` | 37.77 | [35.37, 40.17] | ok |
| `global.p95_luma` | 201.92 | [195.86, 207.98] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2330 | [0.2190, 0.2470] | ok |
| `global.chroma` | 12.84 | [11.94, 13.74] | ok |
| `global.noise` | 2.06 | [1.75, 2.37] | ok |
| `regions.sky.mean_luma` | 138.03 | [132.51, 143.55] | ok |
| `regions.sky.chroma` | 19.99 | [17.99, 21.99] | ok |
| `regions.sky.colour_delta_e` | 0.0050 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 274.96 | [260.00, 290.00] | ok |
| `regions.lit_clouds.mean_luma` | 177.07 | [169.99, 184.15] | ok |
| `regions.lit_clouds.chroma` | 16.58 | [14.92, 18.24] | ok |
| `regions.lit_clouds.colour_delta_e` | 0.0052 | [0.0000, 4.00] | ok |
| `regions.lit_clouds.hue` | 39.52 | [20.00, 60.00] | ok |
| `regions.ground.mean_luma` | 46.84 | [44.84, 48.84] | ok |
| `regions.ground.chroma` | 11.03 | [9.53, 12.53] | ok |
| `regions.ground.colour_delta_e` | 0.0055 | [0.0000, 3.00] | ok |
| `relations[0] (lit_clouds - sky lab_b)` | 25.09 | >= 15.00 | ok |
| `relations[1] (sky - ground mean_luma)` | 91.19 | >= 60.00 | ok |

</details>

<details><summary><code>clouds-inside-layer</code>: 19/19</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 139.19 | [135.01, 143.37] | ok |
| `global.median_luma` | 147.21 | [142.79, 151.63] | ok |
| `global.p5_luma` | 90.05 | [87.35, 92.75] | ok |
| `global.p95_luma` | 172.49 | [167.32, 177.66] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.0995 | [0.0935, 0.1055] | ok |
| `global.chroma` | 8.84 | [7.94, 9.74] | ok |
| `global.noise` | 0.2191 | [-0.0809, 0.5191] | ok |
| `regions.above.mean_luma` | 112.79 | [108.28, 117.30] | ok |
| `regions.above.chroma` | 16.92 | [15.23, 18.61] | ok |
| `regions.above.colour_delta_e` | 0.0023 | [0.0000, 3.00] | ok |
| `regions.above.hue` | 276.46 | [260.00, 290.00] | ok |
| `regions.deck.mean_luma` | 153.74 | [147.59, 159.89] | ok |
| `regions.deck.colour_delta_e` | 0.0034 | [0.0000, 3.00] | ok |
| `relations[0] (above - deck chroma)` | 15.78 | >= 10.00 | ok |
| `relations[1] (deck - above mean_luma)` | 40.95 | >= 20.00 | ok |

</details>

<details><summary><code>foggy-valley</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0027 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0114 | <= 0.2500 | ok |
| `global.mean_luma` | 135.17 | [128.41, 141.93] | ok |
| `global.median_luma` | 144.45 | [137.23, 151.67] | ok |
| `global.p5_luma` | 37.78 | [33.78, 41.78] | ok |
| `global.p95_luma` | 222.40 | [211.30, 233.50] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2353 | [0.2118, 0.2588] | ok |
| `global.chroma` | 7.29 | [5.79, 8.79] | ok |
| `global.noise` | 1.36 | [0.8617, 1.86] | ok |

</details>

<details><summary><code>vista-haze-noon</code>: 26/26</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 137.14 | [133.02, 141.26] | ok |
| `global.median_luma` | 134.09 | [130.07, 138.11] | ok |
| `global.p5_luma` | 97.26 | [94.34, 100.18] | ok |
| `global.p95_luma` | 179.12 | [173.74, 184.50] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.0898 | [0.0838, 0.0958] | ok |
| `global.chroma` | 14.41 | [13.51, 15.31] | ok |
| `global.noise` | 1.23 | [0.9293, 1.53] | ok |
| `global.horizon_step` | 19.13 | <= 40.00 | ok |
| `regions.sky.mean_luma` | 113.47 | [108.93, 118.01] | ok |
| `regions.sky.chroma` | 21.99 | [19.79, 24.19] | ok |
| `regions.sky.colour_delta_e` | 0.0058 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 274.12 | [260.00, 290.00] | ok |
| `regions.far_haze.mean_luma` | 163.92 | [157.36, 170.48] | ok |
| `regions.far_haze.chroma` | 14.95 | [13.45, 16.45] | ok |
| `regions.far_haze.colour_delta_e` | 0.0058 | [0.0000, 3.00] | ok |
| `regions.far_haze.hue` | 258.95 | [245.00, 275.00] | ok |
| `regions.near_ground.mean_luma` | 125.01 | [120.01, 130.01] | ok |
| `regions.near_ground.chroma` | 13.98 | [12.48, 15.48] | ok |
| `regions.near_ground.colour_delta_e` | 0.0050 | [0.0000, 4.00] | ok |
| `regions.near_ground.hue` | 128.77 | [110.00, 145.00] | ok |
| `relations[0] (far_haze - near_ground lab_b)` | -24.64 | <= -15.00 | ok |
| `relations[1] (far_haze - near_ground mean_luma)` | 38.91 | >= 20.00 | ok |

</details>

<details><summary><code>vista-haze-sunset</code>: 30/30</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 117.25 | [113.73, 120.77] | ok |
| `global.median_luma` | 104.66 | [101.52, 107.80] | ok |
| `global.p5_luma` | 60.20 | [57.80, 62.60] | ok |
| `global.p95_luma` | 200.02 | [194.02, 206.02] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1757 | [0.1651, 0.1863] | ok |
| `global.chroma` | 14.21 | [13.31, 15.11] | ok |
| `global.noise` | 1.71 | [1.41, 2.01] | ok |
| `global.horizon_step` | 29.35 | <= 40.00 | ok |
| `regions.sky_sun.mean_luma` | 181.16 | [173.91, 188.41] | ok |
| `regions.sky_sun.chroma` | 18.86 | [16.97, 20.75] | ok |
| `regions.sky_sun.colour_delta_e` | 0.0044 | [0.0000, 4.00] | ok |
| `regions.sky_sun.hue` | 76.69 | [60.00, 95.00] | ok |
| `regions.far_haze.mean_luma` | 134.86 | [129.47, 140.25] | ok |
| `regions.far_haze.chroma` | 12.47 | [10.97, 13.97] | ok |
| `regions.far_haze.colour_delta_e` | 0.0031 | [0.0000, 4.00] | ok |
| `regions.far_haze.hue` | 65.20 | [45.00, 85.00] | ok |
| `regions.near_ground.mean_luma` | 71.69 | [68.82, 74.56] | ok |
| `regions.near_ground.chroma` | 14.97 | [13.47, 16.47] | ok |
| `regions.near_ground.colour_delta_e` | 0.0032 | [0.0000, 3.00] | ok |
| `regions.near_ground.hue` | 73.57 | [55.00, 95.00] | ok |
| `regions.near_clouds.mean_luma` | 129.73 | [124.54, 134.92] | ok |
| `regions.near_clouds.chroma` | 16.20 | [14.58, 17.82] | ok |
| `regions.near_clouds.colour_delta_e` | 0.0053 | [0.0000, 4.00] | ok |
| `regions.cloud_specks.speckle` | 0.0168 | <= 0.0194 | ok |
| `regions.cloud_specks.flip_p99` | 0.0000 | <= 0.0500 | ok |
| `relations[0] (sky_sun - near_ground mean_luma)` | 109.46 | >= 70.00 | ok |

</details>

<details><summary><code>ocean-afternoon</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 134.64 | [127.91, 141.37] | ok |
| `global.median_luma` | 144.70 | [137.46, 151.94] | ok |
| `global.p5_luma` | 38.56 | [34.56, 42.56] | ok |
| `global.p95_luma` | 221.65 | [210.55, 232.75] | ok |
| `global.clipped` | 0.0007 | [-0.0093, 0.0107] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2263 | [0.2037, 0.2489] | ok |
| `global.chroma` | 13.96 | [12.46, 15.46] | ok |
| `global.noise` | 6.76 | [5.07, 8.45] | ok |

</details>

<details><summary><code>ocean-coast</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 145.46 | [138.19, 152.73] | ok |
| `global.median_luma` | 125.00 | [118.75, 131.25] | ok |
| `global.p5_luma` | 88.53 | [84.10, 92.96] | ok |
| `global.p95_luma` | 241.09 | [228.99, 253.19] | ok |
| `global.clipped` | 0.0138 | [0.0038, 0.0238] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1973 | [0.1776, 0.2170] | ok |
| `global.chroma` | 17.34 | [15.61, 19.07] | ok |
| `global.noise` | 6.43 | [4.82, 8.04] | ok |

</details>

<details><summary><code>ocean-sunset</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 126.49 | [120.17, 132.81] | ok |
| `global.median_luma` | 127.57 | [121.19, 133.95] | ok |
| `global.p5_luma` | 32.47 | [28.47, 36.47] | ok |
| `global.p95_luma` | 228.23 | [216.83, 239.63] | ok |
| `global.clipped` | 0.0138 | [0.0038, 0.0238] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2439 | [0.2195, 0.2683] | ok |
| `global.chroma` | 9.88 | [8.38, 11.38] | ok |
| `global.noise` | 5.43 | [4.07, 6.79] | ok |

</details>

<details><summary><code>terrain-materials</code>: 13/13</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 136.46 | [129.64, 143.28] | ok |
| `global.median_luma` | 138.48 | [131.56, 145.40] | ok |
| `global.p5_luma` | 51.10 | [47.10, 55.10] | ok |
| `global.p95_luma` | 213.87 | [203.17, 224.57] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1985 | [0.1786, 0.2184] | ok |
| `global.chroma` | 22.38 | [20.14, 24.62] | ok |
| `global.noise` | 5.35 | [4.01, 6.69] | ok |
| `regions.cloud_specks.speckle` | 0.0152 | <= 0.0175 | ok |
| `regions.cloud_specks.flip_p99` | 0.0000 | <= 0.0500 | ok |

</details>

<details><summary><code>terrain-forest</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0028 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0123 | <= 0.2500 | ok |
| `global.mean_luma` | 138.39 | [131.47, 145.31] | ok |
| `global.median_luma` | 157.32 | [149.43, 165.17] | ok |
| `global.p5_luma` | 40.34 | [36.34, 44.34] | ok |
| `global.p95_luma` | 199.44 | [189.47, 209.41] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1916 | [0.1724, 0.2108] | ok |
| `global.chroma` | 26.01 | [23.41, 28.61] | ok |
| `global.noise` | 12.05 | [9.04, 15.06] | ok |

</details>

<details><summary><code>rain-third-person</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 142.81 | [135.65, 149.97] | ok |
| `global.median_luma` | 129.37 | [122.85, 135.89] | ok |
| `global.p5_luma` | 65.33 | [61.33, 69.33] | ok |
| `global.p95_luma` | 221.58 | [210.48, 232.68] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2177 | [0.1962, 0.2392] | ok |
| `global.chroma` | 9.98 | [8.48, 11.48] | ok |
| `global.noise` | 4.27 | [3.21, 5.33] | ok |

</details>

<details><summary><code>snowfall</code>: 22/22</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0019 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0129 | <= 0.1200 | ok |
| `global.mean_luma` | 137.40 | [133.28, 141.52] | ok |
| `global.median_luma` | 164.94 | [159.99, 169.89] | ok |
| `global.p5_luma` | 21.08 | [18.60, 23.40] | ok |
| `global.p95_luma` | 174.86 | [169.62, 180.10] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1836 | [0.1726, 0.1946] | ok |
| `global.chroma` | 5.85 | [4.95, 6.75] | ok |
| `global.noise` | 3.60 | [3.06, 4.15] | ok |
| `regions.sky.mean_luma` | 118.77 | [114.02, 123.52] | ok |
| `regions.sky.chroma` | 13.18 | [11.68, 14.68] | ok |
| `regions.sky.colour_delta_e` | 0.0049 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 273.35 | [255.00, 290.00] | ok |
| `regions.snow.mean_luma` | 171.70 | [164.83, 178.57] | ok |
| `regions.snow.chroma` | 2.84 | <= 12.00 | ok |
| `regions.snow.colour_delta_e` | 0.0079 | [0.0000, 3.00] | ok |
| `regions.porch_floor.mean_luma` | 34.37 | [32.37, 36.37] | ok |
| `regions.porch_floor.chroma` | 7.62 | [6.12, 9.12] | ok |
| `regions.porch_floor.colour_delta_e` | 0.0050 | [0.0000, 5.00] | ok |
| `relations[0] (snow - porch_floor lab_l)` | 57.05 | >= 40.00 | ok |

</details>

<details><summary><code>storm-lightning</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 141.63 | [134.52, 148.74] | ok |
| `global.median_luma` | 133.74 | [127.19, 140.29] | ok |
| `global.p5_luma` | 68.24 | [64.24, 72.24] | ok |
| `global.p95_luma` | 216.51 | [205.61, 227.41] | ok |
| `global.clipped` | 0.0032 | [-0.0068, 0.0132] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1896 | [0.1709, 0.2083] | ok |
| `global.chroma` | 11.21 | [9.71, 12.71] | ok |
| `global.noise` | 3.77 | [2.80, 4.75] | ok |

</details>

<details><summary><code>procedural-village</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 137.05 | [130.20, 143.90] | ok |
| `global.median_luma` | 131.50 | [124.92, 138.08] | ok |
| `global.p5_luma` | 65.71 | [61.71, 69.71] | ok |
| `global.p95_luma` | 174.78 | [166.04, 183.52] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1178 | [0.1060, 0.1296] | ok |
| `global.chroma` | 31.45 | [28.31, 34.59] | ok |
| `global.noise` | 2.86 | [2.14, 3.57] | ok |

</details>

<details><summary><code>horizon</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 134.71 | [127.97, 141.45] | ok |
| `global.median_luma` | 139.60 | [132.62, 146.58] | ok |
| `global.p5_luma` | 54.97 | [50.97, 58.97] | ok |
| `global.p95_luma` | 195.26 | [185.50, 205.02] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1665 | [0.1499, 0.1831] | ok |
| `global.chroma` | 17.42 | [15.68, 19.16] | ok |
| `global.noise` | 8.27 | [6.20, 10.34] | ok |

</details>

<details><summary><code>terrain-edits</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 132.96 | [126.31, 139.61] | ok |
| `global.median_luma` | 136.46 | [129.64, 143.28] | ok |
| `global.p5_luma` | 38.83 | [34.83, 42.83] | ok |
| `global.p95_luma` | 206.95 | [196.65, 217.25] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1863 | [0.1677, 0.2049] | ok |
| `global.chroma` | 31.71 | [28.54, 34.88] | ok |
| `global.noise` | 14.70 | [11.02, 18.38] | ok |

</details>

<details><summary><code>season-spring</code>: 22/22</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 139.52 | [135.40, 143.64] | ok |
| `global.median_luma` | 147.60 | [143.74, 151.46] | ok |
| `global.p5_luma` | 43.01 | [40.61, 45.41] | ok |
| `global.p95_luma` | 235.94 | [228.80, 243.08] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2614 | [0.2450, 0.2778] | ok |
| `global.chroma` | 12.86 | [11.96, 13.76] | ok |
| `global.noise` | 4.88 | [4.04, 5.72] | ok |
| `regions.sky.mean_luma` | 199.47 | [191.29, 207.65] | ok |
| `regions.sky.chroma` | 14.31 | [12.81, 15.81] | ok |
| `regions.sky.colour_delta_e` | 0.0060 | [0.0000, 4.00] | ok |
| `regions.peaks.mean_luma` | 143.67 | [137.66, 149.68] | ok |
| `regions.peaks.chroma` | 11.47 | [9.97, 12.97] | ok |
| `regions.peaks.colour_delta_e` | 0.0021 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 82.46 | [80.17, 84.75] | ok |
| `regions.ground.chroma` | 16.09 | [13.96, 18.22] | ok |
| `regions.ground.colour_delta_e` | 0.0039 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 137.69 | [110.00, 145.00] | ok |
| `relations[0] (peaks - ground mean_luma)` | 61.21 | >= 60.00 | ok |

</details>

<details><summary><code>season-summer</code>: 23/23</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0108 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0249 | <= 0.1200 | ok |
| `global.mean_luma` | 131.75 | [127.82, 135.72] | ok |
| `global.median_luma` | 147.84 | [143.41, 152.27] | ok |
| `global.p5_luma` | 44.50 | [42.04, 46.84] | ok |
| `global.p95_luma` | 195.52 | [189.79, 201.53] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1924 | [0.1810, 0.2042] | ok |
| `global.chroma` | 22.11 | [20.75, 23.41] | ok |
| `global.noise` | 7.87 | [6.69, 9.05] | ok |
| `regions.sky.mean_luma` | 154.50 | [148.48, 160.86] | ok |
| `regions.sky.chroma` | 29.50 | [26.52, 32.42] | ok |
| `regions.sky.colour_delta_e` | 0.0517 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 259.93 | [245.00, 275.00] | ok |
| `regions.peaks.mean_luma` | 163.72 | [157.09, 170.19] | ok |
| `regions.peaks.chroma` | 10.97 | [9.46, 12.46] | ok |
| `regions.peaks.colour_delta_e` | 0.0249 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 70.50 | [67.64, 73.28] | ok |
| `regions.ground.chroma` | 26.00 | [23.35, 28.55] | ok |
| `regions.ground.colour_delta_e` | 0.0261 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 117.48 | [100.00, 135.00] | ok |
| `relations[0] (peaks - ground mean_luma)` | 93.22 | >= 60.00 | ok |

</details>

<details><summary><code>season-autumn</code>: 23/23</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 128.53 | [124.70, 132.36] | ok |
| `global.median_luma` | 145.18 | [140.81, 149.55] | ok |
| `global.p5_luma` | 17.93 | [15.53, 20.33] | ok |
| `global.p95_luma` | 198.40 | [192.34, 204.46] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0017 | [-0.0043, 0.0077] | ok |
| `global.contrast` | 0.2222 | [0.2080, 0.2364] | ok |
| `global.chroma` | 12.96 | [12.06, 13.86] | ok |
| `global.noise` | 4.03 | [3.32, 4.75] | ok |
| `regions.sky.mean_luma` | 123.90 | [118.76, 129.04] | ok |
| `regions.sky.chroma` | 27.02 | [24.35, 29.69] | ok |
| `regions.sky.colour_delta_e` | 0.0042 | [0.0000, 4.00] | ok |
| `regions.sky.hue` | 269.44 | [255.00, 285.00] | ok |
| `regions.peaks.mean_luma` | 178.76 | [171.44, 186.08] | ok |
| `regions.peaks.chroma` | 8.68 | [7.18, 10.18] | ok |
| `regions.peaks.colour_delta_e` | 0.0044 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 58.79 | [56.79, 60.79] | ok |
| `regions.ground.chroma` | 7.38 | [5.88, 8.88] | ok |
| `regions.ground.red_minus_green` | 0.1021 | >= -3.00 | ok |
| `regions.ground.colour_delta_e` | 0.0062 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 103.46 | [75.00, 115.00] | ok |

</details>

<details><summary><code>season-winter</code>: 21/21</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0050 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0185 | <= 0.1200 | ok |
| `global.mean_luma` | 137.82 | [133.69, 141.95] | ok |
| `global.median_luma` | 131.94 | [127.98, 135.90] | ok |
| `global.p5_luma` | 94.80 | [91.96, 97.64] | ok |
| `global.p95_luma` | 194.97 | [189.12, 200.82] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1219 | [0.1146, 0.1292] | ok |
| `global.chroma` | 13.38 | [12.48, 14.28] | ok |
| `global.noise` | 5.48 | [4.66, 6.31] | ok |
| `regions.sky.mean_luma` | 118.69 | [113.94, 123.44] | ok |
| `regions.sky.chroma` | 24.29 | [21.86, 26.72] | ok |
| `regions.sky.colour_delta_e` | 0.0058 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 273.68 | [260.00, 290.00] | ok |
| `regions.peaks.mean_luma` | 161.74 | [155.27, 168.21] | ok |
| `regions.peaks.chroma` | 10.14 | [8.64, 11.64] | ok |
| `regions.peaks.colour_delta_e` | 0.0056 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 127.73 | [122.61, 132.83] | ok |
| `regions.ground.chroma` | 8.31 | <= 12.00 | ok |
| `regions.ground.colour_delta_e` | 0.0014 | [0.0000, 3.00] | ok |

</details>

<details><summary><code>scatter-curves</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0020 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0137 | <= 0.2500 | ok |
| `global.mean_luma` | 131.57 | [124.99, 138.15] | ok |
| `global.median_luma` | 134.15 | [127.44, 140.86] | ok |
| `global.p5_luma` | 89.15 | [84.67, 93.59] | ok |
| `global.p95_luma` | 141.09 | [134.04, 148.14] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0705 | [0.0605, 0.0805] | ok |
| `global.chroma` | 50.57 | [45.51, 55.63] | ok |
| `global.noise` | 5.63 | [4.22, 7.04] | ok |

</details>

<details><summary><code>vista</code>: 23/23</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 138.40 | [134.25, 142.55] | ok |
| `global.median_luma` | 134.03 | [130.01, 138.05] | ok |
| `global.p5_luma` | 80.62 | [78.20, 83.04] | ok |
| `global.p95_luma` | 197.44 | [191.52, 203.36] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1329 | [0.1249, 0.1409] | ok |
| `global.chroma` | 17.42 | [16.38, 18.46] | ok |
| `global.noise` | 6.82 | [5.79, 7.85] | ok |
| `regions.sky.mean_luma` | 132.54 | [127.24, 137.84] | ok |
| `regions.sky.chroma` | 28.11 | [25.30, 30.92] | ok |
| `regions.sky.colour_delta_e` | 0.0051 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 269.85 | [255.00, 285.00] | ok |
| `regions.far_range.mean_luma` | 159.47 | [153.09, 165.85] | ok |
| `regions.far_range.chroma` | 11.71 | [10.21, 13.21] | ok |
| `regions.far_range.colour_delta_e` | 0.0074 | [0.0000, 4.00] | ok |
| `regions.near_slopes.mean_luma` | 121.48 | [116.62, 126.34] | ok |
| `regions.near_slopes.chroma` | 18.28 | [16.45, 20.11] | ok |
| `regions.near_slopes.colour_delta_e` | 0.0047 | [0.0000, 3.00] | ok |
| `regions.near_slopes.hue` | 104.45 | [90.00, 120.00] | ok |
| `relations[0] (far_range - near_slopes lab_b)` | -25.55 | <= -15.00 | ok |

</details>

<details><summary><code>vista-valley</code>: 29/29</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 140.20 | [135.99, 144.41] | ok |
| `global.median_luma` | 136.40 | [132.31, 140.49] | ok |
| `global.p5_luma` | 85.00 | [82.45, 87.55] | ok |
| `global.p95_luma` | 201.78 | [195.72, 207.84] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1193 | [0.1122, 0.1264] | ok |
| `global.chroma` | 26.37 | [24.79, 27.95] | ok |
| `global.noise` | 3.91 | [3.32, 4.50] | ok |
| `regions.sky.mean_luma` | 120.26 | [115.45, 125.07] | ok |
| `regions.sky.chroma` | 32.37 | [29.13, 35.61] | ok |
| `regions.sky.colour_delta_e` | 0.0018 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 269.59 | [255.00, 285.00] | ok |
| `regions.far_range.mean_luma` | 102.15 | [98.06, 106.24] | ok |
| `regions.far_range.chroma` | 20.92 | [18.83, 23.01] | ok |
| `regions.far_range.colour_delta_e` | 0.0071 | [0.0000, 4.00] | ok |
| `regions.far_range.hue` | 272.37 | [255.00, 290.00] | ok |
| `regions.valley_floor.mean_luma` | 134.63 | [129.24, 140.02] | ok |
| `regions.valley_floor.chroma` | 39.56 | [35.60, 43.52] | ok |
| `regions.valley_floor.colour_delta_e` | 0.0028 | [0.0000, 3.00] | ok |
| `regions.valley_floor.hue` | 98.33 | [85.00, 110.00] | ok |
| `regions.near_cloud.mean_luma` | 143.47 | [137.73, 149.21] | ok |
| `regions.near_cloud.chroma` | 16.03 | [14.43, 17.63] | ok |
| `regions.near_cloud.colour_delta_e` | 0.0063 | [0.0000, 4.00] | ok |
| `regions.cloud_specks.speckle` | 0.0073 | <= 0.0087 | ok |
| `regions.cloud_specks.flip_p99` | 0.0000 | <= 0.0500 | ok |
| `relations[0] (far_range - valley_floor lab_b)` | -59.38 | <= -30.00 | ok |

</details>

