# 2026-12-24: street lamps seen from the air at night (#5832)

**Done**
- **The report** (#5832, Linux x86-64, following #5777): flying a plane over a city at night, the street lamps' lights
  were gone unless the plane was close to the ground. The traffic lights still showed.
  - In the reporter's video the lamps' bright glows around the LS docks' hangars show at about 50 m up. From higher up
    at 04:01-04:02 there's no lamp light at all, and they come back as the plane comes down.
- **Cause** (`CEntity::ProcessLightsForEntity`): #5799 gave the traffic lights' coronas 667-1000 m at Draw Distance 4
  and their pools of light 0.8 of that. A street lamp kept its own ranges:
  - **Its corona:** its 2d effect's far clip times `CRenderer::GetLightRangeScale`.
    - That's 222 m for the lamps with a 100 m far clip: lamppost1 and 3, mlamppost, and most of the 72 models with
      such a light that the probe saw.
    - 333 m for the 150 m ones, 1000 m and up for the buildings' 450-900 m floodlights.
    - `CCoronas::Render` draws a corona full only out to half its range, fading over the rest, measured along the
      camera's depth. From 150-300 m up, the lamps below were dim or gone.
  - **Its pool of light:** `STATIC_SHADOW_DEFAULT_DRAW_DIST` times the scale, 89 m. Seen from above, the ground under a
    lamp was never lit.
- **Fix:** above PC's 1.8, a light with a shadow size (a light that lights the ground: the street lamps and the
  floodlights; the probe saw 6 and 8 m) gets:
  - a corona range of at least `CTrafficLights::GetCoronaRange()`;
  - a pool range of `TRAFFIC_LIGHT_SHADOW_RANGE_OF_CORONA` of that, as the traffic lights' pools have;
  - the pool's colour dimmed by `CRenderer::GetFogVisibility`, as the traffic lights' pools are, since the static
    shadows are drawn without the fog.
  - At 1.8 and below it's PC's, as `GetCoronaRange` ramps from PC's 50 m, so the pools start at PC's 40 m. Other
    lights keep their own range times the scale.
- **Room for them:**
  - `MAX_NUM_CORONAS` 1024 (512): views from 180-200 m over LS and SF downtown filled all 512, with up to 120
    registrations a frame finding none. With 1024 the same views used at most 568-577, and the flights 593.
  - `MAX_STATIC_SHADOWS` 512 (96) and `MAX_POLYBUNCHES` 16,384 (2,048, 1.8 MB): at most 292 static shadows and 5,743
    bunches at once.
  - Before this change, SF downtown seen from 200 m was already at 2,017 bunches, with pools left out (#5764's log).

**Learned**
- **Harness:** cloud1's scene hook (fixed camera, forced clock and weather, `CLOUD1_FLY`), the x86-64 port, headless
  sway at 2560x1440, Vulkan on the RX 5700 XT, the user's sa.ini graphics (Draw Distance 4, DrawDistanceToFog on).
  - A scratch `LITE3_SKY` held the player 10 m under the camera and forced `CRenderer::ms_bInTheSky`, as a plane's
    pilot. That matters because collision and IPLs stream around the player.
  - A scratch probe (not committed) logged, each frame:
    - the lamp lights processed, coronas, static shadows and bunches in use;
    - registrations that found no corona slot;
    - each lamp model's far clip and flags;
    - the CPU time of `CRenderer::PreRender`, `CCoronas::Render` and `CShadows::Update`/`RenderStaticShadows`.
- **The release's own time cycle** at night (sa_data_files) has a far clip of 400 m in EXTRASUNNY_LA and 800 m in
  SUNNY_LA. Views were taken in SUNNY_LA, CLOUDY_SF (1150 m) and SUNNY_VEGAS (1000 m).
- **The street lamps' pools are faint** on PC's data even up close: about +15 of 255 on the ground from 200-300 m with
  the fog. What shows most from the air is the coronas.
- **Cost:**
  - Frame times were taken under the GPU lock, flying north at 40 m/s for 30 s. Most rounds ran while other agents'
    unlocked tests shared the GPU, so they're noisy.
  - Means of the frame's ms:

    | flight | before | after |
    |---|---|---|
    | LS, 200 m | 6.00, 7.80 | 6.21, 7.85 |
    | SF, 250 m | 7.29, 6.40 | 6.07, 6.05 |
    | LV Strip, 250 m | 9.94, 7.66, 7.24, 10.24, 7.31 | 12.34, 13.69, 8.65, 11.36, 8.14 |

  - Over LV, the densest view, the later interleaved pairs give about +0.8 to +1.4 ms.
  - The per-stage CPU timers there, two pairs on a loaded machine, account for 0.4-0.6 ms of it:
    - `PreRender` (the lights' registration): +0.15-0.18 ms;
    - `CCoronas::Render`: +0.09-0.14 ms;
    - `RenderStaticShadows`: +0.14-0.33 ms. Part of that is the probe walking every bunch.
  - The rest is the GPU drawing the extra coronas and pools.
  - LS and SF show no measurable cost within the noise.
- **Evidence:** wiki `images/5832/`, BEFORE on top:
  - `lamps-air-lv-flight.mp4`: 20 s at 220 m over the LV Strip;
  - `lamps-air-lvs.jpg`, `lamps-air-ls3.jpg` and `lamps-air-ls3-crop.jpg` (a 1:1 crop);
  - `lamps-air-lsd.jpg`, `lamps-air-sfd.jpg`, `lamps-air-lsa.jpg`.

**Decided**
- "Street lamp" is a 2d effect light with a shadow size (the lights PC gives a pool on the ground), not a list of
  models.
- The pools dim with the fog as the traffic lights' do (#5777), so a lamp in the haze doesn't light the ground more
  than the haze shows it.

**Next**
- A draft for the user to test. If the LV cost matters, `RegisterCorona` and `StoreStaticShadow` find their slot by a
  linear search over the pool, and could use a lookup instead.
