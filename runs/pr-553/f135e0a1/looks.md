### Look targets

Renderer `lavapipe`: each capture against `tests/looks/<scene>.json` (`scripts/look_targets.py`; bless: docs/DEVELOPMENT.md, "Look targets").

| Scene | Look | Checks | FLIP mean | Failed |
|---|---|---|---|---|
| `showcase-editor` | pass | 11/11 | 0.0006 | - |
| `editor-inspector` | pass | 11/11 | 0.0007 | - |
| `showcase` | pass | 11/11 | 0.0015 | - |
| `terrain` | pass | 11/11 | 0.0014 | - |
| `physics` | pass | 11/11 | 0.0000 | - |
| `cinematic` | pass | 27/27 | 0.0082 | - |
| `sunrise` | pass | 11/11 | 0.0019 | - |
| `noon` | pass | 11/11 | 0.0009 | - |
| `sunset` | pass | 11/11 | 0.0039 | - |
| `twilight` | pass | 15/15 | 0.0000 | - |
| `night` | pass | 12/12 | 0.0016 | - |
| `editor-time-of-day` | pass | 11/11 | 0.0012 | - |
| `showcase-hdri` | pass | 11/11 | 0.0031 | - |
| `mountain-forest` | pass | 12/12 | 0.0232 | - |
| `clouds-clear` | pass | 24/24 | 0.0000 | - |
| `clouds-cumulus` | pass | 24/24 | 0.0000 | - |
| `clouds-overcast` | pass | 21/21 | 0.0000 | - |
| `clouds-sunset` | pass | 24/24 | 0.0000 | - |
| `clouds-inside-layer` | pass | 19/19 | 0.0000 | - |
| `foggy-valley` | pass | 11/11 | 0.0032 | - |
| `vista-haze-noon` | pass | 26/26 | 0.0000 | - |
| `vista-haze-sunset` | pass | 30/30 | 0.0000 | - |
| `ocean-afternoon` | pass | 11/11 | 0.0000 | - |
| `ocean-buoyancy` | pass | 18/18 | 0.0000 | - |
| `ocean-coast` | pass | 11/11 | 0.0000 | - |
| `ocean-sunset` | pass | 11/11 | 0.0000 | - |
| `terrain-materials` | pass | 13/13 | 0.0000 | - |
| `terrain-forest` | pass | 11/11 | 0.0000 | - |
| `gi-room` | no target | 0/0 | - | - |
| `decals-courtyard` | pass | 38/38 | 0.0035 | - |
| `gi-room-off` | no target | 0/0 | - | - |
| `gi-room-media` | no target | 0/0 | - | - |
| `gi-room-media-off` | no target | 0/0 | - | - |
| `rain-third-person` | pass | 11/11 | 0.0000 | - |
| `snowfall` | pass | 21/21 | 0.0000 | - |
| `storm-lightning` | pass | 11/11 | 0.0000 | - |
| `procedural-village` | pass | 11/11 | 0.0000 | - |
| `horizon` | pass | 11/11 | 0.0064 | - |
| `terrain-edits` | pass | 11/11 | 0.0041 | - |
| `season-spring` | pass | 22/22 | 0.0103 | - |
| `season-summer` | **FAIL** | 21/23 | 0.0212 | reference.flip_mean 0.0212 outside <= 0.0150; reference.flip_p99 0.1388 outside <= 0.1200 |
| `season-autumn` | pass | 22/22 | 0.0079 | - |
| `season-winter` | pass | 20/20 | 0.0067 | - |
| `follow-wall` | no target | 0/0 | - | - |
| `scatter-curves` | pass | 11/11 | 0.0000 | - |
| `morph-birds` | no target | 0/0 | - | - |
| `foliage-backlit` | **FAIL** | 6/11 | 0.3318 | reference.flip_mean 0.3318 outside <= 0.0300; reference.flip_p99 0.5239 outside <= 0.2500; global.mean_luma 115.67 outside [127.45, 140.87]; global.median_luma 125.25 outside [153.59, 169.75]; global.chroma 23.49 outside [15.23, 18.61] |
| `parallax-courtyard` | pass | 11/11 | 0.0059 | - |
| `parallax-courtyard-off` | pass | 11/11 | 0.0058 | - |
| `parallax-closeup` | pass | 11/11 | 0.0053 | - |
| `parallax-closeup-off` | pass | 11/11 | 0.0055 | - |
| `foliage-frontlit` | **FAIL** | 5/11 | 0.4159 | reference.flip_mean 0.4159 outside <= 0.0300; reference.flip_p99 0.5478 outside <= 0.2500; global.mean_luma 108.37 outside [127.20, 140.60]; global.median_luma 98.46 outside [126.53, 139.85]; global.p5_luma 33.08 outside [34.45, 42.45]; global.chroma 29.32 outside [23.87, 29.17] |
| `vista` | pass | 23/23 | 0.0054 | - |
| `vista-valley` | pass | 29/29 | 0.0042 | - |

