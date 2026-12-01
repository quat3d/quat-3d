Reset the engine's frame profiler: clears the per-scope statistics, the frame counters and the finished `profile_capture` summaries (capture ids keep counting, so an old id reports "not found" rather than another capture's data). Returns `{reset: true, frame}`.

Use it before measuring a change: reset, make the change (or move the camera to the view in question), then read `profile_frame` or start a `profile_capture`, so the numbers cover only what happened since. A capture still recording is dropped too; start a new one afterwards.
