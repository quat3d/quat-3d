### Look targets

Renderer `lavapipe`: each capture against `tests/looks/<scene>.json` (`scripts/look_targets.py`; bless: docs/DEVELOPMENT.md, "Look targets").

| Scene | Look | Checks | FLIP mean | Failed |
|---|---|---|---|---|
| `showcase-editor` | pass | 11/11 | 0.0071 | - |
| `editor-inspector` | pass | 11/11 | 0.0073 | - |
| `editor-renderer-console` | no target | 0/0 | - | - |
| `editor-physics` | no target | 0/0 | - | - |
| `editor-animation` | no target | 0/0 | - | - |
| `editor-behaviour-graph` | no target | 0/0 | - | - |
| `editor-grass` | no target | 0/0 | - | - |
| `editor-light-palette` | no target | 0/0 | - | - |
| `editor-build-dialog` | no target | 0/0 | - | - |
| `showcase` | pass | 11/11 | 0.0015 | - |
| `terrain` | pass | 11/11 | 0.0000 | - |
| `physics` | pass | 11/11 | 0.0000 | - |
| `cinematic` | pass | 27/27 | 0.0082 | - |
| `sunrise` | pass | 11/11 | 0.0019 | - |
| `noon` | pass | 11/11 | 0.0009 | - |
| `sunset` | pass | 11/11 | 0.0039 | - |
| `twilight` | pass | 15/15 | 0.0000 | - |
| `night` | pass | 12/12 | 0.0054 | - |
| `editor-time-of-day` | pass | 11/11 | 0.0077 | - |
| `showcase-hdri` | pass | 11/11 | 0.0031 | - |
| `mountain-forest` | pass | 12/12 | 0.0000 | - |
| `clouds-clear` | pass | 24/24 | 0.0000 | - |
| `clouds-cumulus` | pass | 24/24 | 0.0000 | - |
| `clouds-overcast` | pass | 21/21 | 0.0000 | - |
| `clouds-sunset` | pass | 24/24 | 0.0000 | - |
| `clouds-inside-layer` | pass | 19/19 | 0.0000 | - |
| `foggy-valley` | pass | 11/11 | 0.0159 | - |
| `vista-haze-noon` | pass | 26/26 | 0.0000 | - |
| `vista-haze-sunset` | pass | 30/30 | 0.0000 | - |
| `ocean-afternoon` | pass | 11/11 | 0.0000 | - |
| `ocean-buoyancy` | pass | 18/18 | 0.0000 | - |
| `ocean-coast` | pass | 11/11 | 0.0000 | - |
| `ocean-sunset` | pass | 11/11 | 0.0000 | - |
| `terrain-materials` | pass | 13/13 | 0.0000 | - |
| `terrain-forest` | pass | 11/11 | 0.0000 | - |
| `biome-forest` | pass | 11/11 | 0.0000 | - |
| `gi-room` | no target | 0/0 | - | - |
| `decals-courtyard` | pass | 38/38 | 0.0000 | - |
| `gi-room-off` | no target | 0/0 | - | - |
| `gi-room-media` | no target | 0/0 | - | - |
| `gi-room-media-off` | no target | 0/0 | - | - |
| `rain-third-person` | pass | 11/11 | 0.0000 | - |
| `rain-looking-down` | pass | 11/11 | 0.0000 | - |
| `snowfall` | pass | 21/21 | 0.0000 | - |
| `storm-lightning` | pass | 11/11 | 0.0267 | - |
| `procedural-village` | pass | 11/11 | 0.0000 | - |
| `horizon` | pass | 11/11 | 0.0000 | - |
| `terrain-edits` | pass | 11/11 | 0.0000 | - |
| `season-spring` | pass | 22/22 | 0.0000 | - |
| `season-summer` | pass | 23/23 | 0.0000 | - |
| `season-autumn` | pass | 22/22 | 0.0000 | - |
| `season-winter` | pass | 20/20 | 0.0113 | - |
| `follow-wall` | no target | 0/0 | - | - |
| `scatter-curves` | pass | 11/11 | 0.0017 | - |
| `morph-birds` | no target | 0/0 | - | - |
| `foliage-backlit` | pass | 11/11 | 0.0000 | - |
| `parallax-courtyard` | pass | 11/11 | 0.0059 | - |
| `parallax-courtyard-off` | pass | 11/11 | 0.0058 | - |
| `parallax-closeup` | pass | 11/11 | 0.0053 | - |
| `parallax-closeup-off` | pass | 11/11 | 0.0055 | - |
| `foliage-frontlit` | pass | 11/11 | 0.0000 | - |
| `vista` | pass | 23/23 | 0.0000 | - |
| `vista-valley` | pass | 29/29 | 0.0000 | - |