<details><summary><code>showcase-editor</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0006 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0112 | <= 0.2500 | ok |
| `global.mean_luma` | 55.71 | [52.34, 59.08] | ok |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 107.14 | [99.49, 114.79] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1533 | [0.1320, 0.1746] | ok |
| `global.chroma` | 3.96 | [2.46, 5.46] | ok |
| `global.noise` | 8.49 | [6.25, 10.73] | ok |

</details>

<details><summary><code>editor-inspector</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0007 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0114 | <= 0.2500 | ok |
| `global.mean_luma` | 58.50 | [54.98, 62.02] | ok |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 107.35 | [99.70, 115.00] | ok |
| `global.clipped` | 0.0022 | [-0.0078, 0.0122] | ok |
| `global.crushed` | 0.0020 | [-0.0080, 0.0120] | ok |
| `global.contrast` | 0.1605 | [0.1389, 0.1821] | ok |
| `global.chroma` | 4.45 | [2.95, 5.95] | ok |
| `global.noise` | 10.59 | [7.84, 13.34] | ok |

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

<details><summary><code>terrain</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0014 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0116 | <= 0.2500 | ok |
| `global.mean_luma` | 105.07 | [98.26, 111.88] | ok |
| `global.median_luma` | 119.01 | [111.27, 126.75] | ok |
| `global.p5_luma` | 63.18 | [59.18, 67.18] | ok |
| `global.p95_luma` | 122.53 | [114.68, 130.28] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0942 | [0.0827, 0.1057] | ok |
| `global.chroma` | 12.28 | [10.78, 13.78] | ok |
| `global.noise` | 2.73 | [1.86, 3.61] | ok |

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
| `reference.flip_mean` | 0.0016 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0152 | <= 0.2500 | ok |
| `global.mean_luma` | 15.87 | [14.38, 17.38] | ok |
| `global.median_luma` | 6.28 | [4.78, 7.78] | ok |
| `global.p5_luma` | 1.86 | [-2.14, 5.86] | ok |
| `global.p95_luma` | 43.00 | [39.00, 47.00] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.3303 | [0.2160, 0.4480] | ok |
| `global.contrast` | 0.0674 | [0.0568, 0.0780] | ok |
| `global.chroma` | 1.30 | [-0.1992, 2.80] | ok |
| `global.noise` | 1.60 | [1.11, 2.11] | ok |
| `regions.ground.mean_luma` | 4.45 | >= 2.00 | ok |

</details>

<details><summary><code>editor-time-of-day</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0012 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0123 | <= 0.2500 | ok |
| `global.mean_luma` | 51.91 | [48.71, 55.11] | ok |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 129.34 | [120.67, 138.01] | ok |
| `global.clipped` | 0.0001 | [-0.0099, 0.0101] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1500 | [0.1295, 0.1705] | ok |
| `global.chroma` | 9.68 | [8.18, 11.18] | ok |
| `global.noise` | 10.09 | [7.46, 12.72] | ok |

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

<details><summary><code>mountain-forest</code>: 12/12</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0232 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.1427 | <= 0.2500 | ok |
| `global.mean_luma` | 106.97 | [101.50, 112.20] | ok |
| `global.median_luma` | 98.17 | [90.47, 105.83] | ok |
| `global.p5_luma` | 31.68 | [27.46, 35.46] | ok |
| `global.p95_luma` | 213.32 | [202.08, 223.28] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2309 | [0.2045, 0.2565] | ok |
| `global.chroma` | 28.03 | [25.99, 30.11] | ok |
| `global.noise` | 6.71 | [3.99, 9.53] | ok |
| `regions.snowcaps.near_white` | 0.4043 | [0.3040, 0.5040] | ok |

</details>

<details><summary><code>clouds-clear</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 107.30 | [103.17, 111.43] | ok |
| `global.median_luma` | 105.18 | [100.94, 109.42] | ok |
| `global.p5_luma` | 60.32 | [57.78, 62.86] | ok |
| `global.p95_luma` | 178.41 | [172.68, 184.14] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1478 | [0.1397, 0.1559] | ok |
| `global.chroma` | 27.41 | [25.70, 29.12] | ok |
| `global.noise` | 2.55 | [2.13, 2.96] | ok |
| `regions.zenith.mean_luma` | 73.22 | [69.09, 77.35] | ok |
| `regions.zenith.chroma` | 31.06 | [27.63, 34.49] | ok |
| `regions.zenith.colour_delta_e` | 0.0039 | [0.0000, 3.00] | ok |
| `regions.zenith.hue` | 274.48 | [260.00, 290.00] | ok |
| `regions.horizon.mean_luma` | 149.29 | [141.91, 156.67] | ok |
| `regions.horizon.chroma` | 25.25 | [23.50, 27.00] | ok |
| `regions.horizon.colour_delta_e` | 0.0021 | [0.0000, 3.00] | ok |
| `regions.horizon.hue` | 260.78 | [230.00, 270.00] | ok |
| `regions.ground.mean_luma` | 122.64 | [116.23, 129.05] | ok |
| `regions.ground.chroma` | 35.96 | [32.08, 39.84] | ok |
| `regions.ground.colour_delta_e` | 0.0034 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 104.58 | [95.00, 115.00] | ok |
| `relations[0] (horizon - zenith mean_luma)` | 76.07 | >= 50.00 | ok |

