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

- **Traffic lights at lamppost2's range** (the user, with 222 m: "i do see normal lights farther than traffic
  lights in the game"). A scratch probe counted, for every light drawn at night, its model and how far out it was
  drawn (#5799 with #5796, DrawBeyondFarClip off, Vulkan, 2-minute LS and SF drives at 23:00):
  - lamppost2 is the light drawn most: a quarter of all (LS 25%, SF 28%). Its 300 m light was drawn out to 660 m.
  - mlamppost, lamppost1 and 3, Streetlamp1 and 2, the billboards and the traffic lights' own 2d effects have
    100 m (drawn to 220 m); the bollards 180 m (244 m); the coast's lamps 150 m (328 m); the buildings' lights
    450-900 m (out to the far clip).
  - So `TRAFFIC_LIGHT_CORONA_LAMP_RANGE` is lamppost2's 300 m: 667 m at 4.0, still reached from PC's 50 m over
    Draw Distance 1.8-2.7.
- **Far lights cut depending on the angle** (the user's second report, with #5796 in the build):
  - A probe logged, on a fixed spot with the camera turning 15°/s for 40 s, every bright corona inside the screen
    that wasn't drawn the next frame, and why. There were few: 4 with DrawBeyondFarClip on, 2 off.
  - Lights whose entity stopped being drawn while they were on screen: about 175 either way (occlusion, and each
    entity's own draw range, as on PC); those fade out over 0.35 s.
  - #5796 draws the scene with the far plane pushed out and the coronas after it with PC's (their sprite depth,
    CSprite's ZBufferVal, from CDraw's far clip), so a corona's depth is a little deeper than the scene's. In
    theory that hides a far light in front of a surface close behind it. Two still views of downtown from the
    Doherty garage showed the same coronas with DrawBeyondFarClip on and off. A slow full turn
    there (10°/s, 36 s, recorded) with #5796 pushing the far plane 138-450 m out (median 308) showed no
    systematic loss either: the frames' bright pixels averaged 472 with it on and 385 off, and the biggest
    differences were a police helicopter's searchlight in one run. So #5796's depth isn't shown to cut lights; the
    explanation was withdrawn.
  - **Left open:** the angle-dependent losses found are PC's own. A corona is only registered while its entity is
    drawn (occlusion, and each entity's draw range, which DrawDistanceToFog's pixel test shortens for thin lamp
    posts); one going off screen fades out, and fades back in over 0.35 s when it comes back
    (`CRegisteredCorona::OffScreen`); and one deeper than the far clip isn't drawn (`CSprite::CalcScreenCoors`),
    which a far light crosses as it moves from the screen's edge to its middle. Not changed here.

**Decided**
- No sa.ini setting: the cost is within the noise.
- The light pools take the same scale as the coronas, so a lit street's pools reach as far as its lamps.

**Next**
- The grass (the reporter's follow-up) is its own pull request: the plant manager's range and the grass's fade.
