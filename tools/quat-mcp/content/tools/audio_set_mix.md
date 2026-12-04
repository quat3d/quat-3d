Set bus volumes and mutes in the scene's audio mix, for example to balance music under effects or to silence a bus while testing. Give only the buses and fields to change: `{"buses": {"music": {"volume": 0.4}, "ui": {"muted": true}}}`.

- `volume`: linear gain from 0 to 4 (1 = unity, 0.5 is about -6 dB, 2 about +6 dB).
- `muted`: silences the bus and keeps its volume for when it is unmuted.

The mix is saved with the scene (`scene_save`). Changes made during play revert when play stops, like the rest of the scene. Scripts do the same with `audio.set_bus(name, {volume, muted})`. Nothing changes when the request is invalid. Returns `{buses}`, the whole mix after the change.
