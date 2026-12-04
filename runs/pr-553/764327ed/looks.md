### Look targets

Renderer `lavapipe`: each capture against `tests/looks/<scene>.json` (`scripts/look_targets.py`; bless: docs/DEVELOPMENT.md, "Look targets").

| Scene | Look | Checks | FLIP mean | Failed |
|---|---|---|---|---|
| `showcase-editor` | **FAIL** | 6/11 | 0.1417 | reference.flip_mean 0.1417 outside <= 0.0300; reference.flip_p99 0.4843 outside <= 0.2500; global.mean_luma 55.71 outside [64.79, 71.53]; global.p95_luma 107.14 outside [136.34, 151.64]; global.contrast 0.1533 outside [0.1959, 0.2385] |
| `editor-inspector` | **FAIL** | 6/11 | 0.1417 | reference.flip_mean 0.1417 outside <= 0.0300; reference.flip_p99 0.4840 outside <= 0.2500; global.mean_luma 58.50 outside [67.42, 74.46]; global.p95_luma 107.35 outside [136.49, 151.79]; global.contrast 0.1605 outside [0.1982, 0.2414] |
| `showcase` | **FAIL** | 4/11 | 0.4025 | reference.flip_mean 0.4025 outside <= 0.0300; reference.flip_p99 0.4872 outside <= 0.2500; global.mean_luma 104.82 outside [133.95, 147.75]; global.median_luma 105.94 outside [135.95, 149.65]; global.p5_luma 88.04 outside [116.09, 127.29]; global.p95_luma 115.68 outside [145.53, 160.85]; global.contrast 0.0501 outside [0.0515, 0.0715] |
| `terrain` | **FAIL** | 4/11 | 0.3988 | reference.flip_mean 0.3988 outside <= 0.0300; reference.flip_p99 0.4944 outside <= 0.2500; global.mean_luma 105.07 outside [132.00, 145.62]; global.median_luma 119.01 outside [149.06, 164.54]; global.p5_luma 63.18 outside [79.33, 87.33]; global.p95_luma 122.48 outside [152.43, 168.03]; global.contrast 0.0942 outside [0.1072, 0.1302] |
| `physics` | **FAIL** | 5/11 | 0.4096 | reference.flip_mean 0.4096 outside <= 0.0300; reference.flip_p99 0.4915 outside <= 0.2500; global.mean_luma 106.16 outside [135.18, 148.62]; global.median_luma 109.46 outside [139.75, 153.83]; global.p5_luma 72.24 outside [97.51, 106.63]; global.p95_luma 144.58 outside [173.47, 188.39] |
| `cinematic` | **FAIL** | 10/27 | 0.3252 | reference.flip_mean 0.3252 outside <= 0.0150; reference.flip_p99 0.5204 outside <= 0.1200; global.mean_luma 100.37 outside [113.61, 120.55]; global.median_luma 66.98 outside [88.27, 93.53]; global.clipped 0.0000 outside [0.0062, 0.0182]; global.chroma 20.39 outside [15.70, 17.50]; regions.sun.mean_luma 167.95 outside [183.34, 199.64]; regions.sun.chroma 14.23 outside [8.62, 11.62]; regions.sun.colour_delta_e 7.40 outside [0.0000, 3.00]; regions.sky.mean_luma 99.95 outside [118.60, 128.52]; regions.sky.chroma 19.20 outside [11.45, 14.45]; regions.sky.colour_delta_e 9.60 outside [0.0000, 4.00]; regions.treeline.mean_luma 163.45 outside [174.86, 189.96]; regions.treeline.chroma 11.88 outside [6.29, 9.29]; regions.treeline.colour_delta_e 5.92 outside [0.0000, 4.00]; regions.foreground.mean_luma 47.43 outside [53.93, 57.95]; regions.foreground.chroma 25.62 outside [20.80, 24.54] |
| `sunrise` | **FAIL** | 5/11 | 0.4236 | reference.flip_mean 0.4236 outside <= 0.0300; reference.flip_p99 0.6094 outside <= 0.2500; global.mean_luma 85.96 outside [111.52, 123.64]; global.median_luma 91.21 outside [118.65, 130.31]; global.p5_luma 40.61 outside [62.26, 71.98]; global.p95_luma 147.73 outside [169.86, 189.26] |
| `noon` | **FAIL** | 4/11 | 0.4005 | reference.flip_mean 0.4005 outside <= 0.0300; reference.flip_p99 0.4865 outside <= 0.2500; global.mean_luma 101.93 outside [130.69, 144.51]; global.median_luma 103.01 outside [132.90, 146.70]; global.p5_luma 85.82 outside [113.47, 124.77]; global.p95_luma 111.44 outside [141.11, 156.23]; global.contrast 0.0487 outside [0.0507, 0.0707] |
| `sunset` | **FAIL** | 5/11 | 0.4351 | reference.flip_mean 0.4351 outside <= 0.0300; reference.flip_p99 0.7220 outside <= 0.2500; global.mean_luma 89.57 outside [114.65, 127.09]; global.median_luma 84.72 outside [111.62, 122.64]; global.p5_luma 44.40 outside [65.72, 75.22]; global.p95_luma 184.61 outside [205.44, 228.64] |
| `twilight` | **FAIL** | 9/15 | 0.3719 | reference.flip_mean 0.3719 outside <= 0.0300; reference.flip_p99 0.6066 outside <= 0.2500; global.mean_luma 43.79 outside [64.19, 70.97]; global.median_luma 31.58 outside [51.64, 57.24]; global.p5_luma 22.43 outside [37.44, 45.44]; global.p95_luma 106.87 outside [136.34, 150.42] |
| `night` | **FAIL** | 6/12 | 0.1574 | reference.flip_mean 0.1574 outside <= 0.0300; reference.flip_p99 0.3726 outside <= 0.2500; global.mean_luma 15.88 outside [24.14, 27.14]; global.p95_luma 43.00 outside [67.00, 75.00]; global.crushed 0.3320 outside [0.3402, 0.5722]; global.contrast 0.0674 outside [0.1047, 0.1259] |
| `editor-time-of-day` | **FAIL** | 6/11 | 0.1525 | reference.flip_mean 0.1525 outside <= 0.0300; reference.flip_p99 0.6819 outside <= 0.2500; global.mean_luma 51.91 outside [59.51, 65.91]; global.p95_luma 129.34 outside [144.75, 162.09]; global.contrast 0.1500 outside [0.1758, 0.2168] |
| `showcase-hdri` | **FAIL** | 3/11 | 0.3443 | reference.flip_mean 0.3443 outside <= 0.0300; reference.flip_p99 0.5014 outside <= 0.2500; global.mean_luma 106.83 outside [129.16, 142.76]; global.median_luma 143.31 outside [171.09, 189.09]; global.p5_luma 17.23 outside [21.43, 29.43]; global.p95_luma 147.10 outside [174.07, 192.39]; global.contrast 0.2043 outside [0.2222, 0.2716]; global.chroma 10.10 outside [6.70, 9.70] |
| `mountain-forest` | **FAIL** | 3/12 | 0.3803 | reference.flip_mean 0.3803 outside <= 0.0300; reference.flip_p99 0.5689 outside <= 0.2500; global.mean_luma 106.88 outside [125.90, 135.18]; global.median_luma 98.15 outside [124.74, 140.10]; global.p5_luma 31.46 outside [23.11, 31.11]; global.p95_luma 212.68 outside [228.37, 249.57]; global.contrast 0.2305 outside [0.2391, 0.2911]; global.chroma 28.05 outside [21.35, 25.47]; regions.snowcaps.near_white 0.4040 outside [0.1870, 0.3870] |
| `clouds-clear` | **FAIL** | 10/24 | 0.4477 | reference.flip_mean 0.4477 outside <= 0.0150; reference.flip_p99 0.5486 outside <= 0.1200; global.mean_luma 107.30 outside [134.86, 143.12]; global.median_luma 105.18 outside [136.65, 145.13]; global.p5_luma 60.32 outside [81.07, 86.15]; global.p95_luma 178.41 outside [198.17, 209.63]; regions.zenith.mean_luma 73.22 outside [97.18, 105.44]; regions.zenith.colour_delta_e 10.04 outside [0.0000, 3.00]; regions.horizon.mean_luma 149.29 outside [175.52, 190.28]; regions.horizon.chroma 25.25 outside [15.98, 19.48]; regions.horizon.colour_delta_e 11.05 outside [0.0000, 3.00]; regions.horizon.hue 260.78 outside [230.00, 260.00]; regions.ground.mean_luma 122.64 outside [153.11, 165.93]; regions.ground.colour_delta_e 12.69 outside [0.0000, 3.00] |
| `clouds-cumulus` | **FAIL** | 10/24 | 0.4267 | reference.flip_mean 0.4267 outside <= 0.0150; reference.flip_p99 0.5516 outside <= 0.1200; global.mean_luma 106.66 outside [131.48, 139.76]; global.median_luma 102.74 outside [134.02, 142.50]; global.p5_luma 51.53 outside [67.90, 73.02]; global.p95_luma 211.70 outside [214.38, 225.76]; global.chroma 23.92 outside [24.13, 27.49]; regions.zenith.mean_luma 62.11 outside [81.69, 89.97]; regions.zenith.chroma 29.25 outside [30.56, 37.42]; regions.zenith.colour_delta_e 8.06 outside [0.0000, 3.00]; regions.clouds.mean_luma 180.15 outside [186.90, 198.74]; regions.clouds.colour_delta_e 4.27 outside [0.0000, 4.00]; regions.ground.mean_luma 116.24 outside [146.38, 159.36]; regions.ground.colour_delta_e 13.18 outside [0.0000, 3.00] |
| `clouds-overcast` | **FAIL** | 5/21 | 0.3467 | reference.flip_mean 0.3467 outside <= 0.0150; reference.flip_p99 0.4582 outside <= 0.1200; global.mean_luma 109.29 outside [133.50, 141.84]; global.median_luma 113.70 outside [147.80, 155.46]; global.p5_luma 37.85 outside [59.67, 64.47]; global.p95_luma 181.91 outside [199.77, 213.21]; global.contrast 0.2000 outside [0.2057, 0.2285]; global.chroma 9.28 outside [7.04, 8.97]; regions.clouds.mean_luma 174.38 outside [193.63, 210.27]; regions.clouds.chroma 4.89 outside [1.42, 4.42]; regions.clouds.colour_delta_e 7.46 outside [0.0000, 4.00]; regions.zenith.mean_luma 162.55 outside [190.73, 198.77]; regions.zenith.colour_delta_e 8.96 outside [0.0000, 3.00]; regions.ground.mean_luma 57.66 outside [72.16, 79.08]; regions.ground.chroma 26.33 outside [21.92, 25.68]; regions.ground.colour_delta_e 6.02 outside [0.0000, 3.00] |
| `clouds-sunset` | **FAIL** | 8/24 | 0.3735 | reference.flip_mean 0.3735 outside <= 0.0150; reference.flip_p99 0.6883 outside <= 0.1200; global.mean_luma 90.23 outside [111.21, 118.27]; global.median_luma 76.26 outside [103.87, 111.81]; global.p5_luma 45.34 outside [53.02, 57.82]; global.p95_luma 185.18 outside [211.98, 224.10]; global.contrast 0.1740 outside [0.1941, 0.2221]; global.chroma 26.37 outside [24.41, 26.21]; regions.sky.mean_luma 73.43 outside [98.78, 109.82]; regions.sky.colour_delta_e 11.06 outside [0.0000, 3.00]; regions.lit_clouds.mean_luma 189.13 outside [216.06, 230.22]; regions.lit_clouds.chroma 42.72 outside [37.18, 40.50]; regions.lit_clouds.colour_delta_e 18.74 outside [0.0000, 4.00]; regions.ground.mean_luma 52.48 outside [58.31, 62.31]; regions.ground.colour_delta_e 4.75 outside [0.0000, 3.00]; relations[1] (sky - ground mean_luma) 20.94 outside >= 30.00 |
| `clouds-inside-layer` | **FAIL** | 8/19 | 0.3924 | reference.flip_mean 0.3924 outside <= 0.0150; reference.flip_p99 0.4127 outside <= 0.1200; global.mean_luma 104.00 outside [135.16, 143.52]; global.median_luma 110.71 outside [143.87, 152.71]; global.p5_luma 57.16 outside [83.39, 88.79]; global.p95_luma 132.91 outside [165.60, 175.94]; global.contrast 0.0992 outside [0.1063, 0.1183]; regions.above.mean_luma 74.01 outside [100.74, 109.76]; regions.above.colour_delta_e 11.17 outside [0.0000, 3.00]; regions.deck.mean_luma 129.43 outside [161.32, 173.62]; regions.deck.colour_delta_e 12.52 outside [0.0000, 3.00] |
| `foggy-valley` | **FAIL** | 3/11 | 0.3546 | reference.flip_mean 0.3546 outside <= 0.0300; reference.flip_p99 0.4822 outside <= 0.2500; global.mean_luma 105.56 outside [127.21, 140.73]; global.median_luma 111.49 outside [141.61, 156.05]; global.p5_luma 33.25 outside [37.83, 45.83]; global.p95_luma 188.92 outside [198.50, 220.70]; global.contrast 0.1879 outside [0.1910, 0.2380]; global.chroma 12.57 outside [8.55, 11.55] |
| `vista-haze-noon` | **FAIL** | 13/26 | 0.3988 | reference.flip_mean 0.3988 outside <= 0.0150; reference.flip_p99 0.5101 outside <= 0.1200; global.mean_luma 108.87 outside [136.25, 144.49]; global.median_luma 87.16 outside [116.64, 124.68]; global.p5_luma 62.32 outside [84.96, 90.80]; global.p95_luma 183.00 outside [201.63, 212.39]; regions.sky.mean_luma 111.90 outside [133.36, 142.44]; regions.sky.chroma 13.26 outside [13.28, 17.68]; regions.sky.colour_delta_e 10.19 outside [0.0000, 3.00]; regions.far_haze.mean_luma 121.97 outside [150.18, 163.30]; regions.far_haze.colour_delta_e 12.24 outside [0.0000, 3.00]; regions.near_ground.mean_luma 76.90 outside [103.42, 113.42]; regions.near_ground.colour_delta_e 11.44 outside [0.0000, 4.00] |
| `vista-haze-sunset` | **FAIL** | 10/30 | 0.3861 | reference.flip_mean 0.3861 outside <= 0.0150; reference.flip_p99 0.6010 outside <= 0.1200; global.mean_luma 94.04 outside [115.97, 123.01]; global.median_luma 68.42 outside [93.48, 99.76]; global.p5_luma 41.45 outside [50.77, 55.57]; global.p95_luma 185.55 outside [207.68, 219.68]; global.contrast 0.1974 outside [0.2095, 0.2307]; global.chroma 27.01 outside [22.67, 24.47]; regions.sky_sun.mean_luma 192.99 outside [217.76, 232.26]; regions.sky_sun.chroma 41.26 outside [28.11, 31.89]; regions.sky_sun.colour_delta_e 16.01 outside [0.0000, 4.00]; regions.far_haze.mean_luma 80.93 outside [105.32, 116.10]; regions.far_haze.colour_delta_e 10.88 outside [0.0000, 4.00]; regions.near_ground.mean_luma 46.50 outside [56.89, 62.63]; regions.near_ground.chroma 23.85 outside [19.03, 22.03]; regions.near_ground.colour_delta_e 5.29 outside [0.0000, 3.00]; regions.near_clouds.mean_luma 124.49 outside [151.71, 162.09]; regions.near_clouds.chroma 32.94 outside [28.02, 31.26]; regions.near_clouds.colour_delta_e 12.23 outside [0.0000, 4.00]; regions.cloud_specks.flip_p99 0.4842 outside <= 0.0500 |
| `ocean-afternoon` | **FAIL** | 6/11 | 0.3587 | reference.flip_mean 0.3587 outside <= 0.0300; reference.flip_p99 0.4849 outside <= 0.2500; global.mean_luma 110.07 outside [127.77, 141.23]; global.median_luma 102.80 outside [131.48, 145.96]; global.p5_luma 27.13 outside [27.56, 35.56] |
| `ocean-buoyancy` | **FAIL** | 10/18 | 0.3671 | reference.flip_mean 0.3671 outside <= 0.0300; reference.flip_p99 0.5477 outside <= 0.2500; global.mean_luma 122.07 outside [133.56, 147.64]; global.median_luma 96.96 outside [125.00, 138.08]; regions.barge.mean_luma 104.43 outside [123.41, 143.41]; regions.barge.colour_delta_e 10.96 outside [0.0000, 8.00]; regions.sea.mean_luma 57.67 outside [61.95, 81.95]; regions.sea.chroma 26.80 outside [27.73, 39.73] |
| `ocean-coast` | **FAIL** | 4/11 | 0.3904 | reference.flip_mean 0.3904 outside <= 0.0300; reference.flip_p99 0.5340 outside <= 0.2500; global.mean_luma 120.96 outside [140.61, 155.15]; global.median_luma 94.42 outside [123.02, 135.52]; global.p5_luma 67.42 outside [89.79, 98.65]; global.clipped 0.0017 outside [0.0040, 0.0240]; global.contrast 0.2287 outside [0.1706, 0.2100] |
| `ocean-sunset` | **FAIL** | 4/11 | 0.3846 | reference.flip_mean 0.3846 outside <= 0.0300; reference.flip_p99 0.5676 outside <= 0.2500; global.mean_luma 99.56 outside [120.01, 132.65]; global.median_luma 97.76 outside [126.69, 139.45]; global.p5_luma 23.20 outside [24.20, 32.20]; global.p95_luma 198.86 outside [208.02, 230.82]; global.chroma 15.05 outside [11.83, 14.83] |
| `terrain-materials` | **FAIL** | 6/13 | 0.4170 | reference.flip_mean 0.4170 outside <= 0.0300; reference.flip_p99 0.5564 outside <= 0.2500; global.mean_luma 107.60 outside [130.91, 144.55]; global.median_luma 106.86 outside [135.94, 149.78]; global.p5_luma 25.94 outside [44.15, 52.15]; global.p95_luma 203.12 outside [205.72, 227.12]; regions.cloud_specks.flip_p99 0.4321 outside <= 0.0500 |
| `terrain-forest` | **FAIL** | 6/11 | 0.4183 | reference.flip_mean 0.4183 outside <= 0.0300; reference.flip_p99 0.5353 outside <= 0.2500; global.mean_luma 113.87 outside [134.90, 148.74]; global.median_luma 117.88 outside [146.98, 162.72]; global.p5_luma 41.11 outside [45.97, 53.97] |
| `gi-room` | no target | 0/0 | - | - |
| `decals-courtyard` | **FAIL** | 14/38 | 0.3799 | reference.flip_mean 0.3799 outside <= 0.0300; reference.flip_p99 0.5043 outside <= 0.2500; global.mean_luma 113.83 outside [137.68, 152.18]; global.median_luma 87.63 outside [115.62, 127.78]; global.p5_luma 84.85 outside [112.77, 124.63]; global.p95_luma 187.44 outside [198.93, 219.93]; regions.moss.mean_luma 73.47 outside [88.02, 95.36]; regions.moss.colour_delta_e 6.28 outside [0.0000, 4.00]; regions.wall.mean_luma 153.27 outside [180.08, 195.08]; regions.wall.colour_delta_e 10.17 outside [0.0000, 3.00]; regions.grate.mean_luma 45.57 outside [69.64, 75.44]; regions.grate.colour_delta_e 8.82 outside [0.0000, 4.00]; regions.oil.mean_luma 65.41 outside [86.93, 94.17]; regions.oil.colour_delta_e 8.44 outside [0.0000, 4.00]; regions.crate_side.mean_luma 89.46 outside [117.10, 126.86]; regions.crate_side.colour_delta_e 12.60 outside [0.0000, 3.00]; regions.arrow_head.mean_luma 204.12 outside [206.32, 223.52]; regions.arrow_head.colour_delta_e 4.64 outside [0.0000, 3.00]; regions.arrow_shaft.mean_luma 189.02 outside [193.91, 210.07]; regions.arrow_shaft.colour_delta_e 4.79 outside [0.0000, 3.00]; regions.crack.mean_luma 70.88 outside [96.46, 104.50]; regions.crack.colour_delta_e 10.30 outside [0.0000, 4.00]; regions.floor.mean_luma 86.99 outside [115.85, 125.51]; regions.floor.colour_delta_e 12.78 outside [0.0000, 3.00] |
| `gi-room-off` | no target | 0/0 | - | - |
| `gi-room-media` | no target | 0/0 | - | - |
| `gi-room-media-off` | no target | 0/0 | - | - |
| `rain-third-person` | **FAIL** | 5/11 | 0.3217 | reference.flip_mean 0.3217 outside <= 0.0300; reference.flip_p99 0.5027 outside <= 0.2500; global.mean_luma 120.68 outside [132.76, 147.08]; global.median_luma 87.21 outside [113.88, 126.92]; global.p5_luma 42.72 outside [57.50, 65.50]; global.contrast 0.2986 outside [0.2343, 0.2773] |
| `snowfall` | **FAIL** | 6/21 | 0.3830 | reference.flip_mean 0.3830 outside <= 0.0150; reference.flip_p99 0.4891 outside <= 0.1200; global.mean_luma 103.66 outside [133.63, 141.87]; global.median_luma 111.07 outside [143.19, 153.09]; global.p5_luma 28.66 outside [31.79, 36.59]; global.p95_luma 129.42 outside [162.18, 172.66]; global.contrast 0.1074 outside [0.1306, 0.1526]; global.noise 2.33 outside [2.48, 3.56]; regions.sky.mean_luma 116.28 outside [148.11, 157.61]; regions.sky.colour_delta_e 13.29 outside [0.0000, 3.00]; regions.snow.mean_luma 111.71 outside [142.29, 156.03]; regions.snow.colour_delta_e 13.98 outside [0.0000, 3.00]; regions.porch_floor.mean_luma 37.38 outside [44.03, 48.03]; regions.porch_floor.chroma 17.65 outside [12.70, 15.70]; relations[0] (snow - porch_floor lab_l) 31.79 outside >= 40.00 |
| `storm-lightning` | **FAIL** | 5/11 | 0.4043 | reference.flip_mean 0.4043 outside <= 0.0300; reference.flip_p99 0.5221 outside <= 0.2500; global.mean_luma 108.74 outside [133.52, 147.74]; global.median_luma 98.65 outside [127.47, 140.57]; global.p5_luma 56.45 outside [74.16, 82.16]; global.p95_luma 168.56 outside [188.10, 209.90] |
| `procedural-village` | **FAIL** | 5/11 | 0.4559 | reference.flip_mean 0.4559 outside <= 0.0300; reference.flip_p99 0.5443 outside <= 0.2500; global.mean_luma 107.06 outside [133.11, 146.81]; global.median_luma 99.14 outside [125.85, 139.01]; global.p5_luma 56.12 outside [79.12, 87.12]; global.p95_luma 159.88 outside [183.91, 201.39] |
| `horizon` | **FAIL** | 6/11 | 0.4238 | reference.flip_mean 0.4238 outside <= 0.0300; reference.flip_p99 0.5061 outside <= 0.2500; global.mean_luma 106.67 outside [130.77, 144.25]; global.median_luma 99.24 outside [127.69, 141.65]; global.p5_luma 44.51 outside [67.44, 75.44] |
| `terrain-edits` | **FAIL** | 5/11 | 0.4374 | reference.flip_mean 0.4374 outside <= 0.0300; reference.flip_p99 0.5599 outside <= 0.2500; global.mean_luma 110.45 outside [129.82, 143.12]; global.median_luma 104.81 outside [133.07, 146.71]; global.p5_luma 43.26 outside [44.42, 52.42]; global.noise 9.17 outside [9.48, 16.84] |
| `season-spring` | **FAIL** | 9/22 | 0.2630 | reference.flip_mean 0.2630 outside <= 0.0150; reference.flip_p99 0.4633 outside <= 0.1200; global.mean_luma 126.09 outside [136.34, 144.58]; global.median_luma 94.34 outside [125.34, 133.06]; global.p5_luma 33.03 outside [36.87, 41.67]; global.contrast 0.3242 outside [0.2843, 0.3171]; global.chroma 9.04 outside [5.85, 7.65]; regions.sky.chroma 4.58 outside [-0.1611, 2.84]; regions.peaks.mean_luma 94.50 outside [116.28, 128.30]; regions.peaks.colour_delta_e 10.89 outside [0.0000, 4.00]; regions.ground.mean_luma 62.96 outside [76.53, 81.11]; regions.ground.chroma 18.56 outside [13.44, 17.70]; regions.ground.colour_delta_e 5.20 outside [0.0000, 3.00] |
| `season-summer` | **FAIL** | 6/23 | 0.4322 | reference.flip_mean 0.4322 outside <= 0.0150; reference.flip_p99 0.5307 outside <= 0.1200; global.mean_luma 102.83 outside [128.72, 136.62]; global.median_luma 106.97 outside [138.18, 147.04]; global.p5_luma 46.54 outside [55.04, 59.84]; global.p95_luma 159.20 outside [183.66, 195.40]; global.contrast 0.1410 outside [0.1535, 0.1767]; global.chroma 27.91 outside [22.26, 24.92]; global.noise 4.99 outside [5.23, 7.59]; regions.sky.mean_luma 112.51 outside [141.52, 153.90]; regions.sky.chroma 36.65 outside [27.64, 33.54]; regions.sky.colour_delta_e 13.11 outside [0.0000, 3.00]; regions.peaks.mean_luma 127.09 outside [154.76, 167.86]; regions.peaks.chroma 14.71 outside [9.56, 12.56]; regions.peaks.colour_delta_e 12.26 outside [0.0000, 4.00]; regions.ground.mean_luma 64.30 outside [80.36, 86.00]; regions.ground.colour_delta_e 6.21 outside [0.0000, 3.00] |
| `season-autumn` | **FAIL** | 6/22 | 0.3380 | reference.flip_mean 0.3380 outside <= 0.0150; reference.flip_p99 0.4805 outside <= 0.1200; global.mean_luma 102.88 outside [125.83, 133.49]; global.median_luma 109.19 outside [141.89, 150.63]; global.p5_luma 21.12 outside [15.72, 20.52]; global.p95_luma 172.68 outside [194.92, 207.04]; global.contrast 0.2034 outside [0.2293, 0.2577]; global.chroma 9.20 outside [6.60, 8.40]; regions.sky.mean_luma 116.61 outside [144.97, 155.25]; regions.sky.colour_delta_e 12.37 outside [0.0000, 4.00]; regions.peaks.mean_luma 154.42 outside [180.43, 195.07]; regions.peaks.chroma 9.15 outside [5.38, 8.38]; regions.peaks.colour_delta_e 9.78 outside [0.0000, 4.00]; regions.ground.mean_luma 40.72 outside [47.13, 51.13]; regions.ground.chroma 11.18 outside [6.23, 9.23]; regions.ground.colour_delta_e 3.44 outside [0.0000, 3.00] |
| `season-winter` | **FAIL** | 8/20 | 0.4071 | reference.flip_mean 0.4071 outside <= 0.0150; reference.flip_p99 0.4503 outside <= 0.1200; global.mean_luma 103.59 outside [134.45, 142.71]; global.median_luma 103.76 outside [136.09, 144.01]; global.p5_luma 73.34 outside [101.64, 107.32]; global.p95_luma 139.39 outside [170.91, 182.61]; regions.sky.mean_luma 116.34 outside [147.94, 157.44]; regions.sky.colour_delta_e 13.19 outside [0.0000, 3.00]; regions.peaks.mean_luma 121.91 outside [153.32, 166.26]; regions.peaks.colour_delta_e 13.11 outside [0.0000, 4.00]; regions.ground.mean_luma 79.40 outside [106.00, 116.22]; regions.ground.colour_delta_e 11.58 outside [0.0000, 3.00] |
| `follow-wall` | no target | 0/0 | - | - |
| `scatter-curves` | **FAIL** | 4/11 | 0.5112 | reference.flip_mean 0.5112 outside <= 0.0300; reference.flip_p99 0.5762 outside <= 0.2500; global.mean_luma 103.36 outside [129.66, 142.82]; global.median_luma 105.15 outside [132.23, 145.65]; global.p5_luma 70.88 outside [89.29, 98.21]; global.p95_luma 113.59 outside [139.06, 153.16]; global.contrast 0.0545 outside [0.0591, 0.0791] |
| `morph-birds` | no target | 0/0 | - | - |
| `parallax-courtyard` | **FAIL** | 6/11 | 0.4110 | reference.flip_mean 0.4110 outside <= 0.0300; reference.flip_p99 0.5090 outside <= 0.2500; global.mean_luma 106.83 outside [126.03, 139.29]; global.median_luma 89.55 outside [116.56, 128.82]; global.p5_luma 44.30 outside [54.88, 62.88] |
| `parallax-courtyard-off` | **FAIL** | 6/11 | 0.4118 | reference.flip_mean 0.4118 outside <= 0.0300; reference.flip_p99 0.5079 outside <= 0.2500; global.mean_luma 107.00 outside [126.37, 139.67]; global.median_luma 89.77 outside [116.82, 129.12]; global.p5_luma 46.26 outside [56.89, 64.89] |
| `parallax-closeup` | **FAIL** | 6/11 | 0.4232 | reference.flip_mean 0.4232 outside <= 0.0300; reference.flip_p99 0.5172 outside <= 0.2500; global.mean_luma 106.65 outside [125.92, 139.18]; global.median_luma 90.48 outside [117.85, 130.25]; global.p5_luma 43.02 outside [52.09, 60.09] |
| `parallax-closeup-off` | **FAIL** | 5/11 | 0.4224 | reference.flip_mean 0.4224 outside <= 0.0300; reference.flip_p99 0.5151 outside <= 0.2500; global.mean_luma 106.77 outside [126.26, 139.54]; global.median_luma 90.27 outside [117.63, 130.01]; global.p5_luma 46.21 outside [54.79, 62.79]; global.p95_luma 217.62 outside [217.78, 240.78] |
| `vista` | **FAIL** | 11/23 | 0.4198 | reference.flip_mean 0.4198 outside <= 0.0150; reference.flip_p99 0.5111 outside <= 0.1200; global.mean_luma 111.41 outside [136.61, 144.91]; global.median_luma 93.77 outside [124.44, 132.48]; global.p5_luma 53.04 outside [77.96, 82.80]; global.contrast 0.1971 outside [0.1686, 0.1846]; regions.sky.mean_luma 103.32 outside [123.10, 133.70]; regions.sky.colour_delta_e 10.41 outside [0.0000, 3.00]; regions.far_range.mean_luma 114.31 outside [141.57, 154.33]; regions.far_range.colour_delta_e 12.61 outside [0.0000, 4.00]; regions.near_slopes.mean_luma 79.83 outside [106.53, 116.25]; regions.near_slopes.colour_delta_e 11.57 outside [0.0000, 3.00] |
| `vista-valley` | **FAIL** | 12/29 | 0.4311 | reference.flip_mean 0.4311 outside <= 0.0150; reference.flip_p99 0.5377 outside <= 0.1200; global.mean_luma 115.67 outside [140.58, 149.00]; global.median_luma 95.73 outside [125.70, 133.88]; global.p5_luma 60.26 outside [85.77, 90.87]; global.contrast 0.1924 outside [0.1593, 0.1735]; regions.sky.mean_luma 66.63 outside [88.75, 98.37]; regions.sky.chroma 28.59 outside [29.39, 35.87]; regions.sky.colour_delta_e 9.39 outside [0.0000, 3.00]; regions.far_range.mean_luma 69.47 outside [95.92, 104.10]; regions.far_range.colour_delta_e 10.73 outside [0.0000, 4.00]; regions.valley_floor.mean_luma 91.69 outside [117.88, 128.66]; regions.valley_floor.colour_delta_e 12.27 outside [0.0000, 3.00]; regions.near_cloud.mean_luma 180.83 outside [195.60, 207.08]; regions.near_cloud.chroma 7.34 outside [2.21, 5.41]; regions.near_cloud.colour_delta_e 6.41 outside [0.0000, 4.00]; regions.cloud_specks.flip_p99 0.3797 outside <= 0.0500 |

