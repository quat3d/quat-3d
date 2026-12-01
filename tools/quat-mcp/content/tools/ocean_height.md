Sample the ocean surface's world height at `{x, z}`, or at `{points: [[x, z], ...]}` (at most 1024), from the deterministic CPU wave model that buoyancy uses: `{height}` or `{heights: [...]}`.

Use it to place things on the water (a buoy at `height`), check how rough the sea is at a spot, or verify that a floating body sits where the waves are. Heights include every wave cascade at the current wave time.
