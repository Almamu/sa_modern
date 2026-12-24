# 2026-12-24: the frame time over Los Santos at 250 m in clear weather (#5827)

**Done**
- **Reproduced** cloud1's finding (#5821's journal): flying north over Los Santos at 250 m at 18:30 in the weather blend
  13 → 7, 9-15 ms a frame with few volumetric clouds in view, about 3.5 ms once past downtown. Measured headless on the
  x86-64 port, RX 5700 XT (RADV), the user's sa.ini (Vulkan, 2560x1440, MSAA 4x, FXAA, Smooth Gradients, Draw
  Distance 4, DrawDistanceToFog), with cloud1's scene hook and a scratch switch for each piece of the frame, the camera
  stopped over downtown (y -2080) for the measurements.
- **It isn't the clouds.** Each piece switched off in turn for 4 s, median frame time, the blend 13 → 7:

  | Off | ms | | Off | ms |
  | --- | ---: | --- | --- | ---: |
  | nothing | 9.6 | | water | 9.2 |
  | volumetric clouds | 9.1 | | coronas | 9.0 |
  | `CClouds::Render` (low clouds, moon, stars) | 9.1 | | effects (`g_fx`) | 9.2 |
  | `RenderBottomFromHeight` | 9.4 | | rain | 9.2 |
  | moving fog | 9.3 | | sun reflection | 9.3 |
  | sky polys | 9.1 | | stencil shadows | 9.2 |
  | water mist (`RenderWaterFog`) | 9.3 | | **the map's entities** (`RenderEverythingBarRoads`) | **5.5** |
  | horizon, roads | 9.3 | | **the sorted list** (`RenderFadingInEntities`) | **6.2** |

  #5815's low cloud fade leaves none at 250 m (they're 40-142 m up, gone 60 m above).
- **What it follows:** the weather and the place, not the height or the blend.
  - Same point at 250 m: EXTRASUNNY_COUNTRYSIDE (13) 12.2 ms, the blend 9.4, CLOUDY_SF (7) 5.9, CLOUDY_LA (4) at noon
    3.4. The far clip and the fog's start set how far DrawDistanceToFog draws (#5729): 941 entities in the map's
    list and 1,093 in the sorted list in 13, 215 and 29 in 4.
  - The blend at 150 m: 11.8 ms; at 350 m: 5.3. 150 m costs more than 250 m; cloud1's other heights were other
    weathers.
  - Settings, 13 at 250 m: DrawDistanceToFog 0 → 4.3 ms (523 entities, 18 sorted); all of PC's (Draw Distance 1.8,
    no DrawDistanceToFog, FogFadePercent, FogFadeInMs, DrawBeyondFarClip) 4.6. FogFadePercent 0, FogFadeInMs 0 or
    DrawBeyondFarClip 0 alone: no change.
  - The sorted list's 1,093: 849 draw-last models (the palms and trees, IDs 615-792, 400-1,200 m away, about 12 m
    across, 20 pixels or so) and 461 fading ones (of which 183 are three quarters in the fog).
- **What it costs: draw submission, not the GPU.**
  - Not fill: GL ES 2 10.5 ms; 1 sample and 8-bit targets 11.7; Render Scale 0.5 11.1.
  - Per-frame waits (a scratch tally of `PortWaitNote`'s waits): the main thread waits 3.3-4 ms for the render
    queue's thread to finish the frame, the queue's thread 1.3 ms for the main thread; the GPU's fence and the
    swapchain under 0.1 ms. Both threads are 70-75% busy (perf).
  - perf (cpu-clock, frame pointers): on the main thread `CVisibilityPlugins::InsertEntityIntoSortedList` alone was
    8.5% of both threads' samples, about 1.5 ms a frame: PC's `InsertSorted` walks the list from its nearest entry
    for each insert, 1,100 of them. On the render queue's thread, `vk::PrepareDraw`'s pipeline key (a heap string of
    some 70 bytes) and its lookup in a `std::map<std::string, VkPipeline>` (memcmp at each level) were a fifth of the
    thread.
- **Fix (no change to what's drawn):**
  - `VisibilityPlugins.cpp`: the sorted entity list's insert finds its place by bisection over an array of the
    list's links in order (`InsertIntoAlphaEntityList`, `CLinkList::InsertBefore`): the first link as far or
    further, the place `InsertSorted` finds, so the list and its order are PC's.
  - `RQVKState.cpp`: a 64-slot cache of the pipelines draws found, by the shader's id and the pipeline state byte
    for byte (the state is cleared first, padding included), looked at before the key and the map; emptied when
    `WarmDrain` replaces a linked pipeline with the whole one, which is the only time the map's pipeline for a key
    changes.
- **Measured** (camera held over downtown, 13 at 250 m, alternating 3 s windows): main 11.4 ms (11.0-11.6), the
  sorted list's fix alone 10.0, both 9.5 (9.3-10.3); with both, the main thread's wait for the render queue went from
  3.5 to 1.7 ms a frame. The issue's flight (clean builds of main before #5825, so with its cloud bank): 9.6 → 8.9 ms
  mean over downtown, 3.8 → 3.5 past it, 7.1 → 6.4 over the whole flight (p99 37.9 → 34.1). The held frame with the
  volumetric clouds off (their placement is random) is the same pixel for pixel. Evidence in the wiki's
  `images/5827/`; PR #5839.

**Learned**
- Over a city in clear weather the port is bound by submitting 2,000-odd draws a frame, on both threads, at any
  resolution. The GPU waits. What's left after this is spread thin: the render queue's per-command handoff, the
  CPU-side vertex arrays some meshes are drawn from (copied into the queue each draw: `ArrayState::SetupVertexState`'s
  memmove, 4% of the main thread), the push descriptors and vertex buffer binds of each draw.
- Run-to-run noise on this machine is ±1.5 ms for a CPU-bound scene, and much more once other agents' unlocked
  headless tests share the CPU (from 2026-12-24 only measurements take the GPU lock): the 1-minute load reached 20-28
  during some flights, which halved their frame rate. A/B runs alternate, check the load during the scene, and
  never run while the user's game does (it was started several times during this work; those runs were dropped).
  GL ES 2's A/B flights and the 150 m flights ran under load and aren't used; the rest of the measurements were made
  before.
- perf works here with `-e cpu-clock` and `--call-graph fp --user-callchains` (perf_event_paranoid 2), on a build with
  `-fno-omit-frame-pointer`; it can't attach to a process inside bwrap, so it wraps bwrap.

**Next**
- The frame's end waits for the render queue to finish the frame (#5786 kept that): letting the main thread start the
  next frame while the queue finishes the last would make the frame the longer of the two threads, not most of their
  sum.
- Meshes drawn from CPU-side vertex arrays every frame: find which, and give them GPU buffers.