<details><summary><code>showcase-editor</code>: 6/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.1417 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.4843 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 55.71 | [64.79, 71.53] | **FAIL** |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 107.14 | [136.34, 151.64] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1533 | [0.1959, 0.2385] | **FAIL** |
| `global.chroma` | 3.96 | [2.60, 5.60] | ok |
| `global.noise` | 8.49 | [6.48, 10.96] | ok |

</details>

<details><summary><code>editor-inspector</code>: 6/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.1417 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.4840 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 58.50 | [67.42, 74.46] | **FAIL** |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 107.35 | [136.49, 151.79] | **FAIL** |
| `global.clipped` | 0.0022 | [-0.0078, 0.0122] | ok |
| `global.crushed` | 0.0020 | [-0.0080, 0.0120] | ok |
| `global.contrast` | 0.1605 | [0.1982, 0.2414] | **FAIL** |
| `global.chroma` | 4.45 | [3.09, 6.09] | ok |
| `global.noise` | 10.59 | [8.03, 13.53] | ok |

</details>

<details><summary><code>showcase</code>: 4/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4025 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.4872 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 104.82 | [133.95, 147.75] | **FAIL** |
| `global.median_luma` | 105.94 | [135.95, 149.65] | **FAIL** |
| `global.p5_luma` | 88.04 | [116.09, 127.29] | **FAIL** |
| `global.p95_luma` | 115.68 | [145.53, 160.85] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0501 | [0.0515, 0.0715] | **FAIL** |
| `global.chroma` | 5.75 | [4.67, 7.67] | ok |
| `global.noise` | 2.02 | [1.83, 2.85] | ok |