</details>

<details><summary><code>clouds-cumulus</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 106.66 | [102.52, 110.80] | ok |
| `global.median_luma` | 102.74 | [98.50, 106.98] | ok |
| `global.p5_luma` | 51.53 | [48.97, 54.09] | ok |
| `global.p95_luma` | 211.70 | [206.01, 217.39] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1828 | [0.1746, 0.1910] | ok |
| `global.chroma` | 23.92 | [22.24, 25.60] | ok |
| `global.noise` | 2.41 | [1.99, 2.84] | ok |
| `regions.zenith.mean_luma` | 62.11 | [57.97, 66.25] | ok |
| `regions.zenith.chroma` | 29.25 | [25.82, 32.68] | ok |
| `regions.zenith.colour_delta_e` | 0.0037 | [0.0000, 3.00] | ok |
| `regions.zenith.hue` | 274.53 | [260.00, 290.00] | ok |
| `regions.clouds.mean_luma` | 180.15 | [174.23, 186.07] | ok |
| `regions.clouds.chroma` | 9.82 | [7.74, 11.90] | ok |
| `regions.clouds.colour_delta_e` | 0.0044 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 116.24 | [109.75, 122.73] | ok |
| `regions.ground.chroma` | 37.42 | [33.42, 41.42] | ok |
| `regions.ground.colour_delta_e` | 0.0017 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 103.70 | [95.00, 115.00] | ok |
| `relations[0] (clouds - zenith mean_luma)` | 118.04 | >= 25.00 | ok |
| `relations[1] (zenith - clouds chroma)` | 19.42 | >= 8.00 | ok |

</details>

<details><summary><code>clouds-overcast</code>: 21/21</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 109.29 | [105.12, 113.46] | ok |
| `global.median_luma` | 113.70 | [109.87, 117.53] | ok |
| `global.p5_luma` | 37.85 | [35.45, 40.25] | ok |
| `global.p95_luma` | 181.91 | [175.19, 188.63] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2000 | [0.1886, 0.2114] | ok |
| `global.chroma` | 9.28 | [8.32, 10.25] | ok |
| `global.noise` | 1.41 | [1.01, 1.81] | ok |
| `regions.clouds.mean_luma` | 174.38 | [166.06, 182.70] | ok |
| `regions.clouds.chroma` | 4.89 | [3.39, 6.39] | ok |
| `regions.clouds.colour_delta_e` | 0.0037 | [0.0000, 4.00] | ok |
| `regions.zenith.mean_luma` | 162.55 | [158.53, 166.57] | ok |
| `regions.zenith.chroma` | 3.34 | <= 8.00 | ok |
| `regions.zenith.colour_delta_e` | 0.0042 | [0.0000, 3.00] | ok |
| `regions.ground.mean_luma` | 57.66 | [54.20, 61.12] | ok |
| `regions.ground.chroma` | 26.33 | [24.45, 28.21] | ok |
| `regions.ground.colour_delta_e` | 0.0039 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 105.93 | [100.00, 130.00] | ok |

</details>

<details><summary><code>clouds-sunset</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 90.23 | [86.70, 93.76] | ok |
| `global.median_luma` | 76.26 | [72.29, 80.23] | ok |
| `global.p5_luma` | 45.34 | [42.94, 47.74] | ok |
| `global.p95_luma` | 185.18 | [179.12, 191.24] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1740 | [0.1600, 0.1880] | ok |
| `global.chroma` | 26.37 | [25.47, 27.27] | ok |
| `global.noise` | 1.64 | [1.33, 1.95] | ok |
| `regions.sky.mean_luma` | 73.43 | [67.91, 78.95] | ok |
| `regions.sky.chroma` | 18.97 | [16.97, 20.97] | ok |
| `regions.sky.colour_delta_e` | 0.0042 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 278.15 | [260.00, 290.00] | ok |
| `regions.lit_clouds.mean_luma` | 189.13 | [182.05, 196.21] | ok |
| `regions.lit_clouds.chroma` | 42.72 | [41.06, 44.38] | ok |
| `regions.lit_clouds.colour_delta_e` | 0.0014 | [0.0000, 4.00] | ok |
| `regions.lit_clouds.hue` | 61.47 | [20.00, 100.00] | ok |
| `regions.ground.mean_luma` | 52.48 | [50.48, 54.48] | ok |
| `regions.ground.chroma` | 31.16 | [29.66, 32.66] | ok |
| `regions.ground.colour_delta_e` | 0.0036 | [0.0000, 3.00] | ok |
| `relations[0] (lit_clouds - sky lab_b)` | 56.29 | >= 40.00 | ok |
| `relations[1] (sky - ground mean_luma)` | 20.94 | >= 15.00 | ok |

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
| `reference.flip_mean` | 0.0032 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0227 | <= 0.2500 | ok |
| `global.mean_luma` | 105.56 | [98.80, 112.32] | ok |
| `global.median_luma` | 111.49 | [104.27, 118.71] | ok |
| `global.p5_luma` | 33.25 | [29.25, 37.25] | ok |
| `global.p95_luma` | 188.92 | [177.82, 200.02] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1879 | [0.1644, 0.2114] | ok |
| `global.chroma` | 12.56 | [11.07, 14.07] | ok |
| `global.noise` | 1.29 | [0.7856, 1.79] | ok |

