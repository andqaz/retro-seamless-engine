# Pace — timing on a fast PC

A limiter schedules the next frame. A simulation tick advances the game. Some old engines couple these operations, so an impressive FPS number can coexist with broken movement or animation.

## Presentation clock

The compatibility clock reads the high-resolution performance counter. The nominal period in ticks is counter frequency divided by target FPS. The limiter uses a waitable timer for the long part of the delay and a short final wait. After a long interruption it moves the deadline forward to avoid a burst of catch-up frames. The clock does not replace time for sound or game logic.

| Cap | Target frame interval |
|---|---|
| 30 FPS | 33.33 ms |
| 60 FPS | 16.67 ms |
| 100 FPS | 10.00 ms |
| 120 FPS | 8.33 ms |

## Compare two profiles

1. Select a repeatable save. Keep screen mode, resolution, refresh rate and frame cap fixed.
2. Enable interval recording where offered. Warm up the same camera movement before each run.
3. Keep the game in the foreground. Background limits can change the result. Record one minute at each setting.
4. Compare median and slow frame intervals, including spikes above 50 ms. Repeat at least twice.
5. Check a scripted door, character movement and speech against the original. Restore the game’s intended cap if its simulation speed changes.

These are target intervals, not a performance benchmark. The gallery contains no FPS measurement.

[Clock](../../compat/frame_clock.hpp) · [Trace](../../compat/frame_trace.hpp)