</details>

<details><summary><code>terrain</code>: 4/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3988 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.4944 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 105.07 | [132.00, 145.62] | **FAIL** |
| `global.median_luma` | 119.01 | [149.06, 164.54] | **FAIL** |
| `global.p5_luma` | 63.18 | [79.33, 87.33] | **FAIL** |
| `global.p95_luma` | 122.48 | [152.43, 168.03] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0942 | [0.1072, 0.1302] | **FAIL** |
| `global.chroma` | 12.28 | [10.75, 13.75] | ok |
| `global.noise` | 2.73 | [2.65, 4.40] | ok |

</details>

<details><summary><code>physics</code>: 5/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4096 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.4915 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 106.16 | [135.18, 148.62] | **FAIL** |
| `global.median_luma` | 109.46 | [139.75, 153.83] | **FAIL** |
| `global.p5_luma` | 72.24 | [97.51, 106.63] | **FAIL** |
| `global.p95_luma` | 144.58 | [173.47, 188.39] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0709 | [0.0662, 0.0862] | ok |
| `global.chroma` | 7.50 | [6.44, 9.44] | ok |
| `global.noise` | 1.66 | [1.40, 2.40] | ok |

</details>

<details><summary><code>cinematic</code>: 10/27</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3252 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.5204 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 100.37 | [113.61, 120.55] | **FAIL** |
| `global.median_luma` | 66.98 | [88.27, 93.53] | **FAIL** |
| `global.p5_luma` | 27.56 | [23.17, 27.97] | ok |
| `global.p95_luma` | 241.83 | [237.90, 252.66] | ok |
| `global.clipped` | 0.0000 | [0.0062, 0.0182] | **FAIL** |
| `global.crushed` | 0.0001 | [-0.0036, 0.0084] | ok |
| `global.contrast` | 0.2839 | [0.2692, 0.3050] | ok |
| `global.chroma` | 20.39 | [15.70, 17.50] | **FAIL** |
| `global.noise` | 13.59 | [10.99, 14.97] | ok |
| `regions.sun.mean_luma` | 167.95 | [183.34, 199.64] | **FAIL** |
| `regions.sun.chroma` | 14.23 | [8.62, 11.62] | **FAIL** |
| `regions.sun.colour_delta_e` | 7.40 | [0.0000, 3.00] | **FAIL** |
| `regions.sky.mean_luma` | 99.95 | [118.60, 128.52] | **FAIL** |
| `regions.sky.chroma` | 19.20 | [11.45, 14.45] | **FAIL** |
| `regions.sky.colour_delta_e` | 9.60 | [0.0000, 4.00] | **FAIL** |
| `regions.treeline.mean_luma` | 163.45 | [174.86, 189.96] | **FAIL** |
| `regions.treeline.chroma` | 11.88 | [6.29, 9.29] | **FAIL** |
| `regions.treeline.colour_delta_e` | 5.92 | [0.0000, 4.00] | **FAIL** |
| `regions.foreground.mean_luma` | 47.43 | [53.93, 57.95] | **FAIL** |
| `regions.foreground.chroma` | 25.62 | [20.80, 24.54] | **FAIL** |
| `regions.foreground.colour_delta_e` | 2.97 | [0.0000, 3.00] | ok |
| `regions.foreground.hue` | 107.20 | [100.00, 140.00] | ok |
| `relations[0] (sun - foreground mean_luma)` | 120.52 | >= 100.00 | ok |
| `relations[1] (treeline - foreground mean_luma)` | 116.01 | >= 80.00 | ok |
| `relations[2] (sun - sky lab_b)` | 12.67 | >= 4.00 | ok |

