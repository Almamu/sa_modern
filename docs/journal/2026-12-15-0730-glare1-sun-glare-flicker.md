# 2026-12-15: the sun's flare and SunGlare flicker at PC's 25 fps pace at every frame rate (glare1, #4956)

The user (2026-12-15): make the sun glare's random flicker frame-rate independent, naming `CWeather::Update`'s
`SunGlare *= 1.0f - (CGeneral::GetRandomNumber() & 31) * 0.007f`, drawn every frame.

**What shows on screen.** Nothing PC draws follows `CWeather::SunGlare`:
- `CVehicle::DoSunGlare`, the cars' glints, has no caller (in our matching source, so not on PC either);
- `CEntity::ProcessLightsForEntity`'s `ET_SUNGLARE` effects: no model in gta3.img, gta_int.img, player.img or
  cutscene.img has one (their 2dfx sections hold types 0, 1, 3 and 6-10, never 4);
- `CWaterLevel::CalculateWavesForCoordinate`'s highlight: only the `WATERLAYER_HIGHLIGHT` layer uses it, and
  `RenderHighDetailWaterTriangle`/`Rectangle` draw only the main and second layers.

A scene with the sun in view showed no change from frame to frame with it (frame grabs against the logged factor). The
sun's flicker that does show is its **lens flare**: `CCoronas::Render` multiplies a flare's brightness (the sun's, and
the headlights') by `GetRandomNumberInRange(0.7f, 1.0f)` every frame it's drawn. Over the dark sea the flare's sprites
followed that factor (correlation 0.98 with the grabbed frames' brightness).

**Fix.** Both now draw their factor once per 40 ms of the game clock (PC's 25 fps frame) and keep it until the next:
- `SunGlare` on a frame that starts a new 40 ms (`SUN_GLARE_FLICKER_FRAME_MS`), as #5194's lightning;
- the flare per corona slot (`CORONA_FLARE_FLICKER_FRAME_MS`), on its first frame of each 40 ms.

At 25 fps (and slower) every frame starts a new 40 ms, so the draws are PC's, frame for frame. Kept in both, though
`SunGlare`'s has no visible effect: the user asked for it, and it keeps the variable PC's at every rate for anything
that reads it.

**The random numbers.** PC drew one `rand()` a frame for `SunGlare` and one per flare a frame. Above 25 fps these are
drawn once per 40 ms, so what other systems draw after them isn't PC's sequence. Accepted, as for #5594's film grain:
it never was the same across frame rates, and at 25 fps nothing changes.

**Measured.** x86-64 Linux port (clang, Release) with `scene-hook.patch` and a scratch block (not committed):
- a fixed 1000/R ms game frame in `CTimer::Update` (uncapped: the port's own clock);
- both factors logged every frame.

The scene: the sea off Santa Maria Beach (880, -2160, 12), 18:00, extra sunny LA, the sun in view with its flare
across the water. 10 s of game time after the scene settled. Headless, isolated:
- bwrap, SDL offscreen on the GPU (/dev/dri only, no input devices);
- HOME, XDG_* and GTASA_USER_DIR in a scratch folder, a short XDG_RUNTIME_DIR;
- `GTASA_PORT_SELECT=skip`.

| run | frames/s | flare: changes/s | flare: mean | flare: sd | SunGlare factor: changes/s | SunGlare: mean | SunGlare: sd |
| --- | --- | --- | --- | --- | --- | --- | --- |
| before, 25 fps | 25.1 | 25.0 | 0.852 | 0.089 | 23.9 | 0.895 | 0.066 |
| before, 30 fps | 30.1 | 30.0 | 0.850 | 0.086 | 29.5 | 0.892 | 0.065 |
| before, 144 fps | 144.1 | 144.0 | 0.850 | 0.088 | 140.7 | 0.893 | 0.065 |
| before, uncapped | 1,523 | 1,522.9 | 0.851 | 0.086 | 1,475.8 | 0.891 | 0.065 |
| after, 25 fps | 25.1 | 25.0 | 0.846 | 0.086 | 24.3 | 0.890 | 0.065 |
| after, 30 fps | 30.1 | 25.0 | 0.839 | 0.082 | 24.3 | 0.890 | 0.062 |
| after, 144 fps | 144.1 | 25.0 | 0.849 | 0.088 | 24.1 | 0.886 | 0.063 |
| after, uncapped | 1,452 | 25.0 | 0.854 | 0.079 | 24.2 | 0.891 | 0.065 |

- **Changes:** frames whose factor differs from the frame before's. `SunGlare`'s draws repeat the last value 1 time in
  32, hence 24.x rather than 25.
- **Mean and spread:** the same before and after, at every rate (expected: 0.85 and 0.087 for the flare, 0.891 and
  0.065 for `SunGlare`). Only the pace changed.
- **25 fps:** the fixed build drew both on every frame after the scene was up, which is PC's code path.
- **Runs can't be compared value for value:** two runs of the unchanged build already differ from the 5th frame (the
  loading's random draws follow the wall clock), even with `GTASA_SCENE_REPEATABLE`.

Evidence (in the PR, files in the wiki repo's `images/4956/`):
- a 2x2 video (BEFORE/AFTER, 25 and 144 fps, 4x slower than real time);
- a chart of the flare's factor over 1 s.

Left as it was: the water's highlight texture shift (`TextureShiftHighLightU/V`, a random 0-0.01 every frame), which
belongs to the same unused highlight layer.
