# 2026-12-23: street lights and traffic lights no longer pop in close by at night (#5777)

**Done**
- The report (#5777, Linux x86-64): at Draw Distance 4.0 (#5729), street lights and traffic lights "pop in at a very
  short distance". The user, on the issue: the lights have ranges of their own that Draw Distance doesn't touch.
- **Cause 1: the corona pool was full.**
  - `CCoronas::aCoronas` has `MAX_NUM_CORONAS` slots (PC's 64). `RegisterCorona` drops a light when none is free.
  - Buildings have night lights of their own: 2d effects with a far clip of 800-900 m (149 of the 249 lights on the
    models an SF downtown drive drew). Each one takes a slot as soon as its building is drawn, and at 4.0 far more
    buildings are drawn than at PC's 1.8.
  - On an SF downtown night drive at 4.0 (main), all 64 slots were taken for the whole 3 minutes. About 4,600 to 5,000
    registrations a second found no slot, so a street lamp or traffic light near the camera lit only when a far
    light let its slot go. That was the "popping in close by".
  - PC had it too, less: the same drive at Draw Distance 1.8 without DrawDistanceToFog filled the 64 now and then,
    about 180 registrations a second finding none (5,000 at 4.0).
- **Cause 2: the lights' own ranges** (PC's too):
  - a 2d effect light's corona: its far clip (street lamps 100 m; most others 30-300 m), full up to half of it and
    fading out over the rest (`CCoronas::Render`);
  - traffic lights' coronas: `TRAFFIC_LIGHT_CORONA_RANGE`, 50 m;
  - the pools of light on the ground (static shadows): `STATIC_SHADOW_DEFAULT_DRAW_DIST`, 40 m;
  - point lights (what lights a car or a ped near a lamp): kept within their range plus 15 m of the camera.
  - PC's vehicle lights already scaled with the setting (150 m × `TheCamera.LODDistMultiplier`), as did the
    traffic lights' lit lenses (`CBrightLights` divide the distance by it).
- **Fix:**
  - `MAX_NUM_CORONAS` 512, `NUM_POINTLIGHTS` 64 (PC's 32).
  - `CRenderer::GetLightRangeScale`: the setting over 1.8, at least 1 (2.22 at 4.0), the way #5729 scaled the near
    scan. It scales:
    - the 2d effect lights' corona ranges (on, off and the coordinate updates) and their pools of light, and the sun
      glare corona (`CEntity::ProcessLightsForEntity`);
    - the traffic lights' corona and pool (`CTrafficLights::DisplayActualLight`);
    - the corona reflections' greatest range (`CCoronas::RenderReflections`);
    - the point lights' camera window (`CPointLights::AddLight`).
  - At 1.8 and below everything is PC's.
  - A corona whose range is scaled is marked (`FogDims`, a new `RegisterCorona` argument) and dims with the time
    cycle's fog (`CRenderer::GetFogVisibility`: 1 before the fog start, 0 at the far clip), so a light out in the fog
    doesn't shine through it.

**Learned**
- **Harness:** fog1's (from vkft1): the x86-64 port in bwrap with scratch HOME/XDG/GTASA_USER_DIR, no input devices,
  on the RX 5700 XT through a headless sway at 2560x1440. The user's sa.ini graphics: MSAA 4x, FXAA, SmoothGradients,
  Draw Distance 4, with DrawDistanceToFog on. Uncapped, 3 minutes from the route's start, every run under
  `.gpu-measure.lock`. A scratch probe (not committed) logged each frame's coronas, point lights, static shadows and
  bunches in use, and every light's far clip.
- **Pools with the fix** (most at once):

  | drive, 23:00 | coronas | point lights | static shadows | shadow bunches |
  |---|---|---|---|---|
  | SF downtown, main | 64 (full the whole time) | 16 | 16 | 403 |
  | SF downtown, this change | 227 | 24 | 25 | 486 |
  | LV Strip, this change | 234 | 26 | 36 | 437 |

  The static shadows (96) and bunches (2048) #5768 raised are enough.
- **The time cycle's fog at night**: it starts at about 90 m and the far clip is 800 m, so lights out to 220 m dim
  by up to about a fifth.
- **Frame time**, SF downtown night drive, fps (p50 ms):
  - Vulkan: main 238.0 (3.90) and 258.2 (3.80); this change 253.9 (3.84) and 252.8 (3.84). No cost measurable: the
    run-to-run noise is larger.
  - GLES2: main 298.2 (3.17); this change 289.1 (3.37), about 0.2 ms.
- **Evidence:** wiki `images/5777/`: lights-sf-night-drive.mp4 (45 s, BEFORE on top), lights-lamps.png,
  lights-traffic.png; the Fixes-Visuals entry "Street lights and traffic lights pop in close by at night".
- **Builds:** the gates (Windows x86 and x64, Linux, macOS arm64; macOS x86_64's runner timed out on Homebrew) and
  the user's Mac (arm64).

- **Traffic lights at the street lamps' range** (the user, testing the drafts: "traffic lights are still drawn
  too close, can we increase the distance to something like the normal lights?"):
  - With the scale alone they came on at 111 m (PC's 50 m × 2.22), the street lamps at 222 m (100 m × 2.22).
  - Their coronas now take the street lamps' 100 m times the scale: `TRAFFIC_LIGHT_CORONA_LAMP_RANGE`, reached
    from PC's 50 m over `TRAFFIC_LIGHT_CORONA_RANGE_RAMP` (Draw Distance 1.8 to 2.7), so it doesn't jump just past
    1.8. At 1.8 and below it's PC's.
  - Nothing else in `CTrafficLights` or `CEntity::PreRender` limits them by distance. Their lit lenses
    (`CBrightLights`) already reached 60 m × `TheCamera.LODDistMultiplier`, 240 m at 4.0. The walk signs
    (`CShinyTexts`, 60 m) now scale too. Both pools go from PC's 32 to 128: the drive used at most 18 lenses and 1
    sign.
  - The pools of light under them already took the street lamps' 40 m × the scale.
  - The fog dims them by about a fifth at 222 m on a night with an 800 m far clip.
  - **Checked:** a scratch probe logged the farthest traffic-light corona drawn with some brightness each frame, on
    the SF downtown night drive (Vulkan, headless, under the GPU lock). Before: 69 m (p50), 100 m (p90), 108 m
    (p99). After: 166 m, 211 m and 218 m, at most 220 m. Wiki `images/5777/`: lights-traffic-drive.mp4 (111 m on
    top, 222 m below) and lights-traffic-range.png.

**Decided**
- No sa.ini setting: the cost is within the noise.
- The light pools take the same scale as the coronas, so a lit street's pools reach as far as its lamps.

**Next**
- The grass (the reporter's follow-up) is its own pull request: the plant manager's range and the grass's fade.
