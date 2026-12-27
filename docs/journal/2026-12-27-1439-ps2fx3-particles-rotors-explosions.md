# 2026-12-27: PS2 Visuals: wheel sand and dust, rotor and propeller blur, explosion effects (ps2fx3, #5791)

The remaining visual rows of #5791's "Particles, objects, models, clothes and streaming" and "Vehicles, weapons,
collision and physics" sections. The rule, as before: port the PS2 only where its look was deliberate, and keep PC's
where the PS2 is cut down by its hardware.

**Done.**
- **Wheel sand and dust** (`Fx_c::AddWheelSand`, `AddWheelDust`), under PS2 Visuals:
  - the PS2's frame tiers: one frame in four beyond 20 m (`FX_WHEEL_FAR_DIST`), one in two beyond 8 m or with the
    player on foot, otherwise every frame. PC's Medium and up use one in two near and one in four beyond 8 m, so the
    PS2 has twice the sand near the player's car. FX quality Low keeps PC's thinning, as a player's choice.
  - Cars keep the full particle size. PC takes 0.7 of it.
  - The frames are `FX_FRAME_COUNTER`'s, already 25 a second since #4956, so the PS2's tiers emit as often a second as
    on the PS2.
- **Heli rotor and plane propeller blur** (`CHeli::Render`, `CPlane::PreRender`), under PS2 Visuals: the PS2's
  crossfade. A heli's still blades fade out and its blurred disc fades in (to 250) as the rotor spins up. A plane's
  propeller does the same with the engine's speed, the disc at most 150. PC always draws the still blades whole and
  hides the disc.
- **Explosion effects** (`CExplosion::AddExplosion`), for everyone (a PC bug). PC parents an explosion's effect to the
  exploding entity's RwFrame and, when the entity has no RwObject, made no effect and no sound at all. The PS2 parents
  it to the entity's own matrix and always makes both. Now an entity with no RwObject gets its effect at the
  explosion's position, as an explosion with no entity does. The entity's `CMatrix` isn't used as the parent: its
  RenderWare flags word is whatever the stack held, the cause of the Hydra's missing thrusters (SilentPatch's fix in
  `CPlane::PreRender`).

**Learned.**
- **PC's Maverick and Skimmer:** their `maverick.txd` and `skimmer.txd` hold `cargobobrotorblack128` as DXT1 with no
  alpha (raster format 565, no punch-through texel). PC's 9 other copies of it, and its 12 other rotor and propeller
  textures, are DXT3 with alpha, and every PS2 copy (PAL8 with alpha) has alpha. With the crossfade, the Maverick's disc drew as a grey square. That's probably why PC hides
  the disc. `CVehicle::ComponentAtomicHasTextureAlpha` checks the disc's textures. Where they have no alpha (those two
  models with PC's files), the PS2 crossfade isn't used and PC's blades stay. With the PS2 asset set (#5949) the
  disc's own textures are used and both fade. A data fix (the two TXDs with an alpha copy of the texture, from PC's own
  DXT3 copies) would let them fade with PC's files too.
- **The PS2's effects.txd:** the same 36 textures as PC's `effectsPC.txd`, at the same sizes. The colours are
  identical; alpha is off by 1 at most (the GS's 0-128 scale doubled). Its one extra texture, `gameleaf3_64`, is used
  only by the PS2's `tree_hit_leaf` system, which neither PC's nor the PS2's `object.dat` names. Not ported: no
  visible change.
- **The PS2's effects.fxp** (a finding, left out by the user's choice): apart from the source paths, it differs from
  PC's in `prt_wake`'s `circles` sprite rectangle (PS2 -0.5/0.5/-0.5/0.5, PC 0.1/-0.9/0.5/-0.5) and in the nitro
  systems' distances (cull 30 m vs PC's 50, LOD ends 30/30/20 vs 50/50/30). It also has `tree_hit_leaf`.
- **PCSX2 offsets** (PAL v1.03, measured by the value's decay): a heli's rotor speed at +0x8a8, a plane's engine
  speed at +0xa2c.

**Decided** (each row of the group):
- FX quality's per-particle skip: not ported. PC's High and Very High already emit every particle, as the PS2 does;
  Low and Medium are the player's choice.
- FX texture dictionary name: not ported, see above.
- Buoy full water check: kept PC's, physics (the user, 2026-12-27).
- MTB pedal anim in gear 0: not ported. The PS2's negative divisor turns the pedals backwards, a PS2 bug that PC fixed.
- Airliner flyovers over gang zones: not ported, left for the later gameplay setting (the user, 2026-12-27).

**Checked.**
- **Against PCSX2** (PAL v1.03, 3x, 1440x1080, the same camera, read back through PINE), headless Vulkan at 1440x1080,
  PC and PS2 Visuals:
  - a Police Maverick with its rotor held at 0, 0.12 and 0.22 (the maximum);
  - a Dodo with its engine held at 0, 0.15 and 0.25, from the front and from the side;
  - a Sandking driven off along Santa Maria beach.

  The PS2's car was spawned with the Lovefist cheat's model patched, as ps2veh1 did. The PS2's crossfade matches.
  Before the alpha-test change, the propeller's disc hardly showed on PC where the PS2's did.
- **The Maverick with PC's files:** under PS2 Visuals it keeps PC's whole blades, with no grey square.
- **The explosion:** a grenade explosion whose exploding entity is a building with no RwObject, from the scene hook.
  Main's build leaves only the scorch mark; with the fix, the fireball and smoke show.
- **Builds and checks:**
  - Linux x86-64 with warnings as errors, clang-tidy on the changed units, the headless null build, `tools/format.py`;
  - macOS arm64 (Metal);
  - Windows x64 and x86 (D3D9) with `tools/windows.py` on the laptop. Build only.

  No shader or renderer change, so `windowsrender.py` and the SPIR-V table are untouched.

**Then (the user's review):** the crossfade faded the blades out too far, and the disc hardly showed at 0.22.
- **The alpha maths** matched the PS2's: measured in PCSX2, a Dodo blade at the crossfade's 151 covers 62% (151/255 is
  59%), so the PS2's vehicle pipeline maps a material alpha of 255 to 1.0.
- **The cause:** the blades and the disc are alpha atomics. `RenderOneNonRoad` draws them in `RenderAlphaAtomics`
  after the vehicle's `Render`, where the alpha test's reference of 100 had already come back, so their faint texels
  were cut.
- **The fix:** `CVehicle::BlurCrossfadeRenderStates` turns the test off from `Render` until `ResetAfterRender`, while
  anything crossfades (a heli's blades below 255 or its disc above 0; a plane's see-through propeller parts).
- **Checked:**
  - back-face culling plays no part: vehicles already draw with none (`SetupRender`);
  - the Police Maverick at 0.12 now matches PCSX2's blades, and the Dodo's propeller matches at each speed;
  - at 0.22 the disc shows where it didn't before. It's still a little fainter than PCSX2's, and the rotor's angle
    differs between the two.
- **The Skimmer:** the PS2 fades every still propeller whether or not its pair has a disc. The Skimmer has
  `static_prop` and `moving_prop2`, one of each pair, so its propeller stayed whole while the disc faded in. The check
  for the disc's alpha now covers the whole plane: either every disc has alpha and every pair crossfades, or PC's
  look is kept.