</details>

<details><summary><code>sunrise</code>: 5/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4236 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.6094 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 85.96 | [111.52, 123.64] | **FAIL** |
| `global.median_luma` | 91.21 | [118.65, 130.31] | **FAIL** |
| `global.p5_luma` | 40.61 | [62.26, 71.98] | **FAIL** |
| `global.p95_luma` | 147.73 | [169.86, 189.26] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1199 | [0.1166, 0.1388] | ok |
| `global.chroma` | 20.26 | [18.90, 21.90] | ok |
| `global.noise` | 2.49 | [1.96, 2.96] | ok |

</details>

<details><summary><code>noon</code>: 4/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4005 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.4865 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 101.93 | [130.69, 144.51] | **FAIL** |
| `global.median_luma` | 103.01 | [132.90, 146.70] | **FAIL** |
| `global.p5_luma` | 85.82 | [113.47, 124.77] | **FAIL** |
| `global.p95_luma` | 111.44 | [141.11, 156.23] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0487 | [0.0507, 0.0707] | **FAIL** |
| `global.chroma` | 5.66 | [4.50, 7.50] | ok |
| `global.noise` | 1.95 | [1.79, 2.79] | ok |

</details>

<details><summary><code>sunset</code>: 5/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4351 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.7220 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 89.57 | [114.65, 127.09] | **FAIL** |
| `global.median_luma` | 84.72 | [111.62, 122.64] | **FAIL** |
| `global.p5_luma` | 44.40 | [65.72, 75.22] | **FAIL** |
| `global.p95_luma` | 184.61 | [205.44, 228.64] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0099, 0.0101] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1418 | [0.1301, 0.1621] | ok |
| `global.chroma` | 20.74 | [19.21, 22.63] | ok |
| `global.noise` | 2.16 | [1.67, 2.67] | ok |

</details>

<details><summary><code>twilight</code>: 9/15</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3719 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.6066 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 43.79 | [64.19, 70.97] | **FAIL** |
| `global.median_luma` | 31.58 | [51.64, 57.24] | **FAIL** |
| `global.p5_luma` | 22.43 | [37.44, 45.44] | **FAIL** |
| `global.p95_luma` | 106.87 | [136.34, 150.42] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0036, 0.0164] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1344 | [0.1321, 0.1605] | ok |
| `global.chroma` | 31.31 | [26.11, 32.05] | ok |
| `global.noise` | 1.80 | [1.41, 2.41] | ok |
| `regions.ground.mean_luma` | 34.90 | <= 120.00 | ok |
| `regions.lamp.glow_peak` | 247.55 | >= 245.00 | ok |
| `regions.lamp.glow_halo` | 1.38 | >= 1.10 | ok |
| `regions.lamp.glare` | 0.1035 | <= 0.4000 | ok |

</details>

<details><summary><code>night</code>: 6/12</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.1574 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.3726 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 15.88 | [24.14, 27.14] | **FAIL** |
| `global.median_luma` | 6.28 | [3.43, 6.43] | ok |
| `global.p5_luma` | 1.86 | [-3.07, 4.93] | ok |
| `global.p95_luma` | 43.00 | [67.00, 75.00] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.3320 | [0.3402, 0.5722] | **FAIL** |
| `global.contrast` | 0.0674 | [0.1047, 0.1259] | **FAIL** |
| `global.chroma` | 1.30 | [-0.9885, 2.01] | ok |
| `global.noise` | 1.61 | [1.15, 2.15] | ok |
| `regions.ground.mean_luma` | 4.44 | >= 2.00 | ok |

</details>

<details><summary><code>editor-time-of-day</code>: 6/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.1525 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.6819 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 51.91 | [59.51, 65.91] | **FAIL** |
| `global.median_luma` | 28.08 | [26.58, 29.58] | ok |
| `global.p5_luma` | 20.00 | [16.00, 24.00] | ok |
| `global.p95_luma` | 129.34 | [144.75, 162.09] | **FAIL** |
| `global.clipped` | 0.0001 | [-0.0099, 0.0101] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1500 | [0.1758, 0.2168] | **FAIL** |
| `global.chroma` | 9.68 | [8.28, 11.28] | ok |
| `global.noise` | 10.09 | [7.63, 12.89] | ok |

</details>

