Create or edit the scene's ocean (one per scene) and return `ocean_get`'s report.

- Sea state: `wind_from_weather` (default true; the weather's wind) or `wind_speed` m/s and `wind_dir_deg`; `fetch_km` (short fetch = small, steep waves; 100+ km = open sea); `depth_m` (shallow water damps the long waves); `swell` 0..1 (long parallel crests); `peak_enhancement`; `amplitude` (height multiplier); `choppiness` (sharper crests, more whitecaps); `seed`.
- Rough guide: 3 m/s calm (Hs ~0.2 m), 10 m/s fresh (Hs ~2 m over 100 km), 20 m/s gale (Hs ~6 m).
- Rough guide over 100 km of fetch: 3 m/s gives a calm sea (significant height ~0.3 m), 10 m/s a fresh sea (~2 m), 20 m/s a gale (~4 m, more over a longer fetch).
- `sea_level` moves the calm surface to that world height.
- Look: `absorption` and `scattering` per metre ([r, g, b]; clear tropical water absorbs less, coastal water scatters more), `subsurface` (glow through thin crests), `foam` and `foam_decay_s` (whitecaps), `wake_foam` (the foam floating hulls churn up as they move through the water or slam into it; 0 = none), `roughness`.
- Physics: bodies with a `buoyancy` component float on it; `density_kg_m3` (1025 sea, 1000 fresh) and `physics_cascades` (how many cascades they feel, longest first).
- `resolution` (64, 128, 256) and `cascade_m` (three decreasing patch sizes) set the simulation grid; each cascade can be at most resolution / 12 times larger than the next.

Every field is optional; the call is all or nothing (an invalid field changes nothing).