<details><summary><code>showcase-editor</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0071 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.1770 | <= 0.2500 | ok |
| `global.mean_luma` | 55.74 | [52.34, 59.08] | ok |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 107.14 | [99.49, 114.79] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1536 | [0.1320, 0.1746] | ok |
| `global.chroma` | 3.96 | [2.46, 5.46] | ok |
| `global.noise` | 8.68 | [6.25, 10.73] | ok |

</details>

<details><summary><code>editor-inspector</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0073 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.1976 | <= 0.2500 | ok |
| `global.mean_luma` | 58.54 | [54.98, 62.02] | ok |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 107.36 | [99.70, 115.00] | ok |
| `global.clipped` | 0.0022 | [-0.0078, 0.0122] | ok |
| `global.crushed` | 0.0020 | [-0.0080, 0.0120] | ok |
| `global.contrast` | 0.1609 | [0.1389, 0.1821] | ok |
| `global.chroma` | 4.45 | [2.95, 5.95] | ok |
| `global.noise` | 10.75 | [7.84, 13.34] | ok |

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
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 105.04 | [98.23, 111.85] | ok |
| `global.median_luma` | 120.01 | [112.27, 127.75] | ok |
| `global.p5_luma` | 63.46 | [59.46, 67.46] | ok |
| `global.p95_luma` | 123.61 | [115.81, 131.41] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0997 | [0.0882, 0.1112] | ok |
| `global.chroma` | 12.19 | [10.69, 13.69] | ok |
| `global.noise` | 2.75 | [1.88, 3.63] | ok |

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
| `reference.flip_mean` | 0.0077 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.1829 | <= 0.2500 | ok |
| `global.mean_luma` | 51.95 | [48.71, 55.11] | ok |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 129.80 | [120.67, 138.01] | ok |
| `global.clipped` | 0.0001 | [-0.0099, 0.0101] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1504 | [0.1295, 0.1705] | ok |
| `global.chroma` | 9.68 | [8.18, 11.18] | ok |
| `global.noise` | 10.26 | [7.46, 12.72] | ok |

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
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 106.95 | [101.50, 112.20] | ok |
| `global.median_luma` | 98.52 | [90.84, 106.20] | ok |
| `global.p5_luma` | 31.11 | [27.11, 35.11] | ok |
| `global.p95_luma` | 213.39 | [202.79, 223.99] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2322 | [0.2062, 0.2582] | ok |
| `global.chroma` | 27.84 | [25.78, 29.90] | ok |
| `global.noise` | 6.72 | [3.95, 9.49] | ok |
| `regions.snowcaps.near_white` | 0.4046 | [0.3046, 0.5046] | ok |

</details>

<details><summary><code>clouds-clear</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 107.18 | [103.05, 111.31] | ok |
| `global.median_luma` | 104.89 | [100.65, 109.13] | ok |
| `global.p5_luma` | 61.18 | [58.64, 63.72] | ok |
| `global.p95_luma` | 180.12 | [174.39, 185.85] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1469 | [0.1388, 0.1550] | ok |
| `global.chroma` | 27.17 | [25.46, 28.88] | ok |
| `global.noise` | 2.41 | [2.00, 2.83] | ok |
| `regions.zenith.mean_luma` | 74.15 | [70.02, 78.28] | ok |
| `regions.zenith.chroma` | 31.20 | [27.77, 34.63] | ok |
| `regions.zenith.colour_delta_e` | 0.0030 | [0.0000, 3.00] | ok |
| `regions.zenith.hue` | 274.47 | [260.00, 290.00] | ok |
| `regions.horizon.mean_luma` | 150.86 | [143.48, 158.24] | ok |
| `regions.horizon.chroma` | 25.38 | [23.63, 27.13] | ok |
| `regions.horizon.colour_delta_e` | 0.0039 | [0.0000, 3.00] | ok |
| `regions.horizon.hue` | 260.78 | [230.00, 270.00] | ok |
| `regions.ground.mean_luma` | 118.72 | [112.31, 125.13] | ok |
| `regions.ground.chroma` | 34.65 | [30.77, 38.53] | ok |
| `regions.ground.colour_delta_e` | 0.0046 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 120.55 | [100.00, 140.00] | ok |
| `relations[0] (horizon - zenith mean_luma)` | 76.71 | >= 50.00 | ok |

