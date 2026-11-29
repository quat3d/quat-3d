Strike lightning on the next rendered frame: a branching bolt from the cloud base to the ground, a flash that lights the scene and the sky, and thunder that arrives after the sound's travel time (about 3 s per km).

Every field is optional:
- `seed`: the bolt's shape and its flicker. The same seed gives the same strike.
- `bearing`: the world direction `[x, z]` from the camera. Omit it to strike ahead of the camera.
- `distance_m`: 0 to 4000. Omit it for a random distance between 400 and 4000 m.

Strikes also happen on their own while the weather's `lightning` is above 0 (`weather_set`); this tool adds one on demand, for example to show a storm or to time a flash in a capture. The render setting `precipitation.lightning` turns lightning off altogether.

Example: a close strike straight ahead: `{"seed": 3, "distance_m": 900}`.