<details><summary><code>showcase-hdri</code>: 3/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3443 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5014 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 106.83 | [129.16, 142.76] | **FAIL** |
| `global.median_luma` | 143.31 | [171.09, 189.09] | **FAIL** |
| `global.p5_luma` | 17.23 | [21.43, 29.43] | **FAIL** |
| `global.p95_luma` | 147.10 | [174.07, 192.39] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0007 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2043 | [0.2222, 0.2716] | **FAIL** |
| `global.chroma` | 10.10 | [6.70, 9.70] | **FAIL** |
| `global.noise` | 3.10 | [2.77, 4.61] | ok |

</details>

<details><summary><code>mountain-forest</code>: 3/12</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3803 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5689 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 106.88 | [125.90, 135.18] | **FAIL** |
| `global.median_luma` | 98.15 | [124.74, 140.10] | **FAIL** |
| `global.p5_luma` | 31.46 | [23.11, 31.11] | **FAIL** |
| `global.p95_luma` | 212.68 | [228.37, 249.57] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2305 | [0.2391, 0.2911] | **FAIL** |
| `global.chroma` | 28.05 | [21.35, 25.47] | **FAIL** |
| `global.noise` | 6.76 | [5.90, 11.44] | ok |
| `regions.snowcaps.near_white` | 0.4040 | [0.1870, 0.3870] | **FAIL** |

</details>

<details><summary><code>clouds-clear</code>: 10/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4477 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.5486 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 107.30 | [134.86, 143.12] | **FAIL** |
| `global.median_luma` | 105.18 | [136.65, 145.13] | **FAIL** |
| `global.p5_luma` | 60.32 | [81.07, 86.15] | **FAIL** |
| `global.p95_luma` | 178.41 | [198.17, 209.63] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1478 | [0.1385, 0.1547] | ok |
| `global.chroma` | 27.41 | [26.30, 29.72] | ok |
| `global.noise` | 2.55 | [2.13, 2.96] | ok |
| `regions.zenith.mean_luma` | 73.22 | [97.18, 105.44] | **FAIL** |
| `regions.zenith.chroma` | 31.06 | [30.90, 37.76] | ok |
| `regions.zenith.colour_delta_e` | 10.04 | [0.0000, 3.00] | **FAIL** |
| `regions.zenith.hue` | 274.48 | [260.00, 290.00] | ok |
| `regions.horizon.mean_luma` | 149.29 | [175.52, 190.28] | **FAIL** |
| `regions.horizon.chroma` | 25.25 | [15.98, 19.48] | **FAIL** |
| `regions.horizon.colour_delta_e` | 11.05 | [0.0000, 3.00] | **FAIL** |
| `regions.horizon.hue` | 260.78 | [230.00, 260.00] | **FAIL** |
| `regions.ground.mean_luma` | 122.64 | [153.11, 165.93] | **FAIL** |
| `regions.ground.chroma` | 35.96 | [34.82, 42.58] | ok |
| `regions.ground.colour_delta_e` | 12.69 | [0.0000, 3.00] | **FAIL** |
| `regions.ground.hue` | 104.58 | [95.00, 115.00] | ok |
| `relations[0] (horizon - zenith mean_luma)` | 76.07 | >= 50.00 | ok |

</details>

<details><summary><code>clouds-cumulus</code>: 10/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4267 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.5516 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 106.66 | [131.48, 139.76] | **FAIL** |
| `global.median_luma` | 102.74 | [134.02, 142.50] | **FAIL** |
| `global.p5_luma` | 51.53 | [67.90, 73.02] | **FAIL** |
| `global.p95_luma` | 211.70 | [214.38, 225.76] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1828 | [0.1689, 0.1853] | ok |
| `global.chroma` | 23.92 | [24.13, 27.49] | **FAIL** |
| `global.noise` | 2.41 | [2.05, 2.90] | ok |
| `regions.zenith.mean_luma` | 62.11 | [81.69, 89.97] | **FAIL** |
| `regions.zenith.chroma` | 29.25 | [30.56, 37.42] | **FAIL** |
| `regions.zenith.colour_delta_e` | 8.06 | [0.0000, 3.00] | **FAIL** |
| `regions.zenith.hue` | 274.53 | [260.00, 290.00] | ok |
| `regions.clouds.mean_luma` | 180.15 | [186.90, 198.74] | **FAIL** |
| `regions.clouds.chroma` | 9.82 | [6.27, 10.43] | ok |
| `regions.clouds.colour_delta_e` | 4.27 | [0.0000, 4.00] | **FAIL** |
| `regions.ground.mean_luma` | 116.24 | [146.38, 159.36] | **FAIL** |
| `regions.ground.chroma` | 37.42 | [36.67, 44.67] | ok |
| `regions.ground.colour_delta_e` | 13.18 | [0.0000, 3.00] | **FAIL** |
| `regions.ground.hue` | 103.70 | [95.00, 115.00] | ok |
| `relations[0] (clouds - zenith mean_luma)` | 118.04 | >= 25.00 | ok |
| `relations[1] (zenith - clouds chroma)` | 19.42 | >= 8.00 | ok |

</details>

<details><summary><code>clouds-overcast</code>: 5/21</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3467 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.4582 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 109.29 | [133.50, 141.84] | **FAIL** |
| `global.median_luma` | 113.70 | [147.80, 155.46] | **FAIL** |
| `global.p5_luma` | 37.85 | [59.67, 64.47] | **FAIL** |
| `global.p95_luma` | 181.91 | [199.77, 213.21] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.2000 | [0.2057, 0.2285] | **FAIL** |
| `global.chroma` | 9.28 | [7.04, 8.97] | **FAIL** |
| `global.noise` | 1.41 | [1.18, 1.98] | ok |
| `regions.clouds.mean_luma` | 174.38 | [193.63, 210.27] | **FAIL** |
| `regions.clouds.chroma` | 4.89 | [1.42, 4.42] | **FAIL** |
| `regions.clouds.colour_delta_e` | 7.46 | [0.0000, 4.00] | **FAIL** |
| `regions.zenith.mean_luma` | 162.55 | [190.73, 198.77] | **FAIL** |
| `regions.zenith.chroma` | 3.34 | <= 8.00 | ok |
| `regions.zenith.colour_delta_e` | 8.96 | [0.0000, 3.00] | **FAIL** |
| `regions.ground.mean_luma` | 57.66 | [72.16, 79.08] | **FAIL** |
| `regions.ground.chroma` | 26.33 | [21.92, 25.68] | **FAIL** |
| `regions.ground.colour_delta_e` | 6.02 | [0.0000, 3.00] | **FAIL** |
| `regions.ground.hue` | 105.93 | [100.00, 130.00] | ok |

</details>

<details><summary><code>clouds-sunset</code>: 8/24</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3735 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.6883 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 90.23 | [111.21, 118.27] | **FAIL** |
| `global.median_luma` | 76.26 | [103.87, 111.81] | **FAIL** |
| `global.p5_luma` | 45.34 | [53.02, 57.82] | **FAIL** |
| `global.p95_luma` | 185.18 | [211.98, 224.10] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1740 | [0.1941, 0.2221] | **FAIL** |
| `global.chroma` | 26.37 | [24.41, 26.21] | **FAIL** |
| `global.noise` | 1.64 | [1.56, 2.18] | ok |
| `regions.sky.mean_luma` | 73.43 | [98.78, 109.82] | **FAIL** |
| `regions.sky.chroma` | 18.97 | [18.88, 22.88] | ok |
| `regions.sky.colour_delta_e` | 11.06 | [0.0000, 3.00] | **FAIL** |
| `regions.sky.hue` | 278.15 | [260.00, 290.00] | ok |
| `regions.lit_clouds.mean_luma` | 189.13 | [216.06, 230.22] | **FAIL** |
| `regions.lit_clouds.chroma` | 42.72 | [37.18, 40.50] | **FAIL** |
| `regions.lit_clouds.colour_delta_e` | 18.74 | [0.0000, 4.00] | **FAIL** |
| `regions.lit_clouds.hue` | 61.47 | [20.00, 100.00] | ok |
| `regions.ground.mean_luma` | 52.48 | [58.31, 62.31] | **FAIL** |
| `regions.ground.chroma` | 31.16 | [28.24, 31.24] | ok |
| `regions.ground.colour_delta_e` | 4.75 | [0.0000, 3.00] | **FAIL** |
| `relations[0] (lit_clouds - sky lab_b)` | 56.29 | >= 40.00 | ok |
| `relations[1] (sky - ground mean_luma)` | 20.94 | >= 30.00 | **FAIL** |

</details>

<details><summary><code>clouds-inside-layer</code>: 8/19</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3924 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.4127 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 104.00 | [135.16, 143.52] | **FAIL** |
| `global.median_luma` | 110.71 | [143.87, 152.71] | **FAIL** |
| `global.p5_luma` | 57.16 | [83.39, 88.79] | **FAIL** |
| `global.p95_luma` | 132.91 | [165.60, 175.94] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.0992 | [0.1063, 0.1183] | **FAIL** |
| `global.chroma` | 4.49 | [3.77, 5.57] | ok |
| `global.noise` | 0.2133 | [-0.0764, 0.5236] | ok |
| `regions.above.mean_luma` | 74.01 | [100.74, 109.76] | **FAIL** |
| `regions.above.chroma` | 7.19 | [6.07, 9.45] | ok |
| `regions.above.colour_delta_e` | 11.17 | [0.0000, 3.00] | **FAIL** |
| `regions.above.hue` | 281.09 | [260.00, 290.00] | ok |
| `regions.deck.mean_luma` | 129.43 | [161.32, 173.62] | **FAIL** |
| `regions.deck.colour_delta_e` | 12.52 | [0.0000, 3.00] | **FAIL** |
| `relations[0] (above - deck chroma)` | 3.84 | >= 3.00 | ok |
| `relations[1] (deck - above mean_luma)` | 55.43 | >= 20.00 | ok |

</details>

<details><summary><code>foggy-valley</code>: 3/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3546 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.4822 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 105.56 | [127.21, 140.73] | **FAIL** |
| `global.median_luma` | 111.49 | [141.61, 156.05] | **FAIL** |
| `global.p5_luma` | 33.25 | [37.83, 45.83] | **FAIL** |
| `global.p95_luma` | 188.92 | [198.50, 220.70] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1879 | [0.1910, 0.2380] | **FAIL** |
| `global.chroma` | 12.57 | [8.55, 11.55] | **FAIL** |
| `global.noise` | 1.29 | [1.03, 2.03] | ok |

</details>

