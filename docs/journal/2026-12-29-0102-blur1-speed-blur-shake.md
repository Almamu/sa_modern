# 2026-12-29: the speed blur's shake moves smoothly at high frame rates, PS2 Visuals and PC (blur1, #6016)

The user's report (#6016): with PS2 Visuals on, the speed effect at speed shakes far too hard at 2560x1440 and 140+ fps,
on Vulkan and GL alike. With it off, PC's shows the same kind of shake, far weaker. Then the user clarified: a still frame
looks fine, but the motion across frames doesn't. On an NRG-500 at top speed the horizon looks horrible.

**Learned.**
- **A still frame's strength matches the PS2.** The PS2's own `SpeedFX(1.0)` was filmed in PCSX2 2.8.2 (Software
  renderer, the PAL ISO) through `m_bSpeedFXTestMode` (0x66C840). The port's was taken with the scene hook's `fx-speed`,
  at the same Grove Street camera. The measure is the mean absolute grey difference from a clean frame, on frames
  downscaled to 640x448:
  - Port: 8.3 at 1440x1080 and 8.7 at 2560x1440, the same at 30 and 140 fps.
  - Blurred to the same detail (σ 1.5): PCSX2 6.04, the port 6.03.

  So the pixel amounts are scaled from 640 correctly, and the strength has no resolution bug or frame-rate bug.
  On the PS2, `CPostEffects::Render` only draws the effect when the camera mode allows it (behind the car, on a string,
  first person). The on-foot capture needed the `beqz` on `m_bSpeedFXUserFlagCurrentFrame` at 0x51570C cleared in RAM.
- **The speed can't push it further.** `FX_SPEED_VARS`' last band starts at 1.0, so every speed from 1.0 up gives the
  same 5 passes and shake of 3. The NRG-500 at its top speed (about 1.06) and a fast car look the same.
- **In motion the difference is when the shake changes.** On the PS2, each frame's shake is shown for the whole 25 fps
  frame, and everything else in the picture jumps on with it. In the port at 140 fps:
  - The world moves smoothly. PS2 Visuals' shake (held one PS2 frame, 40 ms) hopped 25 times a second on top of it.
  - PC's shake took new values every frame (143 a second), which the eye merges into a fine shimmer. That's why PC's
    looked weak.
  - Measured on an NRG-500 held at 1.06 down LSIA's runway (a scratch `GTASA_SCENE_RIDE` in the scene hook, behind-bike
    camera), as the change in the horizon band from frame to frame:
    - PS2 Visuals: on the hop frames the band changed 5.7 times as much as on a median frame (CV 0.62).
    - PC: the band changed by 2.5 on every frame, against 1.4 once the fix below smooths it.
- **The 40 ms hold itself was off at 30 and 60 fps.** "40 ms since the last shake" gave new values every other frame at
  30 fps (15 a second) and every third at 60 (20 a second), not 25. The PS2 Visuals grain's noise has the same pattern
  (`PS2Grain`), left as it is.

**Done.**
- **PS2 Visuals (`PS2SpeedFX`):** a new shake is drawn on each 40 ms step of the game clock (`CTimer::IsNewStepSince`),
  so 25 times a second at any frame rate. Over the 40 ms the picture moves from the last shake to the new one, as
  smoothly as the rest of the picture. At 25 fps every frame shows one of the PS2's shakes, a frame after it was drawn.
  Per-frame change at 140 fps: max/median 5.7 → 1.8, CV 0.62 → 0.22, with the same total motion (1.80 → 1.89 a frame).
- **PC (a plain fix for everyone):** the same scheme with `SPEED_FX_SHAKE_FRAME_MS` (40 ms, PC's frame at its 25 fps).
  It was 143 new shakes a second at 140 fps; now it's 25, moving smoothly between them.
- **Evidence:** side-by-side videos (PS2 in PCSX2 | before | after) of the NRG-500 at top speed at 140 fps, in real time
  and at quarter speed, for PS2 Visuals and for PC. Also the still frame against PCSX2. All in the wiki's `images/6016/`.

**Next.** The user tests the draft: whether the smooth movement reads right, or the PS2's hard 25 Hz hops are wanted.

## Later the same day: at the real top speed, and soft ghosts

- **Why the first tests showed no shake.** The user tested and found it still too strong. On the LV Strip both versions
  topped out at 0.91, below the shake bands. That's cull.ipl's speed-cap zones (flag 0x4000,
  `ATTRZONE_EXTRAAIRRESISTANCE`): `CCullZones::DoExtraAirResistanceForPlayer` multiplies the player vehicle's drag by
  `CVehicle::m_fAirResistanceMult` in `CPhysical::ApplyAirResistance`. The PS2 has the same function, at 0x3078D0. The
  zones cover city streets: the Strip, LV's grid, LS downtown, SF downtown.
- **Measured with the zones off on both sides** (test-only switches: an env var in the scratch tree, and the function
  made to return false in PCSX2 through PINE). The same inputs give an NRG-500 at 1.12 on the PS2 and on the port, both
  in the top band. The effect's amount and its frame-to-frame change match:
  - the fine detail left by the blur: 0.56 PS2, 0.55 port;
  - the frame-to-frame change it adds: +3% PS2, +4% port at 30 fps.

  The one difference: without the effect the port's picture has about 1.6 times the PS2's fine detail. The PS2's ghost
  copies are soft 640x448 pictures, the port's were sharp full-resolution copies, so the same shake stood out more.
- **Done (the user: "try it").** `PS2SpeedFX` draws its passes from a 640x448 copy of the frame. The frame is halved
  (bilinear, 2x2) while it stays at least twice that, brought to 640x448 in the back buffer's corner with a pixel more
  each way, copied into `ps2ScratchRaster`, and then drawn back over the corner from Render's copy.
  `PS2MakeScratchRaster` now makes the scratch for radiosity and the speed blur both.
  - A still frame at speed 1.0 still matches PCSX2: 5.95 against 6.04.
  - At top speed the effect no longer adds frame-to-frame change beyond the picture's own: relative change 1.15 against
    1.16 with the effect off at 30 fps (1.21 before), and 0.74 at 140 fps (0.81 before).
  - PC's look is unchanged.