</details>

<details><summary><code>clouds-cumulus</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 106.55 | [102.41, 110.69] | ok |
| `global.median_luma` | 101.56 | [97.32, 105.80] | ok |
| `global.p5_luma` | 52.53 | [49.97, 55.09] | ok |
| `global.p95_luma` | 213.70 | [208.01, 219.39] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1832 | [0.1750, 0.1914] | ok |
| `global.chroma` | 23.67 | [21.99, 25.35] | ok |
| `global.noise` | 2.26 | [1.84, 2.69] | ok |
| `regions.zenith.mean_luma` | 62.89 | [58.75, 67.03] | ok |
| `regions.zenith.chroma` | 29.39 | [25.96, 32.82] | ok |
| `regions.zenith.colour_delta_e` | 0.0019 | [0.0000, 3.00] | ok |
| `regions.zenith.hue` | 274.53 | [260.00, 290.00] | ok |
| `regions.clouds.mean_luma` | 181.69 | [175.77, 187.61] | ok |
| `regions.clouds.chroma` | 9.86 | [7.78, 11.94] | ok |
| `regions.clouds.colour_delta_e` | 0.0052 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 112.26 | [105.77, 118.75] | ok |
| `regions.ground.chroma` | 36.12 | [32.12, 40.12] | ok |
| `regions.ground.colour_delta_e` | 0.0034 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 118.99 | [100.00, 140.00] | ok |
| `relations[0] (clouds - zenith mean_luma)` | 118.80 | >= 25.00 | ok |
| `relations[1] (zenith - clouds chroma)` | 19.53 | >= 8.00 | ok |

</details>

<details><summary><code>clouds-overcast</code>: 21/21</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 109.27 | [105.10, 113.44] | ok |
| `global.median_luma` | 114.70 | [110.87, 118.53] | ok |
| `global.p5_luma` | 38.78 | [36.38, 41.18] | ok |
| `global.p95_luma` | 182.98 | [176.26, 189.70] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2052 | [0.1938, 0.2166] | ok |
| `global.chroma` | 9.26 | [8.30, 10.23] | ok |
| `global.noise` | 1.30 | [0.9011, 1.70] | ok |
| `regions.clouds.mean_luma` | 175.76 | [167.44, 184.08] | ok |
| `regions.clouds.chroma` | 4.91 | [3.41, 6.41] | ok |
| `regions.clouds.colour_delta_e` | 0.0058 | [0.0000, 4.00] | ok |
| `regions.zenith.mean_luma` | 163.84 | [159.82, 167.86] | ok |
| `regions.zenith.chroma` | 3.35 | <= 8.00 | ok |
| `regions.zenith.colour_delta_e` | 0.0039 | [0.0000, 3.00] | ok |
| `regions.ground.mean_luma` | 54.16 | [50.70, 57.62] | ok |
| `regions.ground.chroma` | 26.20 | [24.32, 28.08] | ok |
| `regions.ground.colour_delta_e` | 0.0043 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 121.57 | [100.00, 130.00] | ok |

</details>

<details><summary><code>clouds-sunset</code>: 24/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 90.09 | [86.56, 93.62] | ok |
| `global.median_luma` | 77.18 | [73.21, 81.15] | ok |
| `global.p5_luma` | 45.42 | [43.02, 47.82] | ok |
| `global.p95_luma` | 185.83 | [179.77, 191.89] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1775 | [0.1635, 0.1915] | ok |
| `global.chroma` | 25.55 | [24.65, 26.45] | ok |
| `global.noise` | 1.61 | [1.30, 1.92] | ok |
| `regions.sky.mean_luma` | 74.26 | [68.74, 79.78] | ok |
| `regions.sky.chroma` | 18.99 | [16.99, 20.99] | ok |
| `regions.sky.colour_delta_e` | 0.0054 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 278.13 | [260.00, 290.00] | ok |
| `regions.lit_clouds.mean_luma` | 189.65 | [182.57, 196.73] | ok |
| `regions.lit_clouds.chroma` | 42.36 | [40.70, 44.02] | ok |
| `regions.lit_clouds.colour_delta_e` | 0.0039 | [0.0000, 4.00] | ok |
| `regions.lit_clouds.hue` | 61.39 | [20.00, 100.00] | ok |
| `regions.ground.mean_luma` | 49.48 | [47.48, 51.48] | ok |
| `regions.ground.chroma` | 27.92 | [26.42, 29.42] | ok |
| `regions.ground.colour_delta_e` | 0.0025 | [0.0000, 3.00] | ok |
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

