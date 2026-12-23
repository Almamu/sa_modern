# 2026-12-23: #5796's far plane for the effects, the user's white water and flicker (#5781)

**Done**
- **Far lights cut "depending on the angle"** (the user; lite1 traced it to #5796).
  - The scene wrote its depth with the far plane pushed past the far clip, but `EndFarClipBeyondFog` restored PC's
    before `RenderEffects`. The coronas, particles, water fog and the rest then depth-tested against the scene's depth
    with another projection.
  - With z = f/(f−n)·(1−n/d), n = 0.9 m, a far clip of 455 m and the plane pushed to 820 m, a corona at 300 m comes
    out as deep as the scene at 428 m. Anything up to 128 m behind its lamp hid it.
  - Measured at the Doherty garage at night (view A, bright lamp pixels in the upper frame): 1289 with
    DrawBeyondFarClip 0, 1262 with #5796 as it was, 1288 with the fix.
  - Fix (501f67069): `EndFarClipBeyondFog` now runs after `RenderEffects`. The fog still ends at the far clip, and
    CSprite's Im2D depth uses the scene's far plane (`CSprite::ms_fDepthFarClipZ`). `CalcScreenCoors` still culls at
    PC's far clip, and the volumetric clouds reach only to the fog's end.
- **The water's fog layers** (`CWaterLevel::RenderWaterFog`) are drawn unfogged. With the effects at the extended far
  plane, they could reach past the far clip that used to cut them. While the override is set they are now cut into
  32 m cells, and the cells wholly past the fog's end are left out (0af4b43a0).

**Learned**
- **Reproduction attempts:** a headless harness with a scratch probe recorded which map entities were drawn, then
  not, then drawn again within 60 frames.
  - Views: hovering 120–300 m over the Doherty safehouse with the camera bobbing, drifting forward at 10 m/s, and
    climbing from 30 m to 300 m at 5 m/s.
  - Conditions: weathers CLOUDY_SF (far clip 1150 m), EXTRASUNNY_SF and EXTRASUNNY_COUNTRYSIDE (1500 m), at noon,
    21:00 and dusk.
  - Builds: main, #5796, #5799, #5801 and all three.
- **No entity flicker.** The only toggles were things exactly at their draw-range edge (within ±1 m, at alpha ≈ 0),
  the same on main.
- **Single dark frames.** A frame-difference scan found one odd, darker, less-fogged frame per climb, at 37–50 s.
  It comes with a 150 ms stall, and #5799 or #5801 alone showed it too. Main didn't in three runs. Not traced.
- **No white water.** The water looked the same with DrawBeyondFarClip 0 and 1 in every view tried, and none of them
  had the water fog on. The water-fog cut is a guard, not a confirmed fix.
- **PC under wine:** zf1's harness stalled before the scene applied, so there's no PC comparison for these.

**Next:**
- The user's flicker and white water need the exact spot, time and weather, or a capture.
- The dark stall frame is worth tracing separately (streaming in the sky?).