</details>

<details><summary><code>vista-haze-noon</code>: 26/26</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 108.87 | [104.75, 112.99] | ok |
| `global.median_luma` | 87.16 | [83.14, 91.18] | ok |
| `global.p5_luma` | 62.32 | [59.40, 65.24] | ok |
| `global.p95_luma` | 183.00 | [177.62, 188.38] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1594 | [0.1534, 0.1654] | ok |
| `global.chroma` | 10.39 | [9.49, 11.29] | ok |
| `global.noise` | 1.25 | [0.9515, 1.55] | ok |
| `global.horizon_step` | 14.07 | <= 40.00 | ok |
| `regions.sky.mean_luma` | 111.90 | [107.36, 116.44] | ok |
| `regions.sky.chroma` | 13.26 | [11.06, 15.46] | ok |
| `regions.sky.colour_delta_e` | 0.0050 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 274.80 | [260.00, 290.00] | ok |
| `regions.far_haze.mean_luma` | 121.97 | [115.41, 128.53] | ok |
| `regions.far_haze.chroma` | 12.99 | [11.49, 14.49] | ok |
| `regions.far_haze.colour_delta_e` | 0.0065 | [0.0000, 3.00] | ok |
| `regions.far_haze.hue` | 265.65 | [245.00, 275.00] | ok |
| `regions.near_ground.mean_luma` | 76.90 | [71.90, 81.90] | ok |
| `regions.near_ground.chroma` | 13.75 | [12.25, 15.25] | ok |
| `regions.near_ground.colour_delta_e` | 0.0051 | [0.0000, 4.00] | ok |
| `regions.near_ground.hue` | 123.98 | [110.00, 145.00] | ok |
| `relations[0] (far_haze - near_ground lab_b)` | -23.71 | <= -15.00 | ok |
| `relations[1] (far_haze - near_ground mean_luma)` | 45.07 | >= 20.00 | ok |

</details>

<details><summary><code>vista-haze-sunset</code>: 30/30</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 94.04 | [90.52, 97.56] | ok |
| `global.median_luma` | 68.42 | [65.28, 71.56] | ok |
| `global.p5_luma` | 41.45 | [39.05, 43.85] | ok |
| `global.p95_luma` | 185.55 | [179.55, 191.55] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1974 | [0.1868, 0.2080] | ok |
| `global.chroma` | 27.01 | [26.11, 27.91] | ok |
| `global.noise` | 1.47 | [1.17, 1.77] | ok |
| `global.horizon_step` | 30.85 | <= 40.00 | ok |
| `regions.sky_sun.mean_luma` | 192.99 | [185.74, 200.24] | ok |
| `regions.sky_sun.chroma` | 41.26 | [39.37, 43.15] | ok |
| `regions.sky_sun.colour_delta_e` | 0.0036 | [0.0000, 4.00] | ok |
| `regions.sky_sun.hue` | 64.41 | [60.00, 95.00] | ok |
| `regions.far_haze.mean_luma` | 80.93 | [75.54, 86.32] | ok |
| `regions.far_haze.chroma` | 19.33 | [17.83, 20.83] | ok |
| `regions.far_haze.colour_delta_e` | 0.0032 | [0.0000, 4.00] | ok |
| `regions.far_haze.hue` | 64.02 | [45.00, 85.00] | ok |
| `regions.near_ground.mean_luma` | 46.50 | [43.63, 49.37] | ok |
| `regions.near_ground.chroma` | 23.85 | [22.35, 25.35] | ok |
| `regions.near_ground.colour_delta_e` | 0.0033 | [0.0000, 3.00] | ok |
| `regions.near_ground.hue` | 76.23 | [55.00, 95.00] | ok |
| `regions.near_clouds.mean_luma` | 124.49 | [119.30, 129.68] | ok |
| `regions.near_clouds.chroma` | 32.94 | [31.32, 34.56] | ok |
| `regions.near_clouds.colour_delta_e` | 0.0027 | [0.0000, 4.00] | ok |
| `regions.cloud_specks.speckle` | 0.0000 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.0000 | <= 0.0500 | ok |
| `relations[0] (sky_sun - near_ground mean_luma)` | 146.49 | >= 70.00 | ok |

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