<details><summary><code>vista-haze-noon</code>: 26/26</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 108.76 | [104.64, 112.88] | ok |
| `global.median_luma` | 86.40 | [82.38, 90.42] | ok |
| `global.p5_luma` | 63.39 | [60.47, 66.31] | ok |
| `global.p95_luma` | 185.07 | [179.69, 190.45] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1651 | [0.1591, 0.1711] | ok |
| `global.chroma` | 11.65 | [10.75, 12.55] | ok |
| `global.noise` | 1.25 | [0.9484, 1.55] | ok |
| `global.horizon_step` | 14.93 | <= 40.00 | ok |
| `regions.sky.mean_luma` | 113.30 | [108.76, 117.84] | ok |
| `regions.sky.chroma` | 13.35 | [11.15, 15.55] | ok |
| `regions.sky.colour_delta_e` | 0.0031 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 274.86 | [260.00, 290.00] | ok |
| `regions.far_haze.mean_luma` | 123.42 | [116.86, 129.98] | ok |
| `regions.far_haze.chroma` | 13.18 | [11.68, 14.68] | ok |
| `regions.far_haze.colour_delta_e` | 0.0066 | [0.0000, 3.00] | ok |
| `regions.far_haze.hue` | 264.95 | [245.00, 275.00] | ok |
| `regions.near_ground.mean_luma` | 74.14 | [69.14, 79.14] | ok |
| `regions.near_ground.chroma` | 15.76 | [14.26, 17.26] | ok |
| `regions.near_ground.colour_delta_e` | 0.0025 | [0.0000, 4.00] | ok |
| `regions.near_ground.hue` | 150.27 | [110.00, 165.00] | ok |
| `relations[0] (far_haze - near_ground lab_b)` | -20.49 | <= -15.00 | ok |
| `relations[1] (far_haze - near_ground mean_luma)` | 49.28 | >= 20.00 | ok |

</details>

<details><summary><code>vista-haze-sunset</code>: 30/30</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 93.98 | [90.46, 97.50] | ok |
| `global.median_luma` | 68.76 | [65.62, 71.90] | ok |
| `global.p5_luma` | 39.46 | [37.06, 41.86] | ok |
| `global.p95_luma` | 185.76 | [179.76, 191.76] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2010 | [0.1904, 0.2116] | ok |
| `global.chroma` | 26.07 | [25.17, 26.97] | ok |
| `global.noise` | 1.46 | [1.16, 1.76] | ok |
| `global.horizon_step` | 31.23 | <= 40.00 | ok |
| `regions.sky_sun.mean_luma` | 193.45 | [186.20, 200.70] | ok |
| `regions.sky_sun.chroma` | 40.90 | [39.01, 42.79] | ok |
| `regions.sky_sun.colour_delta_e` | 0.0018 | [0.0000, 4.00] | ok |
| `regions.sky_sun.hue` | 64.34 | [60.00, 95.00] | ok |
| `regions.far_haze.mean_luma` | 81.67 | [76.28, 87.06] | ok |
| `regions.far_haze.chroma` | 19.14 | [17.64, 20.64] | ok |
| `regions.far_haze.colour_delta_e` | 0.0041 | [0.0000, 4.00] | ok |
| `regions.far_haze.hue` | 64.47 | [45.00, 85.00] | ok |
| `regions.near_ground.mean_luma` | 44.71 | [41.84, 47.58] | ok |
| `regions.near_ground.chroma` | 21.57 | [20.07, 23.07] | ok |
| `regions.near_ground.colour_delta_e` | 0.0040 | [0.0000, 3.00] | ok |
| `regions.near_ground.hue` | 84.65 | [55.00, 95.00] | ok |
| `regions.near_clouds.mean_luma` | 125.53 | [120.34, 130.72] | ok |
| `regions.near_clouds.chroma` | 32.98 | [31.36, 34.60] | ok |
| `regions.near_clouds.colour_delta_e` | 0.0036 | [0.0000, 4.00] | ok |
| `regions.cloud_specks.speckle` | 0.0000 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.0000 | <= 0.0500 | ok |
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

