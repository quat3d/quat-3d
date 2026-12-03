Sample the water's orbital velocity (m/s, world `[x, y, z]`) at the ocean surface over `{x, z}`, or at `{points: [[x, z], ...]}` (at most 1024; every x and z within ±1 000 000 m). It comes from the deterministic CPU wave model, every cascade at the current wave time: `{velocity: [x, y, z]}` or `{velocities: [[x, y, z], ...]}`.

This is the moving water that floating bodies with `buoyancy.wave_relative` (the default) drag through. Under a crest the water moves with the waves; under a trough it moves back. The speed is about the wave height times its angular frequency. Use it to see why flotsam drifts and bobs as it does, or to drive effects (spray, a fishing line) from the water's motion.

Points take the same form as `ocean_height`, and errors name the bad point, e.g. `points[3]: x: expected a number in [-1000000, 1000000]`.