<details><summary><code>ocean-coast</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 120.96 | [113.69, 128.23] | ok |
| `global.median_luma` | 94.42 | [88.17, 100.67] | ok |
| `global.p5_luma` | 67.42 | [62.99, 71.85] | ok |
| `global.p95_luma` | 245.70 | [233.60, 257.80] | ok |
| `global.clipped` | 0.0017 | [-0.0083, 0.0117] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2287 | [0.2090, 0.2484] | ok |
| `global.chroma` | 12.81 | [11.08, 14.54] | ok |
| `global.noise` | 7.71 | [6.10, 9.32] | ok |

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

<details><summary><code>terrain-materials</code>: 13/13</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 107.60 | [100.78, 114.42] | ok |
| `global.median_luma` | 106.86 | [99.94, 113.78] | ok |
| `global.p5_luma` | 25.94 | [21.94, 29.94] | ok |
| `global.p95_luma` | 203.12 | [192.42, 213.82] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1881 | [0.1682, 0.2080] | ok |
| `global.chroma` | 17.74 | [15.50, 19.98] | ok |
| `global.noise` | 4.92 | [3.58, 6.26] | ok |
| `regions.cloud_specks.speckle` | 0.0000 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.0000 | <= 0.0500 | ok |

</details>

<details><summary><code>terrain-forest</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 113.87 | [106.95, 120.79] | ok |
| `global.median_luma` | 117.88 | [110.01, 125.75] | ok |
| `global.p5_luma` | 41.11 | [37.11, 45.11] | ok |
| `global.p95_luma` | 236.83 | [226.86, 246.80] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1927 | [0.1735, 0.2119] | ok |
| `global.chroma` | 26.51 | [23.91, 29.11] | ok |
| `global.noise` | 10.82 | [7.81, 13.83] | ok |

</details>

<details><summary><code>decals-courtyard</code>: 38/38</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0035 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0268 | <= 0.2500 | ok |
| `global.mean_luma` | 113.83 | [106.58, 121.08] | ok |
| `global.median_luma` | 87.63 | [81.55, 93.71] | ok |
| `global.p5_luma` | 84.85 | [78.92, 90.78] | ok |
| `global.p95_luma` | 187.28 | [176.94, 197.94] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1681 | [0.1527, 0.1837] | ok |
| `global.chroma` | 7.47 | [5.98, 8.98] | ok |
| `global.noise` | 3.03 | [2.35, 3.70] | ok |
| `regions.moss.mean_luma` | 73.46 | [69.80, 77.14] | ok |
| `regions.moss.colour_delta_e` | 0.0066 | [0.0000, 4.00] | ok |
| `regions.moss.hue` | 123.87 | [110.00, 145.00] | ok |
| `regions.wall.mean_luma` | 153.16 | [145.77, 160.77] | ok |
| `regions.wall.colour_delta_e` | 0.1025 | [0.0000, 3.00] | ok |
| `regions.grate.mean_luma` | 45.55 | [42.67, 48.47] | ok |
| `regions.grate.colour_delta_e` | 0.0295 | [0.0000, 4.00] | ok |
| `regions.oil.mean_luma` | 65.42 | [61.79, 69.03] | ok |
| `regions.oil.colour_delta_e` | 0.0131 | [0.0000, 4.00] | ok |
| `regions.crate_side.mean_luma` | 89.46 | [84.58, 94.34] | ok |
| `regions.crate_side.chroma` | 33.92 | >= 25.00 | ok |
| `regions.crate_side.colour_delta_e` | 0.0064 | [0.0000, 3.00] | ok |
| `regions.arrow_head.mean_luma` | 204.09 | [195.52, 212.72] | ok |
| `regions.arrow_head.colour_delta_e` | 0.0292 | [0.0000, 3.00] | ok |
| `regions.arrow_shaft.mean_luma` | 189.08 | [180.94, 197.10] | ok |
| `regions.arrow_shaft.colour_delta_e` | 0.0446 | [0.0000, 3.00] | ok |
| `regions.crack.mean_luma` | 70.86 | [66.86, 74.90] | ok |
| `regions.crack.colour_delta_e` | 0.0046 | [0.0000, 4.00] | ok |
| `regions.floor.mean_luma` | 87.00 | [82.16, 91.82] | ok |
| `regions.floor.colour_delta_e` | 0.0060 | [0.0000, 3.00] | ok |
| `relations[0] (moss - wall chroma)` | 13.52 | >= 10.00 | ok |
| `relations[1] (floor - grate mean_luma)` | 41.44 | >= 30.00 | ok |
| `relations[2] (floor - oil mean_luma)` | 21.58 | >= 18.00 | ok |
| `relations[3] (crate_side - oil mean_luma)` | 24.05 | >= 20.00 | ok |
| `relations[4] (arrow_head - floor mean_luma)` | 117.09 | >= 60.00 | ok |
| `relations[5] (arrow_shaft - floor mean_luma)` | 102.08 | >= 55.00 | ok |
| `relations[6] (floor - crack mean_luma)` | 16.13 | >= 12.00 | ok |