<details><summary><code>ocean-coast</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 120.78 | [113.51, 128.05] | ok |
| `global.median_luma` | 94.59 | [88.34, 100.84] | ok |
| `global.p5_luma` | 68.02 | [63.59, 72.45] | ok |
| `global.p95_luma` | 245.70 | [233.60, 257.80] | ok |
| `global.clipped` | 0.0017 | [-0.0083, 0.0117] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2286 | [0.2089, 0.2483] | ok |
| `global.chroma` | 13.29 | [11.56, 15.02] | ok |
| `global.noise` | 7.60 | [5.99, 9.21] | ok |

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
| `global.mean_luma` | 107.57 | [100.75, 114.39] | ok |
| `global.median_luma` | 105.40 | [98.48, 112.32] | ok |
| `global.p5_luma` | 26.36 | [22.36, 30.36] | ok |
| `global.p95_luma` | 205.12 | [194.42, 215.82] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1902 | [0.1703, 0.2101] | ok |
| `global.chroma` | 17.46 | [15.22, 19.70] | ok |
| `global.noise` | 4.90 | [3.56, 6.24] | ok |
| `regions.cloud_specks.speckle` | 0.0000 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.0000 | <= 0.0500 | ok |

</details>

<details><summary><code>terrain-forest</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 113.95 | [107.03, 120.87] | ok |
| `global.median_luma` | 110.23 | [102.36, 118.10] | ok |
| `global.p5_luma` | 46.31 | [42.31, 50.31] | ok |
| `global.p95_luma` | 240.84 | [230.87, 250.81] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1915 | [0.1723, 0.2107] | ok |
| `global.chroma` | 23.35 | [20.75, 25.95] | ok |
| `global.noise` | 11.21 | [8.20, 14.22] | ok |

</details>

<details><summary><code>biome-forest</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 121.40 | [114.12, 128.68] | ok |
| `global.median_luma` | 105.65 | [98.44, 112.86] | ok |
| `global.p5_luma` | 33.84 | [29.84, 37.84] | ok |
| `global.p95_luma` | 242.84 | [230.94, 254.74] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2623 | [0.2387, 0.2859] | ok |
| `global.chroma` | 19.72 | [17.72, 21.72] | ok |
| `global.noise` | 6.59 | [4.69, 8.49] | ok |

</details>

<details><summary><code>decals-courtyard</code>: 38/38</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 113.93 | [106.68, 121.18] | ok |
| `global.median_luma` | 87.63 | [81.55, 93.71] | ok |
| `global.p5_luma` | 84.63 | [78.70, 90.56] | ok |
| `global.p95_luma` | 187.08 | [176.58, 197.58] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1682 | [0.1527, 0.1837] | ok |
| `global.chroma` | 7.86 | [6.36, 9.36] | ok |
| `global.noise` | 3.11 | [2.43, 3.78] | ok |
| `regions.moss.mean_luma` | 73.14 | [69.47, 76.81] | ok |
| `regions.moss.colour_delta_e` | 0.0039 | [0.0000, 4.00] | ok |
| `regions.moss.hue` | 123.82 | [110.00, 145.00] | ok |
| `regions.wall.mean_luma` | 152.40 | [144.90, 159.90] | ok |
| `regions.wall.colour_delta_e` | 0.0045 | [0.0000, 3.00] | ok |
| `regions.grate.mean_luma` | 45.15 | [42.25, 48.05] | ok |
| `regions.grate.colour_delta_e` | 0.0031 | [0.0000, 4.00] | ok |
| `regions.oil.mean_luma` | 65.16 | [61.54, 68.78] | ok |
| `regions.oil.colour_delta_e` | 0.0049 | [0.0000, 4.00] | ok |
| `regions.crate_side.mean_luma` | 88.79 | [83.91, 93.67] | ok |
| `regions.crate_side.chroma` | 34.06 | >= 25.00 | ok |
| `regions.crate_side.colour_delta_e` | 0.0053 | [0.0000, 3.00] | ok |
| `regions.arrow_head.mean_luma` | 203.29 | [194.69, 211.89] | ok |
| `regions.arrow_head.colour_delta_e` | 0.0034 | [0.0000, 3.00] | ok |
| `regions.arrow_shaft.mean_luma` | 187.97 | [179.89, 196.05] | ok |
| `regions.arrow_shaft.colour_delta_e` | 0.0037 | [0.0000, 3.00] | ok |
| `regions.crack.mean_luma` | 70.51 | [66.49, 74.53] | ok |
| `regions.crack.colour_delta_e` | 0.0033 | [0.0000, 4.00] | ok |
| `regions.floor.mean_luma` | 95.13 | [90.30, 99.96] | ok |
| `regions.floor.colour_delta_e` | 0.0061 | [0.0000, 3.00] | ok |
| `relations[0] (moss - wall chroma)` | 13.48 | >= 10.00 | ok |
| `relations[1] (floor - grate mean_luma)` | 49.98 | >= 30.00 | ok |
| `relations[2] (floor - oil mean_luma)` | 29.97 | >= 18.00 | ok |
| `relations[3] (crate_side - oil mean_luma)` | 23.63 | >= 20.00 | ok |
| `relations[4] (arrow_head - floor mean_luma)` | 108.16 | >= 60.00 | ok |
| `relations[5] (arrow_shaft - floor mean_luma)` | 92.84 | >= 55.00 | ok |
| `relations[6] (floor - crack mean_luma)` | 24.62 | >= 12.00 | ok |