<details><summary><code>vista-haze-noon</code>: 13/26</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3988 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.5101 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 108.87 | [136.25, 144.49] | **FAIL** |
| `global.median_luma` | 87.16 | [116.64, 124.68] | **FAIL** |
| `global.p5_luma` | 62.32 | [84.96, 90.80] | **FAIL** |
| `global.p95_luma` | 183.00 | [201.63, 212.39] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1594 | [0.1520, 0.1640] | ok |
| `global.chroma` | 10.39 | [10.04, 11.84] | ok |
| `global.noise` | 1.25 | [1.04, 1.64] | ok |
| `global.horizon_step` | 14.07 | <= 40.00 | ok |
| `regions.sky.mean_luma` | 111.90 | [133.36, 142.44] | **FAIL** |
| `regions.sky.chroma` | 13.26 | [13.28, 17.68] | **FAIL** |
| `regions.sky.colour_delta_e` | 10.19 | [0.0000, 3.00] | **FAIL** |
| `regions.sky.hue` | 274.80 | [260.00, 290.00] | ok |
| `regions.far_haze.mean_luma` | 121.97 | [150.18, 163.30] | **FAIL** |
| `regions.far_haze.chroma` | 12.99 | [10.26, 13.26] | ok |
| `regions.far_haze.colour_delta_e` | 12.24 | [0.0000, 3.00] | **FAIL** |
| `regions.far_haze.hue` | 265.65 | [245.00, 275.00] | ok |
| `regions.near_ground.mean_luma` | 76.90 | [103.42, 113.42] | **FAIL** |
| `regions.near_ground.chroma` | 13.75 | [13.36, 16.36] | ok |
| `regions.near_ground.colour_delta_e` | 11.44 | [0.0000, 4.00] | **FAIL** |
| `regions.near_ground.hue` | 123.98 | [110.00, 145.00] | ok |
| `relations[0] (far_haze - near_ground lab_b)` | -23.71 | <= -15.00 | ok |
| `relations[1] (far_haze - near_ground mean_luma)` | 45.07 | >= 20.00 | ok |

</details>

<details><summary><code>vista-haze-sunset</code>: 10/30</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3861 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.6010 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 94.04 | [115.97, 123.01] | **FAIL** |
| `global.median_luma` | 68.42 | [93.48, 99.76] | **FAIL** |
| `global.p5_luma` | 41.45 | [50.77, 55.57] | **FAIL** |
| `global.p95_luma` | 185.55 | [207.68, 219.68] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1974 | [0.2095, 0.2307] | **FAIL** |
| `global.chroma` | 27.01 | [22.67, 24.47] | **FAIL** |
| `global.noise` | 1.47 | [1.19, 1.79] | ok |
| `global.horizon_step` | 30.85 | <= 40.00 | ok |
| `regions.sky_sun.mean_luma` | 192.99 | [217.76, 232.26] | **FAIL** |
| `regions.sky_sun.chroma` | 41.26 | [28.11, 31.89] | **FAIL** |
| `regions.sky_sun.colour_delta_e` | 16.01 | [0.0000, 4.00] | **FAIL** |
| `regions.sky_sun.hue` | 64.41 | [60.00, 95.00] | ok |
| `regions.far_haze.mean_luma` | 80.93 | [105.32, 116.10] | **FAIL** |
| `regions.far_haze.chroma` | 19.33 | [17.24, 20.24] | ok |
| `regions.far_haze.colour_delta_e` | 10.88 | [0.0000, 4.00] | **FAIL** |
| `regions.far_haze.hue` | 64.02 | [45.00, 85.00] | ok |
| `regions.near_ground.mean_luma` | 46.50 | [56.89, 62.63] | **FAIL** |
| `regions.near_ground.chroma` | 23.85 | [19.03, 22.03] | **FAIL** |
| `regions.near_ground.colour_delta_e` | 5.29 | [0.0000, 3.00] | **FAIL** |
| `regions.near_ground.hue` | 76.23 | [55.00, 95.00] | ok |
| `regions.near_clouds.mean_luma` | 124.49 | [151.71, 162.09] | **FAIL** |
| `regions.near_clouds.chroma` | 32.94 | [28.02, 31.26] | **FAIL** |
| `regions.near_clouds.colour_delta_e` | 12.23 | [0.0000, 4.00] | **FAIL** |
| `regions.cloud_specks.speckle` | 0.0000 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.4842 | <= 0.0500 | **FAIL** |
| `relations[0] (sky_sun - near_ground mean_luma)` | 146.49 | >= 70.00 | ok |

</details>

<details><summary><code>ocean-afternoon</code>: 6/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3587 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.4849 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 110.07 | [127.77, 141.23] | **FAIL** |
| `global.median_luma` | 102.80 | [131.48, 145.96] | **FAIL** |
| `global.p5_luma` | 27.13 | [27.56, 35.56] | **FAIL** |
| `global.p95_luma` | 226.91 | [214.25, 236.45] | ok |
| `global.clipped` | 0.0000 | [-0.0098, 0.0102] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2442 | [0.2207, 0.2659] | ok |
| `global.chroma` | 10.22 | [8.13, 11.13] | ok |
| `global.noise` | 7.35 | [5.72, 9.10] | ok |

</details>

<details><summary><code>ocean-buoyancy</code>: 10/18</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3671 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5477 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 122.07 | [133.56, 147.64] | **FAIL** |
| `global.median_luma` | 96.96 | [125.00, 138.08] | **FAIL** |
| `global.p5_luma` | 47.69 | [47.34, 55.34] | ok |
| `global.p95_luma` | 234.74 | [230.62, 254.82] | ok |
| `global.clipped` | 0.0032 | [-0.0096, 0.0104] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2771 | [0.2518, 0.3076] | ok |
| `global.chroma` | 20.97 | [18.67, 22.85] | ok |
| `global.noise` | 8.97 | [6.30, 10.48] | ok |
| `regions.barge.mean_luma` | 104.43 | [123.41, 143.41] | **FAIL** |
| `regions.barge.chroma` | 38.26 | [29.72, 41.72] | ok |
| `regions.barge.colour_delta_e` | 10.96 | [0.0000, 8.00] | **FAIL** |
| `regions.barge.hue` | 44.37 | [20.00, 70.00] | ok |
| `regions.sea.mean_luma` | 57.67 | [61.95, 81.95] | **FAIL** |
| `regions.sea.chroma` | 26.80 | [27.73, 39.73] | **FAIL** |
| `regions.sea.hue` | 266.93 | [245.00, 300.00] | ok |

</details>

<details><summary><code>ocean-coast</code>: 4/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3904 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5340 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 120.96 | [140.61, 155.15] | **FAIL** |
| `global.median_luma` | 94.42 | [123.02, 135.52] | **FAIL** |
| `global.p5_luma` | 67.42 | [89.79, 98.65] | **FAIL** |
| `global.p95_luma` | 245.70 | [229.90, 254.10] | ok |
| `global.clipped` | 0.0017 | [0.0040, 0.0240] | **FAIL** |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2287 | [0.1706, 0.2100] | **FAIL** |
| `global.chroma` | 12.81 | [11.43, 14.89] | ok |
| `global.noise` | 7.71 | [4.82, 8.04] | ok |

</details>

<details><summary><code>ocean-sunset</code>: 4/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3846 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5676 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 99.56 | [120.01, 132.65] | **FAIL** |
| `global.median_luma` | 97.76 | [126.69, 139.45] | **FAIL** |
| `global.p5_luma` | 23.20 | [24.20, 32.20] | **FAIL** |
| `global.p95_luma` | 198.86 | [208.02, 230.82] | **FAIL** |
| `global.clipped` | 0.0033 | [0.0014, 0.0214] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2225 | [0.2134, 0.2622] | ok |
| `global.chroma` | 15.05 | [11.83, 14.83] | **FAIL** |
| `global.noise` | 5.68 | [4.52, 7.24] | ok |

</details>

<details><summary><code>terrain-materials</code>: 6/13</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4170 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5564 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 107.60 | [130.91, 144.55] | **FAIL** |
| `global.median_luma` | 106.86 | [135.94, 149.78] | **FAIL** |
| `global.p5_luma` | 25.94 | [44.15, 52.15] | **FAIL** |
| `global.p95_luma` | 203.12 | [205.72, 227.12] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1881 | [0.1698, 0.2096] | ok |
| `global.chroma` | 17.74 | [15.55, 20.03] | ok |
| `global.noise` | 4.92 | [3.56, 6.24] | ok |
| `regions.cloud_specks.speckle` | 0.0000 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.4321 | <= 0.0500 | **FAIL** |

</details>

<details><summary><code>terrain-forest</code>: 6/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4183 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5353 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 113.87 | [134.90, 148.74] | **FAIL** |
| `global.median_luma` | 117.88 | [146.98, 162.72] | **FAIL** |
| `global.p5_luma` | 41.11 | [45.97, 53.97] | **FAIL** |
| `global.p95_luma` | 236.83 | [223.10, 243.04] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1927 | [0.1772, 0.2156] | ok |
| `global.chroma` | 26.51 | [22.87, 28.07] | ok |
| `global.noise` | 10.82 | [8.74, 14.76] | ok |

</details>