</details>

<details><summary><code>rain-third-person</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 120.68 | [113.52, 127.84] | ok |
| `global.median_luma` | 87.21 | [80.69, 93.73] | ok |
| `global.p5_luma` | 42.72 | [38.72, 46.72] | ok |
| `global.p95_luma` | 237.70 | [226.60, 248.80] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2986 | [0.2771, 0.3201] | ok |
| `global.chroma` | 10.39 | [8.89, 11.89] | ok |
| `global.noise` | 5.48 | [4.42, 6.54] | ok |

</details>

<details><summary><code>snowfall</code>: 21/21</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 103.66 | [99.54, 107.78] | ok |
| `global.median_luma` | 111.07 | [106.12, 116.02] | ok |
| `global.p5_luma` | 28.66 | [26.26, 31.06] | ok |
| `global.p95_luma` | 129.42 | [124.18, 134.66] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1074 | [0.0964, 0.1184] | ok |
| `global.chroma` | 3.09 | [2.19, 3.99] | ok |
| `global.noise` | 2.33 | [1.79, 2.87] | ok |
| `regions.sky.mean_luma` | 116.28 | [111.53, 121.03] | ok |
| `regions.sky.chroma` | 1.96 | <= 8.00 | ok |
| `regions.sky.colour_delta_e` | 0.0033 | [0.0000, 3.00] | ok |
| `regions.snow.mean_luma` | 111.71 | [104.84, 118.58] | ok |
| `regions.snow.chroma` | 0.7825 | <= 12.00 | ok |
| `regions.snow.colour_delta_e` | 0.0049 | [0.0000, 3.00] | ok |
| `regions.porch_floor.mean_luma` | 37.38 | [35.38, 39.38] | ok |
| `regions.porch_floor.chroma` | 17.65 | [16.15, 19.15] | ok |
| `regions.porch_floor.colour_delta_e` | 0.0049 | [0.0000, 5.00] | ok |
| `relations[0] (snow - porch_floor lab_l)` | 31.79 | >= 25.00 | ok |

</details>

<details><summary><code>storm-lightning</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 108.74 | [101.63, 115.85] | ok |
| `global.median_luma` | 98.65 | [92.10, 105.20] | ok |
| `global.p5_luma` | 56.45 | [52.45, 60.45] | ok |
| `global.p95_luma` | 168.56 | [157.66, 179.46] | ok |
| `global.clipped` | 0.0009 | [-0.0091, 0.0109] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1588 | [0.1401, 0.1775] | ok |
| `global.chroma` | 11.88 | [10.38, 13.38] | ok |
| `global.noise` | 3.19 | [2.22, 4.17] | ok |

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

<details><summary><code>horizon</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0064 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0208 | <= 0.2500 | ok |
| `global.mean_luma` | 106.67 | [99.93, 113.41] | ok |
| `global.median_luma` | 99.24 | [92.26, 106.22] | ok |
| `global.p5_luma` | 44.51 | [40.51, 48.51] | ok |
| `global.p95_luma` | 217.90 | [208.16, 227.68] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1823 | [0.1658, 0.1990] | ok |
| `global.chroma` | 15.64 | [13.90, 17.38] | ok |
| `global.noise` | 7.23 | [5.16, 9.30] | ok |

</details>

<details><summary><code>terrain-edits</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0041 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0170 | <= 0.2500 | ok |
| `global.mean_luma` | 110.45 | [103.80, 117.10] | ok |
| `global.median_luma` | 104.81 | [97.99, 111.63] | ok |
| `global.p5_luma` | 43.27 | [39.26, 47.26] | ok |
| `global.p95_luma` | 224.66 | [214.40, 235.00] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1882 | [0.1696, 0.2068] | ok |
| `global.chroma` | 29.91 | [26.74, 33.08] | ok |
| `global.noise` | 9.16 | [5.49, 12.85] | ok |

</details>