</details>

<details><summary><code>rain-third-person</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 120.57 | [113.41, 127.73] | ok |
| `global.median_luma` | 87.99 | [81.47, 94.51] | ok |
| `global.p5_luma` | 42.47 | [38.47, 46.47] | ok |
| `global.p95_luma` | 237.63 | [226.53, 248.73] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2976 | [0.2761, 0.3191] | ok |
| `global.chroma` | 10.26 | [8.76, 11.76] | ok |
| `global.noise` | 5.43 | [4.37, 6.49] | ok |

</details>

<details><summary><code>rain-looking-down</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 107.41 | [100.37, 114.45] | ok |
| `global.median_luma` | 98.46 | [91.75, 105.17] | ok |
| `global.p5_luma` | 70.01 | [65.00, 75.02] | ok |
| `global.p95_luma` | 170.35 | [160.39, 180.31] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1293 | [0.1170, 0.1416] | ok |
| `global.chroma` | 13.04 | [11.54, 14.54] | ok |
| `global.noise` | 5.33 | [4.14, 6.52] | ok |

</details>

<details><summary><code>snowfall</code>: 21/21</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 103.65 | [99.53, 107.77] | ok |
| `global.median_luma` | 110.43 | [105.48, 115.38] | ok |
| `global.p5_luma` | 29.07 | [26.67, 31.47] | ok |
| `global.p95_luma` | 129.42 | [124.18, 134.66] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1066 | [0.0956, 0.1176] | ok |
| `global.chroma` | 3.06 | [2.16, 3.96] | ok |
| `global.noise` | 2.28 | [1.74, 2.82] | ok |
| `regions.sky.mean_luma` | 116.03 | [111.28, 120.78] | ok |
| `regions.sky.chroma` | 1.96 | <= 8.00 | ok |
| `regions.sky.colour_delta_e` | 0.0056 | [0.0000, 3.00] | ok |
| `regions.snow.mean_luma` | 111.59 | [104.72, 118.46] | ok |
| `regions.snow.chroma` | 0.7867 | <= 12.00 | ok |
| `regions.snow.colour_delta_e` | 0.0081 | [0.0000, 3.00] | ok |
| `regions.porch_floor.mean_luma` | 37.76 | [35.76, 39.76] | ok |
| `regions.porch_floor.chroma` | 17.50 | [16.00, 19.00] | ok |
| `regions.porch_floor.colour_delta_e` | 0.0029 | [0.0000, 5.00] | ok |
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

<details><summary><code>horizon</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 107.04 | [100.30, 113.78] | ok |
| `global.median_luma` | 98.23 | [91.25, 105.21] | ok |
| `global.p5_luma` | 45.51 | [41.51, 49.51] | ok |
| `global.p95_luma` | 219.90 | [210.14, 229.66] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1834 | [0.1668, 0.2000] | ok |
| `global.chroma` | 16.08 | [14.34, 17.82] | ok |
| `global.noise` | 7.22 | [5.15, 9.29] | ok |

</details>

<details><summary><code>terrain-edits</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 109.94 | [103.29, 116.59] | ok |
| `global.median_luma` | 104.40 | [97.58, 111.22] | ok |
| `global.p5_luma` | 41.48 | [37.48, 45.48] | ok |
| `global.p95_luma` | 225.96 | [215.66, 236.26] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1890 | [0.1704, 0.2076] | ok |
| `global.chroma` | 29.51 | [26.34, 32.68] | ok |
| `global.noise` | 9.26 | [5.58, 12.94] | ok |

</details>