<details><summary><code>decals-courtyard</code>: 14/38</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3799 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5043 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 113.83 | [137.68, 152.18] | **FAIL** |
| `global.median_luma` | 87.63 | [115.62, 127.78] | **FAIL** |
| `global.p5_luma` | 84.85 | [112.77, 124.63] | **FAIL** |
| `global.p95_luma` | 187.44 | [198.93, 219.93] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1682 | [0.1391, 0.1701] | ok |
| `global.chroma` | 7.48 | [5.16, 8.16] | ok |
| `global.noise` | 3.03 | [2.02, 3.37] | ok |
| `regions.moss.mean_luma` | 73.47 | [88.02, 95.36] | **FAIL** |
| `regions.moss.colour_delta_e` | 6.28 | [0.0000, 4.00] | **FAIL** |
| `regions.moss.hue` | 123.88 | [110.00, 145.00] | ok |
| `regions.wall.mean_luma` | 153.27 | [180.08, 195.08] | **FAIL** |
| `regions.wall.colour_delta_e` | 10.17 | [0.0000, 3.00] | **FAIL** |
| `regions.grate.mean_luma` | 45.57 | [69.64, 75.44] | **FAIL** |
| `regions.grate.colour_delta_e` | 8.82 | [0.0000, 4.00] | **FAIL** |
| `regions.oil.mean_luma` | 65.41 | [86.93, 94.17] | **FAIL** |
| `regions.oil.colour_delta_e` | 8.44 | [0.0000, 4.00] | **FAIL** |
| `regions.crate_side.mean_luma` | 89.46 | [117.10, 126.86] | **FAIL** |
| `regions.crate_side.chroma` | 33.93 | >= 25.00 | ok |
| `regions.crate_side.colour_delta_e` | 12.60 | [0.0000, 3.00] | **FAIL** |
| `regions.arrow_head.mean_luma` | 204.12 | [206.32, 223.52] | **FAIL** |
| `regions.arrow_head.colour_delta_e` | 4.64 | [0.0000, 3.00] | **FAIL** |
| `regions.arrow_shaft.mean_luma` | 189.02 | [193.91, 210.07] | **FAIL** |
| `regions.arrow_shaft.colour_delta_e` | 4.79 | [0.0000, 3.00] | **FAIL** |
| `regions.crack.mean_luma` | 70.88 | [96.46, 104.50] | **FAIL** |
| `regions.crack.colour_delta_e` | 10.30 | [0.0000, 4.00] | **FAIL** |
| `regions.floor.mean_luma` | 86.99 | [115.85, 125.51] | **FAIL** |
| `regions.floor.colour_delta_e` | 12.78 | [0.0000, 3.00] | **FAIL** |
| `relations[0] (moss - wall chroma)` | 13.48 | >= 10.00 | ok |
| `relations[1] (floor - grate mean_luma)` | 41.42 | >= 30.00 | ok |
| `relations[2] (floor - oil mean_luma)` | 21.57 | >= 18.00 | ok |
| `relations[3] (crate_side - oil mean_luma)` | 24.04 | >= 20.00 | ok |
| `relations[4] (arrow_head - floor mean_luma)` | 117.13 | >= 60.00 | ok |
| `relations[5] (arrow_shaft - floor mean_luma)` | 102.03 | >= 55.00 | ok |
| `relations[6] (floor - crack mean_luma)` | 16.11 | >= 12.00 | ok |

</details>

<details><summary><code>rain-third-person</code>: 5/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3217 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5027 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 120.68 | [132.76, 147.08] | **FAIL** |
| `global.median_luma` | 87.21 | [113.88, 126.92] | **FAIL** |
| `global.p5_luma` | 42.72 | [57.50, 65.50] | **FAIL** |
| `global.p95_luma` | 237.70 | [221.97, 244.17] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2986 | [0.2343, 0.2773] | **FAIL** |
| `global.chroma` | 10.39 | [7.53, 10.53] | ok |
| `global.noise` | 5.48 | [4.20, 6.32] | ok |

</details>

<details><summary><code>snowfall</code>: 6/21</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3830 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.4891 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 103.66 | [133.63, 141.87] | **FAIL** |
| `global.median_luma` | 111.07 | [143.19, 153.09] | **FAIL** |
| `global.p5_luma` | 28.66 | [31.79, 36.59] | **FAIL** |
| `global.p95_luma` | 129.42 | [162.18, 172.66] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1074 | [0.1306, 0.1526] | **FAIL** |
| `global.chroma` | 3.09 | [1.84, 3.64] | ok |
| `global.noise` | 2.33 | [2.48, 3.56] | **FAIL** |
| `regions.sky.mean_luma` | 116.28 | [148.11, 157.61] | **FAIL** |
| `regions.sky.chroma` | 1.96 | <= 8.00 | ok |
| `regions.sky.colour_delta_e` | 13.29 | [0.0000, 3.00] | **FAIL** |
| `regions.snow.mean_luma` | 111.71 | [142.29, 156.03] | **FAIL** |
| `regions.snow.chroma` | 0.7825 | <= 12.00 | ok |
| `regions.snow.colour_delta_e` | 13.98 | [0.0000, 3.00] | **FAIL** |
| `regions.porch_floor.mean_luma` | 37.38 | [44.03, 48.03] | **FAIL** |
| `regions.porch_floor.chroma` | 17.65 | [12.70, 15.70] | **FAIL** |
| `regions.porch_floor.colour_delta_e` | 4.15 | [0.0000, 5.00] | ok |
| `relations[0] (snow - porch_floor lab_l)` | 31.79 | >= 40.00 | **FAIL** |

</details>

<details><summary><code>storm-lightning</code>: 5/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4043 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5221 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 108.74 | [133.52, 147.74] | **FAIL** |
| `global.median_luma` | 98.65 | [127.47, 140.57] | **FAIL** |
| `global.p5_luma` | 56.45 | [74.16, 82.16] | **FAIL** |
| `global.p95_luma` | 168.56 | [188.10, 209.90] | **FAIL** |
| `global.clipped` | 0.0009 | [-0.0067, 0.0133] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1588 | [0.1424, 0.1798] | ok |
| `global.chroma` | 11.88 | [10.37, 13.37] | ok |
| `global.noise` | 3.19 | [2.45, 4.40] | ok |

</details>

<details><summary><code>procedural-village</code>: 5/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4559 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5443 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 107.06 | [133.11, 146.81] | **FAIL** |
| `global.median_luma` | 99.14 | [125.85, 139.01] | **FAIL** |
| `global.p5_luma` | 56.12 | [79.12, 87.12] | **FAIL** |
| `global.p95_luma` | 159.88 | [183.91, 201.39] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1008 | [0.0977, 0.1213] | ok |
| `global.chroma` | 28.93 | [27.79, 34.07] | ok |
| `global.noise` | 2.68 | [2.18, 3.61] | ok |

</details>

<details><summary><code>horizon</code>: 6/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4238 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5061 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 106.67 | [130.77, 144.25] | **FAIL** |
| `global.median_luma` | 99.24 | [127.69, 141.65] | **FAIL** |
| `global.p5_luma` | 44.51 | [67.44, 75.44] | **FAIL** |
| `global.p95_luma` | 217.92 | [212.73, 232.25] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1824 | [0.1535, 0.1867] | ok |
| `global.chroma` | 15.64 | [13.52, 17.00] | ok |
| `global.noise` | 7.23 | [5.13, 9.27] | ok |

</details>

<details><summary><code>terrain-edits</code>: 5/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4374 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5599 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 110.45 | [129.82, 143.12] | **FAIL** |
| `global.median_luma` | 104.81 | [133.07, 146.71] | **FAIL** |
| `global.p5_luma` | 43.26 | [44.42, 52.42] | **FAIL** |
| `global.p95_luma` | 224.70 | [214.14, 234.74] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.1882 | [0.1733, 0.2105] | ok |
| `global.chroma` | 29.91 | [27.02, 33.36] | ok |
| `global.noise` | 9.17 | [9.48, 16.84] | **FAIL** |

</details>

<details><summary><code>season-spring</code>: 9/22</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.2630 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.4633 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 126.09 | [136.34, 144.58] | **FAIL** |
| `global.median_luma` | 94.34 | [125.34, 133.06] | **FAIL** |
| `global.p5_luma` | 33.03 | [36.87, 41.67] | **FAIL** |
| `global.p95_luma` | 234.05 | [223.14, 237.42] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.3242 | [0.2843, 0.3171] | **FAIL** |
| `global.chroma` | 9.04 | [5.85, 7.65] | **FAIL** |
| `global.noise` | 3.58 | [3.48, 5.16] | ok |
| `regions.sky.mean_luma` | 230.44 | [220.36, 236.72] | ok |
| `regions.sky.chroma` | 4.58 | [-0.1611, 2.84] | **FAIL** |
| `regions.sky.colour_delta_e` | 2.97 | [0.0000, 4.00] | ok |
| `regions.peaks.mean_luma` | 94.50 | [116.28, 128.30] | **FAIL** |
| `regions.peaks.chroma` | 3.18 | [1.11, 4.11] | ok |
| `regions.peaks.colour_delta_e` | 10.89 | [0.0000, 4.00] | **FAIL** |
| `regions.ground.mean_luma` | 62.96 | [76.53, 81.11] | **FAIL** |
| `regions.ground.chroma` | 18.56 | [13.44, 17.70] | **FAIL** |
| `regions.ground.colour_delta_e` | 5.20 | [0.0000, 3.00] | **FAIL** |
| `regions.ground.hue` | 114.95 | [110.00, 145.00] | ok |
| `relations[0] (peaks / ground mean_luma)` | 1.50 | >= 1.20 | ok |

</details>

<details><summary><code>season-summer</code>: 6/23</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4322 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.5307 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 102.83 | [128.72, 136.62] | **FAIL** |
| `global.median_luma` | 106.97 | [138.18, 147.04] | **FAIL** |
| `global.p5_luma` | 46.54 | [55.04, 59.84] | **FAIL** |
| `global.p95_luma` | 159.20 | [183.66, 195.40] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1410 | [0.1535, 0.1767] | **FAIL** |
| `global.chroma` | 27.91 | [22.26, 24.92] | **FAIL** |
| `global.noise` | 4.99 | [5.23, 7.59] | **FAIL** |
| `regions.sky.mean_luma` | 112.51 | [141.52, 153.90] | **FAIL** |
| `regions.sky.chroma` | 36.65 | [27.64, 33.54] | **FAIL** |
| `regions.sky.colour_delta_e` | 13.11 | [0.0000, 3.00] | **FAIL** |
| `regions.sky.hue` | 274.08 | [245.00, 275.00] | ok |
| `regions.peaks.mean_luma` | 127.09 | [154.76, 167.86] | **FAIL** |
| `regions.peaks.chroma` | 14.71 | [9.56, 12.56] | **FAIL** |
| `regions.peaks.colour_delta_e` | 12.26 | [0.0000, 4.00] | **FAIL** |
| `regions.ground.mean_luma` | 64.30 | [80.36, 86.00] | **FAIL** |
| `regions.ground.chroma` | 30.93 | [27.27, 32.47] | ok |
| `regions.ground.colour_delta_e` | 6.21 | [0.0000, 3.00] | **FAIL** |
| `regions.ground.hue` | 113.60 | [100.00, 135.00] | ok |
| `relations[0] (peaks - ground mean_luma)` | 62.79 | >= 60.00 | ok |

</details>