<details><summary><code>season-spring</code>: 22/22</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0103 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0762 | <= 0.1200 | ok |
| `global.mean_luma` | 126.11 | [121.97, 130.21] | ok |
| `global.median_luma` | 94.35 | [90.48, 98.20] | ok |
| `global.p5_luma` | 32.96 | [30.63, 35.43] | ok |
| `global.p95_luma` | 234.12 | [226.91, 241.19] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.3244 | [0.3078, 0.3406] | ok |
| `global.chroma` | 9.03 | [8.14, 9.94] | ok |
| `global.noise` | 3.57 | [2.74, 4.42] | ok |
| `regions.sky.mean_luma` | 230.49 | [222.26, 238.62] | ok |
| `regions.sky.chroma` | 4.58 | [3.08, 6.08] | ok |
| `regions.sky.colour_delta_e` | 0.0147 | [0.0000, 4.00] | ok |
| `regions.peaks.mean_luma` | 94.57 | [88.49, 100.51] | ok |
| `regions.peaks.chroma` | 3.17 | [1.68, 4.68] | ok |
| `regions.peaks.colour_delta_e` | 0.0288 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 62.99 | [60.67, 65.25] | ok |
| `regions.ground.chroma` | 18.57 | [16.43, 20.69] | ok |
| `regions.ground.colour_delta_e` | 0.0117 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 114.95 | [110.00, 145.00] | ok |
| `relations[0] (peaks / ground mean_luma)` | 1.50 | >= 1.20 | ok |

</details>

<details><summary><code>season-summer</code>: 21/23</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0212 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.1388 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 102.93 | [98.88, 106.78] | ok |
| `global.median_luma` | 107.13 | [102.54, 111.40] | ok |
| `global.p5_luma` | 47.20 | [44.14, 48.94] | ok |
| `global.p95_luma` | 159.35 | [153.33, 165.07] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1409 | [0.1294, 0.1526] | ok |
| `global.chroma` | 27.90 | [26.58, 29.24] | ok |
| `global.noise` | 4.98 | [3.81, 6.17] | ok |
| `regions.sky.mean_luma` | 112.69 | [106.32, 118.70] | ok |
| `regions.sky.chroma` | 36.67 | [33.70, 39.60] | ok |
| `regions.sky.colour_delta_e` | 0.0765 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 274.08 | [245.00, 275.00] | ok |
| `regions.peaks.mean_luma` | 127.26 | [120.54, 133.64] | ok |
| `regions.peaks.chroma` | 14.71 | [13.21, 16.21] | ok |
| `regions.peaks.colour_delta_e` | 0.0589 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 64.61 | [61.48, 67.12] | ok |
| `regions.ground.chroma` | 31.01 | [28.33, 33.53] | ok |
| `regions.ground.colour_delta_e` | 0.1164 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 113.52 | [100.00, 135.00] | ok |
| `relations[0] (peaks - ground mean_luma)` | 62.64 | >= 60.00 | ok |

</details>

<details><summary><code>season-autumn</code>: 22/22</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0079 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0863 | <= 0.1200 | ok |
| `global.mean_luma` | 102.88 | [99.05, 106.71] | ok |
| `global.median_luma` | 109.19 | [104.82, 113.56] | ok |
| `global.p5_luma` | 21.12 | [18.72, 23.52] | ok |
| `global.p95_luma` | 172.62 | [166.62, 178.74] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2034 | [0.1892, 0.2176] | ok |
| `global.chroma` | 9.20 | [8.30, 10.10] | ok |
| `global.noise` | 2.12 | [1.41, 2.84] | ok |
| `regions.sky.mean_luma` | 116.60 | [111.47, 121.75] | ok |
| `regions.sky.chroma` | 9.07 | <= 15.00 | ok |
| `regions.sky.colour_delta_e` | 0.0076 | [0.0000, 4.00] | ok |
| `regions.peaks.mean_luma` | 154.41 | [147.10, 161.74] | ok |
| `regions.peaks.chroma` | 9.15 | [7.65, 10.65] | ok |
| `regions.peaks.colour_delta_e` | 0.0069 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 40.72 | [38.72, 42.72] | ok |
| `regions.ground.chroma` | 11.18 | [9.68, 12.68] | ok |
| `regions.ground.red_minus_green` | 4.04 | >= -3.00 | ok |
| `regions.ground.colour_delta_e` | 0.0039 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 97.68 | [75.00, 115.00] | ok |

</details>