<details><summary><code>season-spring</code>: 22/22</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 125.98 | [121.86, 130.10] | ok |
| `global.median_luma` | 93.36 | [89.50, 97.22] | ok |
| `global.p5_luma` | 32.25 | [29.85, 34.65] | ok |
| `global.p95_luma` | 234.77 | [227.63, 241.91] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.3255 | [0.3091, 0.3419] | ok |
| `global.chroma` | 9.05 | [8.15, 9.95] | ok |
| `global.noise` | 3.53 | [2.69, 4.37] | ok |
| `regions.sky.mean_luma` | 230.64 | [222.46, 238.82] | ok |
| `regions.sky.chroma` | 4.58 | [3.08, 6.08] | ok |
| `regions.sky.colour_delta_e` | 0.0047 | [0.0000, 4.00] | ok |
| `regions.peaks.mean_luma` | 94.78 | [88.77, 100.79] | ok |
| `regions.peaks.chroma` | 3.18 | [1.68, 4.68] | ok |
| `regions.peaks.colour_delta_e` | 0.0045 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 62.00 | [59.71, 64.29] | ok |
| `regions.ground.chroma` | 18.57 | [16.44, 20.70] | ok |
| `regions.ground.colour_delta_e` | 0.0047 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 120.92 | [110.00, 145.00] | ok |
| `relations[0] (peaks / ground mean_luma)` | 1.53 | >= 1.20 | ok |

</details>

<details><summary><code>season-summer</code>: 23/23</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 102.85 | [98.90, 106.80] | ok |
| `global.median_luma` | 107.27 | [102.84, 111.70] | ok |
| `global.p5_luma` | 46.83 | [44.43, 49.23] | ok |
| `global.p95_luma` | 159.83 | [153.96, 165.70] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1423 | [0.1307, 0.1539] | ok |
| `global.chroma` | 27.92 | [26.59, 29.25] | ok |
| `global.noise` | 4.88 | [3.70, 6.06] | ok |
| `regions.sky.mean_luma` | 113.20 | [107.01, 119.39] | ok |
| `regions.sky.chroma` | 36.73 | [33.78, 39.68] | ok |
| `regions.sky.colour_delta_e` | 0.0024 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 274.08 | [245.00, 275.00] | ok |
| `regions.peaks.mean_luma` | 127.73 | [121.18, 134.28] | ok |
| `regions.peaks.chroma` | 14.72 | [13.22, 16.22] | ok |
| `regions.peaks.colour_delta_e` | 0.0068 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 63.60 | [60.78, 66.42] | ok |
| `regions.ground.chroma` | 31.06 | [28.46, 33.66] | ok |
| `regions.ground.colour_delta_e` | 0.0038 | [0.0000, 3.00] | ok |
| `regions.ground.hue` | 118.36 | [100.00, 135.00] | ok |
| `relations[0] (peaks - ground mean_luma)` | 64.12 | >= 60.00 | ok |

</details>

<details><summary><code>season-autumn</code>: 22/22</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 102.82 | [98.99, 106.65] | ok |
| `global.median_luma` | 109.19 | [104.82, 113.56] | ok |
| `global.p5_luma` | 20.70 | [18.30, 23.10] | ok |
| `global.p95_luma` | 172.83 | [166.77, 178.89] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2043 | [0.1901, 0.2185] | ok |
| `global.chroma` | 9.15 | [8.25, 10.05] | ok |
| `global.noise` | 2.12 | [1.40, 2.83] | ok |
| `regions.sky.mean_luma` | 116.99 | [111.85, 122.13] | ok |
| `regions.sky.chroma` | 9.07 | <= 15.00 | ok |
| `regions.sky.colour_delta_e` | 0.0067 | [0.0000, 4.00] | ok |
| `regions.peaks.mean_luma` | 154.54 | [147.22, 161.86] | ok |
| `regions.peaks.chroma` | 9.16 | [7.66, 10.66] | ok |
| `regions.peaks.colour_delta_e` | 0.0076 | [0.0000, 4.00] | ok |
| `regions.ground.mean_luma` | 40.20 | [38.20, 42.20] | ok |
| `regions.ground.chroma` | 10.98 | [9.48, 12.48] | ok |
| `regions.ground.red_minus_green` | 2.21 | >= -3.00 | ok |
| `regions.ground.colour_delta_e` | 0.0078 | [0.0000, 3.00] | ok |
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

<details><summary><code>foliage-backlit</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 115.67 | [108.96, 122.38] | ok |
| `global.median_luma` | 125.25 | [117.17, 133.33] | ok |
| `global.p5_luma` | 24.86 | [20.86, 28.86] | ok |
| `global.p95_luma` | 239.17 | [227.17, 251.17] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2803 | [0.2511, 0.3095] | ok |
| `global.chroma` | 23.49 | [21.80, 25.18] | ok |
| `global.noise` | 4.33 | [3.14, 5.52] | ok |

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