<details><summary><code>season-autumn</code>: 6/22</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.3380 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.4805 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 102.88 | [125.83, 133.49] | **FAIL** |
| `global.median_luma` | 109.19 | [141.89, 150.63] | **FAIL** |
| `global.p5_luma` | 21.12 | [15.72, 20.52] | **FAIL** |
| `global.p95_luma` | 172.68 | [194.92, 207.04] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0051, 0.0069] | ok |
| `global.contrast` | 0.2034 | [0.2293, 0.2577] | **FAIL** |
| `global.chroma` | 9.20 | [6.60, 8.40] | **FAIL** |
| `global.noise` | 2.13 | [1.85, 3.28] | ok |
| `regions.sky.mean_luma` | 116.61 | [144.97, 155.25] | **FAIL** |
| `regions.sky.chroma` | 9.07 | <= 15.00 | ok |
| `regions.sky.colour_delta_e` | 12.37 | [0.0000, 4.00] | **FAIL** |
| `regions.peaks.mean_luma` | 154.42 | [180.43, 195.07] | **FAIL** |
| `regions.peaks.chroma` | 9.15 | [5.38, 8.38] | **FAIL** |
| `regions.peaks.colour_delta_e` | 9.78 | [0.0000, 4.00] | **FAIL** |
| `regions.ground.mean_luma` | 40.72 | [47.13, 51.13] | **FAIL** |
| `regions.ground.chroma` | 11.18 | [6.23, 9.23] | **FAIL** |
| `regions.ground.red_minus_green` | 4.04 | >= -3.00 | ok |
| `regions.ground.colour_delta_e` | 3.44 | [0.0000, 3.00] | **FAIL** |
| `regions.ground.hue` | 97.68 | [75.00, 115.00] | ok |

</details>

<details><summary><code>season-winter</code>: 8/20</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4071 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.4503 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 103.59 | [134.45, 142.71] | **FAIL** |
| `global.median_luma` | 103.76 | [136.09, 144.01] | **FAIL** |
| `global.p5_luma` | 73.34 | [101.64, 107.32] | **FAIL** |
| `global.p95_luma` | 139.39 | [170.91, 182.61] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.0891 | [0.0888, 0.1034] | ok |
| `global.chroma` | 6.41 | [5.62, 7.42] | ok |
| `global.noise` | 2.71 | [2.64, 4.28] | ok |
| `regions.sky.mean_luma` | 116.34 | [147.94, 157.44] | **FAIL** |
| `regions.sky.chroma` | 7.06 | <= 15.00 | ok |
| `regions.sky.colour_delta_e` | 13.19 | [0.0000, 3.00] | **FAIL** |
| `regions.peaks.mean_luma` | 121.91 | [153.32, 166.26] | **FAIL** |
| `regions.peaks.chroma` | 7.49 | [5.83, 8.83] | ok |
| `regions.peaks.colour_delta_e` | 13.11 | [0.0000, 4.00] | **FAIL** |
| `regions.ground.mean_luma` | 79.40 | [106.00, 116.22] | **FAIL** |
| `regions.ground.chroma` | 6.08 | <= 12.00 | ok |
| `regions.ground.colour_delta_e` | 11.58 | [0.0000, 3.00] | **FAIL** |

</details>

<details><summary><code>scatter-curves</code>: 4/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.5112 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5762 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 103.36 | [129.66, 142.82] | **FAIL** |
| `global.median_luma` | 105.15 | [132.23, 145.65] | **FAIL** |
| `global.p5_luma` | 70.88 | [89.29, 98.21] | **FAIL** |
| `global.p95_luma` | 113.59 | [139.06, 153.16] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.0545 | [0.0591, 0.0791] | **FAIL** |
| `global.chroma` | 47.75 | [47.02, 57.14] | ok |
| `global.noise` | 4.33 | [3.79, 6.61] | ok |

</details>

<details><summary><code>parallax-courtyard</code>: 6/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4110 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5090 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 106.83 | [126.03, 139.29] | **FAIL** |
| `global.median_luma` | 89.55 | [116.56, 128.82] | **FAIL** |
| `global.p5_luma` | 44.30 | [54.88, 62.88] | **FAIL** |
| `global.p95_luma` | 215.76 | [214.19, 236.79] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2092 | [0.1903, 0.2325] | ok |
| `global.chroma` | 22.00 | [19.23, 23.51] | ok |
| `global.noise` | 7.61 | [6.80, 11.32] | ok |

</details>

<details><summary><code>parallax-courtyard-off</code>: 6/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4118 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5079 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 107.00 | [126.37, 139.67] | **FAIL** |
| `global.median_luma` | 89.77 | [116.82, 129.12] | **FAIL** |
| `global.p5_luma` | 46.26 | [56.89, 64.89] | **FAIL** |
| `global.p95_luma` | 214.90 | [213.84, 236.44] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2072 | [0.1886, 0.2306] | ok |
| `global.chroma` | 22.21 | [19.46, 23.78] | ok |
| `global.noise` | 7.44 | [6.64, 11.06] | ok |

</details>

<details><summary><code>parallax-closeup</code>: 6/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4232 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5172 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 106.65 | [125.92, 139.18] | **FAIL** |
| `global.median_luma` | 90.48 | [117.85, 130.25] | **FAIL** |
| `global.p5_luma` | 43.02 | [52.09, 60.09] | **FAIL** |
| `global.p95_luma` | 218.69 | [218.04, 241.04] | ok |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2116 | [0.1933, 0.2363] | ok |
| `global.chroma` | 22.54 | [19.47, 23.79] | ok |
| `global.noise` | 7.02 | [5.96, 9.92] | ok |

</details>

<details><summary><code>parallax-closeup-off</code>: 5/11</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4224 | <= 0.0300 | **FAIL** |
| `reference.flip_p99` | 0.5151 | <= 0.2500 | **FAIL** |
| `global.mean_luma` | 106.77 | [126.26, 139.54] | **FAIL** |
| `global.median_luma` | 90.27 | [117.63, 130.01] | **FAIL** |
| `global.p5_luma` | 46.21 | [54.79, 62.79] | **FAIL** |
| `global.p95_luma` | 217.62 | [217.78, 240.78] | **FAIL** |
| `global.clipped` | 0.0000 | [-0.0100, 0.0100] | ok |
| `global.crushed` | 0.0001 | [-0.0100, 0.0100] | ok |
| `global.contrast` | 0.2071 | [0.1897, 0.2319] | ok |
| `global.chroma` | 22.95 | [19.89, 24.31] | ok |
| `global.noise` | 6.85 | [5.82, 9.70] | ok |

</details>

<details><summary><code>vista</code>: 11/23</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4198 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.5111 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 111.41 | [136.61, 144.91] | **FAIL** |
| `global.median_luma` | 93.77 | [124.44, 132.48] | **FAIL** |
| `global.p5_luma` | 53.04 | [77.96, 82.80] | **FAIL** |
| `global.p95_luma` | 222.25 | [218.78, 230.62] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1971 | [0.1686, 0.1846] | **FAIL** |
| `global.chroma` | 14.38 | [13.25, 15.33] | ok |
| `global.noise` | 5.13 | [4.64, 6.70] | ok |
| `regions.sky.mean_luma` | 103.32 | [123.10, 133.70] | **FAIL** |
| `regions.sky.chroma` | 24.12 | [22.43, 28.05] | ok |
| `regions.sky.colour_delta_e` | 10.41 | [0.0000, 3.00] | **FAIL** |
| `regions.sky.hue` | 276.46 | [255.00, 285.00] | ok |
| `regions.far_range.mean_luma` | 114.31 | [141.57, 154.33] | **FAIL** |
| `regions.far_range.chroma` | 8.65 | [6.93, 9.93] | ok |
| `regions.far_range.colour_delta_e` | 12.61 | [0.0000, 4.00] | **FAIL** |
| `regions.near_slopes.mean_luma` | 79.83 | [106.53, 116.25] | **FAIL** |
| `regions.near_slopes.chroma` | 21.36 | [20.69, 24.35] | ok |
| `regions.near_slopes.colour_delta_e` | 11.57 | [0.0000, 3.00] | **FAIL** |
| `regions.near_slopes.hue` | 102.35 | [90.00, 120.00] | ok |
| `relations[0] (far_range - near_slopes lab_b)` | -24.20 | <= -15.00 | ok |

</details>

<details><summary><code>vista-valley</code>: 12/29</summary>

| Check | Measured | Band | |
|---|---|---|---|
| `reference.flip_mean` | 0.4311 | <= 0.0150 | **FAIL** |
| `reference.flip_p99` | 0.5377 | <= 0.1200 | **FAIL** |
| `global.mean_luma` | 115.67 | [140.58, 149.00] | **FAIL** |
| `global.median_luma` | 95.73 | [125.70, 133.88] | **FAIL** |
| `global.p5_luma` | 60.26 | [85.77, 90.87] | **FAIL** |
| `global.p95_luma` | 227.39 | [222.57, 234.69] | ok |
| `global.clipped` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.crushed` | 0.0000 | [-0.0060, 0.0060] | ok |
| `global.contrast` | 0.1924 | [0.1593, 0.1735] | **FAIL** |
| `global.chroma` | 21.58 | [20.59, 23.75] | ok |
| `global.noise` | 2.78 | [2.56, 3.74] | ok |
| `regions.sky.mean_luma` | 66.63 | [88.75, 98.37] | **FAIL** |
| `regions.sky.chroma` | 28.59 | [29.39, 35.87] | **FAIL** |
| `regions.sky.colour_delta_e` | 9.39 | [0.0000, 3.00] | **FAIL** |
| `regions.sky.hue` | 274.00 | [255.00, 285.00] | ok |
| `regions.far_range.mean_luma` | 69.47 | [95.92, 104.10] | **FAIL** |
| `regions.far_range.chroma` | 10.26 | [8.93, 13.11] | ok |
| `regions.far_range.colour_delta_e` | 10.73 | [0.0000, 4.00] | **FAIL** |
| `regions.far_range.hue` | 278.16 | [255.00, 290.00] | ok |
| `regions.valley_floor.mean_luma` | 91.69 | [117.88, 128.66] | **FAIL** |
| `regions.valley_floor.chroma` | 36.16 | [34.72, 42.64] | ok |
| `regions.valley_floor.colour_delta_e` | 12.27 | [0.0000, 3.00] | **FAIL** |
| `regions.valley_floor.hue` | 97.55 | [85.00, 110.00] | ok |
| `regions.near_cloud.mean_luma` | 180.83 | [195.60, 207.08] | **FAIL** |
| `regions.near_cloud.chroma` | 7.34 | [2.21, 5.41] | **FAIL** |
| `regions.near_cloud.colour_delta_e` | 6.41 | [0.0000, 4.00] | **FAIL** |
| `regions.cloud_specks.speckle` | 0.0002 | <= 0.0020 | ok |
| `regions.cloud_specks.flip_p99` | 0.3797 | <= 0.0500 | **FAIL** |
| `relations[0] (far_range - valley_floor lab_b)` | -44.97 | <= -30.00 | ok |

</details>

