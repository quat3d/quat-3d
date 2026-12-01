Change the scene's weather. Every field is optional and omitted fields keep their values; `reset: true` starts from the defaults. The scene gets a weather entity the first time. Returns the new weather (as `weather_get`).

With `transition_s` (seconds of simulated time, up to 3600) the given fields ease from where they are to their new values, starting and ending gently, as a front arrives; the other fields keep evolving. Rain turns to snow through sleet. A later call without `transition_s` sets its fields at once and cancels the transition. The reply shows a running transition under `transition`.

The weather drives:
- the wind the grass bends in (gust fronts sweep downwind);
- the cloud cover, the clouds' drift and the clouds' shadows on the ground (scenes without a weather have no cloud shadows);
- wet surfaces: darker and glossier, with puddles on flat ground once `wetness` passes about 0.55 (on terrain they collect in hollows and drainage lines first, and grass gives way to them);
- snow lying on upward-facing surfaces (it also lowers the terrain's snowline);
- falling precipitation around the camera, at `precipitation` intensity: velocity-stretched rain streaks, tumbling snowflakes, or sleet (a mix of both) near freezing (about -2 to +6 C, from `temperature_c`). Wind blows it, splashes and snow puffs land on the first surface below, puddles ripple, distant sheets and haze fill the view. Nothing falls, and nothing gets wet or snowy, under roofs, trees or overhangs;
- lightning at `lightning` 0..1 (strikes a minute nearby: about 12 at 1), with flashes that light the scene and thunder after the sound's travel time. `weather_strike` adds a strike on demand.

How precipitation is drawn (on or off, intensity multiplier, splash density, ripples, far sheets, lightning, streak length) is the render settings' `precipitation` group (`render_settings_set`). A camera's `precipitation_view` component scales it for that camera.

With `accumulate` on (the default), surfaces change over simulated time. Rain soaks them within a minute or two. Snow settles at or below 1 C. Warmth melts snow into wetness, and dry weather slowly dries everything. For an immediate look, also set `wetness` or `snow` directly.

Examples:
- calm, clear morning: `{"wind_speed": 1.5, "gustiness": 0.1, "cloud_cover": 0.1, "precipitation": 0, "wetness": 0}`
- windy and wet after a shower: `{"wind_speed": 14, "gustiness": 0.8, "turbulence": 0.5, "cloud_cover": 0.75, "wetness": 0.85}`
- heavy rain: `{"precipitation": 0.9, "precipitation_type": "rain", "cloud_cover": 0.95, "wetness": 1}`
- snowy: `{"precipitation": 0.5, "precipitation_type": "snow", "temperature_c": -5, "snow": 0.8, "cloud_cover": 0.8, "wind_speed": 3}`
- a storm rolling in over a minute: `{"precipitation": 0.95, "cloud_cover": 1, "wind_speed": 16, "gustiness": 0.85, "lightning": 0.7, "transition_s": 60}`
- sleet: `{"precipitation": 0.6, "precipitation_type": "snow", "temperature_c": 1.5}`