<details><summary><code>foliage-frontlit</code>: 11/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0300 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.2500 | ok |
| `global.mean_luma` | 108.37 | [101.67, 115.07] | ok |
| `global.median_luma` | 98.46 | [91.80, 105.12] | ok |
| `global.p5_luma` | 33.08 | [29.08, 37.08] | ok |
| `global.p95_luma` | 223.12 | [211.82, 234.42] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2032 | [0.1826, 0.2238] | ok |
| `global.chroma` | 29.32 | [26.67, 31.97] | ok |
| `global.noise` | 5.12 | [3.49, 6.75] | ok |

</details>

<details><summary><code>vista</code>: 23/23</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 111.56 | [107.41, 115.71] | ok |
| `global.median_luma` | 92.99 | [88.97, 97.01] | ok |
| `global.p5_luma` | 54.11 | [51.69, 56.53] | ok |
| `global.p95_luma` | 223.40 | [217.48, 229.32] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2009 | [0.1929, 0.2089] | ok |
| `global.chroma` | 14.51 | [13.47, 15.55] | ok |
| `global.noise` | 5.03 | [4.00, 6.06] | ok |
| `regions.sky.mean_luma` | 104.69 | [99.39, 109.99] | ok |
| `regions.sky.chroma` | 24.23 | [21.42, 27.04] | ok |
| `regions.sky.colour_delta_e` | 0.0035 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 276.46 | [255.00, 285.00] | ok |
| `regions.far_range.mean_luma` | 115.58 | [109.20, 121.96] | ok |
| `regions.far_range.chroma` | 8.96 | [7.46, 10.46] | ok |
| `regions.far_range.colour_delta_e` | 0.0071 | [0.0000, 4.00] | ok |
| `regions.near_slopes.mean_luma` | 76.32 | [71.46, 81.18] | ok |
| `regions.near_slopes.chroma` | 21.10 | [19.27, 22.93] | ok |
| `regions.near_slopes.colour_delta_e` | 0.0035 | [0.0000, 3.00] | ok |
| `regions.near_slopes.hue` | 126.96 | [100.00, 140.00] | ok |
| `relations[0] (far_range - near_slopes lab_b)` | -20.53 | <= -15.00 | ok |

</details>

<details><summary><code>vista-valley</code>: 29/29</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.0000 | <= 0.0150 | ok |
| `reference.flip_p99` | 0.0000 | <= 0.1200 | ok |
| `global.mean_luma` | 116.11 | [111.90, 120.32] | ok |
| `global.median_luma` | 93.69 | [89.60, 97.78] | ok |
| `global.p5_luma` | 61.93 | [59.38, 64.48] | ok |
| `global.p95_luma` | 229.19 | [223.13, 235.25] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1975 | [0.1904, 0.2046] | ok |
| `global.chroma` | 20.88 | [19.30, 22.46] | ok |
| `global.noise` | 2.71 | [2.12, 3.30] | ok |
| `regions.sky.mean_luma` | 68.83 | [64.02, 73.64] | ok |
| `regions.sky.chroma` | 28.90 | [25.66, 32.14] | ok |
| `regions.sky.colour_delta_e` | 0.0041 | [0.0000, 3.00] | ok |
| `regions.sky.hue` | 273.98 | [255.00, 285.00] | ok |
| `regions.far_range.mean_luma` | 72.13 | [68.04, 76.22] | ok |
| `regions.far_range.chroma` | 10.35 | [8.26, 12.44] | ok |
| `regions.far_range.colour_delta_e` | 0.0024 | [0.0000, 4.00] | ok |
| `regions.far_range.hue` | 276.37 | [255.00, 290.00] | ok |
| `regions.valley_floor.mean_luma` | 88.83 | [83.44, 94.22] | ok |
| `regions.valley_floor.chroma` | 34.56 | [30.60, 38.52] | ok |
| `regions.valley_floor.colour_delta_e` | 0.0029 | [0.0000, 3.00] | ok |
| `regions.valley_floor.hue` | 112.63 | [100.00, 140.00] | ok |
| `regions.near_cloud.mean_luma` | 184.08 | [178.34, 189.82] | ok |
| `regions.near_cloud.chroma` | 7.36 | [5.76, 8.96] | ok |
| `regions.near_cloud.colour_delta_e` | 0.0040 | [0.0000, 4.00] | ok |
| `regions.cloud_specks.speckle` | 0.0000 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.0000 | <= 0.0500 | ok |
| `relations[0] (far_range - valley_floor lab_b)` | -41.13 | <= -30.00 | ok |

</details>