<details><summary><code>season-winter</code>: 20/20</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0067 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0603 | <= 0.1200 | ok |
| `global.mean_luma` | 103.59 | [99.46, 107.72] | ok |
| `global.median_luma` | 103.76 | [99.80, 107.72] | ok |
| `global.p5_luma` | 73.34 | [70.50, 76.18] | ok |
| `global.p95_luma` | 139.39 | [133.54, 145.24] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.0891 | [0.0818, 0.0964] | ok |
| `global.chroma` | 6.41 | [5.51, 7.31] | ok |
| `global.noise` | 2.70 | [1.89, 3.53] | ok |
| `regions.sky.mean_luma` | 116.34 | [111.59, 121.09] | ok |
| `regions.sky.chroma` | 7.05 | <= 15.00 | ok |
| `regions.sky.colour_delta_e` | 0.0019 | [0.0000, 3.00] | ok |
| `regions.peaks.mean_luma` | 121.92 | [115.44, 128.38] | ok |
| `regions.peaks.chroma` | 7.49 | [5.99, 8.99] | ok |
| `regions.peaks.colour_delta_e` | 0.0042 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 79.40 | [74.29, 84.51] | ok |
| `regions.ground.chroma` | 6.08 | <= 12.00 | ok |
| `regions.ground.colour_delta_e` | 0.0039 | [0.0000, 3.00] | ok |

</details>

<details><summary><code>scatter-curves</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 103.36 | [96.78, 109.94] | ok |
| `global.median_luma` | 105.15 | [98.44, 111.86] | ok |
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

<details><summary><code>vista</code>: 23/23</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0054 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0207 | <= 0.1200 | ok |
| `global.mean_luma` | 111.41 | [107.26, 115.56] | ok |
| `global.median_luma` | 93.75 | [89.75, 97.79] | ok |
| `global.p5_luma` | 53.04 | [50.62, 55.46] | ok |
| `global.p95_luma` | 222.25 | [216.33, 228.17] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1971 | [0.1891, 0.2051] | ok |
| `global.chroma` | 14.38 | [13.34, 15.42] | ok |
| `global.noise` | 5.13 | [4.10, 6.16] | ok |
| `regions.sky.mean_luma` | 103.32 | [98.02, 108.62] | ok |
| `regions.sky.chroma` | 24.12 | [21.31, 26.93] | ok |
| `regions.sky.colour_delta_e` | 0.0031 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 276.46 | [255.00, 285.00] | ok |
| `regions.far_range.mean_luma` | 114.31 | [107.93, 120.69] | ok |
| `regions.far_range.chroma` | 8.65 | [7.15, 10.15] | ok |
| `regions.far_range.colour_delta_e` | 0.0080 | [0.0000, 4.00] | ok |
| `regions.near_slopes.mean_luma` | 79.82 | [74.97, 84.69] | ok |
| `regions.near_slopes.chroma` | 21.36 | [19.53, 23.19] | ok |
| `regions.near_slopes.colour_delta_e` | 0.0034 | [0.0000, 3.00] | ok |
| `regions.near_slopes.hue` | 102.35 | [90.00, 120.00] | ok |
| `relations[0] (far_range - near_slopes lab_b)` | -24.20 | <= -15.00 | ok |

</details>

<details><summary><code>vista-valley</code>: 29/29</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0042 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0166 | <= 0.1200 | ok |
| `global.mean_luma` | 115.67 | [111.46, 119.88] | ok |
| `global.median_luma` | 95.73 | [91.64, 99.82] | ok |
| `global.p5_luma` | 60.26 | [57.71, 62.81] | ok |
| `global.p95_luma` | 227.39 | [221.33, 233.45] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1924 | [0.1853, 0.1995] | ok |
| `global.chroma` | 21.58 | [20.00, 23.16] | ok |
| `global.noise` | 2.77 | [2.19, 3.36] | ok |
| `regions.sky.mean_luma` | 66.64 | [61.82, 71.44] | ok |
| `regions.sky.chroma` | 28.59 | [25.35, 31.83] | ok |
| `regions.sky.colour_delta_e` | 0.0025 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 274.00 | [255.00, 285.00] | ok |
| `regions.far_range.mean_luma` | 69.47 | [65.38, 73.56] | ok |
| `regions.far_range.chroma` | 10.26 | [8.17, 12.35] | ok |
| `regions.far_range.colour_delta_e` | 0.0050 | [0.0000, 4.00] | ok |
| `regions.far_range.hue` | 278.18 | [255.00, 290.00] | ok |
| `regions.valley_floor.mean_luma` | 91.69 | [86.30, 97.08] | ok |
| `regions.valley_floor.chroma` | 36.16 | [32.20, 40.12] | ok |
| `regions.valley_floor.colour_delta_e` | 0.0052 | [0.0000, 3.00] | ok |
| `regions.valley_floor.hue` | 97.55 | [85.00, 110.00] | ok |
| `regions.near_cloud.mean_luma` | 180.82 | [175.09, 186.57] | ok |
| `regions.near_cloud.chroma` | 7.34 | [5.74, 8.94] | ok |
| `regions.near_cloud.colour_delta_e` | 0.0048 | [0.0000, 4.00] | ok |
| `regions.cloud_specks.speckle` | 0.0002 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.0183 | <= 0.0500 | ok |
| `relations[0] (far_range - valley_floor lab_b)` | -44.98 | <= -30.00 | ok |

</details>

