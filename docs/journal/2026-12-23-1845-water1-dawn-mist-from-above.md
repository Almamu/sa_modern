# 2026-12-23: the water's dawn mist seen from above (#5811)

**Done**
- **The user's white water** (2026-12-22: "go up with the jetpack [over Doherty], sometimes water renders almost like
  white"). It's `CWaterLevel::RenderWaterFog`, PC's dawn mist on the water:
  - From 05:00 to 07:00 (peak at 06:00), the time cycle's water-fog column (`timecyc.dat`'s last one) is 70 in
    SUNNY_SF and 100 in CLOUDY_SF, RAINY_SF and FOGGY_SF. It's 0 in EXTRASUNNY_SF and at every other hour. That's the
    "sometimes".
  - `CWeather::WaterFogFXControl` (the value × 1.4, at most 1) scales `m_WaterFogDensity`'s 26 layers. Each is a
    white sheet of alpha 5, stacked over `m_fWaterFogHeight` (12 m) above every water area drawn that frame, drawn
    unfogged.
  - From above the fog, every line of sight down to the water crosses all of them, as many as at the horizon. That's
    about 40% white before the colour filter, which pushes it close to full white. The higher the camera, the more of
    the bay is under it.
- **Shown headless:** x86-64 port, Vulkan, the user's sa.ini, 06:00 SUNNY_SF, 150 m over the safehouse. The same frame
  with `RenderWaterFog` skipped (a scratch switch) has the bay its normal fogged colour.
- **Fix (c05c32abd):** above the fog's top, each volume's layers thin out with height, down to none
  `WATER_FOG_THIN_HEIGHT` (100 m) higher.
  - The last layer drawn takes the fraction left in its alpha, so the mist fades smoothly while climbing.
  - The layers left keep PC's whole 12 m, so a boat or a pier in the fog still has some in front of it.
  - With the camera in the fog or below its top, PC's layers are drawn as they were.
  - It sits on fog1's cells (#5796), which it leaves as they are.
- **Evidence:** a 40/80/150/300 m grid, the 150 m pair and a 30-280 m climb video, main against the fix, in the wiki's
  `images/5811/`.

**Learned**
- **PC has it:** this is PC's code, which no port or fix had touched. The port draws it with the same states:
  `CPostEffects`' immediate-mode states, z test on, Im3D vertex alpha. Not run on PC itself: there's no PC harness
  on this machine.
- **Not #5796's:** main before it shows the same. fog1's guard (0af4b43a0) only drops the cells past the fog's end.
- **The water-fog latch** (`CWeather::Update`, `bMaximumWaterFogIntensityReached`):
  - When the value jumps straight to 95 or more (a save loaded at 06:00 in CLOUDY/RAINY/FOGGY_SF, a time skip), the
    first frame sets the latch while the processed value is still 0. The `<= 0` test clears it again, so the value
    never rises while it stays at 95 or more.
  - The mist only comes up once the value drops back under 95, a few game minutes later.
  - Headless scenes hold the clock at 06:00, so only SUNNY_SF (peak 70, never latched) shows the mist there. It's
    PC's logic, left as it is.
- **The scene hook's weather is forced every frame**, so weather blends weren't tried. The mist follows the
  interpolated value, so a blend into or out of an SF weather at dawn just scales the layer count.

**Next**
- The user to try the draft. If the mist should stay further up (or go sooner), the only number to tune is
  `WATER_FOG_THIN_HEIGHT`.
