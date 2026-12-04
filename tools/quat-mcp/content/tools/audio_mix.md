Read the scene's audio bus mix: the volume and mute of each bus (`master`, `music`, `sfx`, `ui`, `ambience`). Every `audio_source` plays on one bus (`sfx` unless its `bus` says otherwise), and the master bus scales everything.

Returns `{buses: {<bus>: {volume, muted}}}`. Volumes are linear gains (1 = unity, 0.5 is about -6 dB). The mix is scene data: it is saved with the scene, and changes made during play revert when play stops.
