# 2026-12-22: Vulkan pipelines no longer made at draws: the warm-up for the real back buffer, linked pipelines, fuller lists (#5785)

**Done**
- The pipeline list's warm-up (`RQVKState.cpp`) makes its pipelines for the samples and colour format the settings
  want (`WantedTargets`: Antialiasing, Smooth Gradients' 16 bits), not the 640x480, one-sample, 8-bit back buffer of
  the shader prebuild, and again for every built shader when the back buffer's samples or format change
  (`WarmTargetsChanged`, from `MakeBackBuffer`). An entry of more than one sample is made with the back buffer's
  samples, whatever they are now; main left out the entries of other counts.
- `VK_EXT_graphics_pipeline_library` where the device has it with fast linking (RADV here; NVIDIA's and ANV have it;
  `$GTASA_PORT_VULKAN_PIPELINE_LIBRARY=0` turns it off): the warm-up thread also makes each shader's parts (vertex
  shader, fragment shader for its samples, alpha to coverage and depth). A draw whose pipeline isn't made links one
  from them (0.01-0.15 ms on RADV) and the thread makes the whole one, which replaces it (`WarmDrain`; the linked one
  is destroyed when the frames using it are done).
- Without parts, a draw into the back buffer is left out until the thread has made its pipeline (queued before
  everything else), and a render target's draw still makes its pipeline there, since a target's contents may be
  kept. The thread takes a draw's jobs first, then every shader's parts, then the whole pipelines.
- The compiled-in lists: `RQVKPipelineDefaults.h` 194 -> 422 pipelines (back buffer entries at 4 samples, render
  targets at 1), `ImplShaderDefaults.h` 114 -> 139 shader sets (the night-lit sets and their families, built in play
  before). Every new set is in the Windows exe's SPIR-V table (`vkspirv.py --check`).
- `$GTASA_PORT_VULKAN_STATS` names each pipeline a draw needed and why it was missing (not listed, or still warming),
  and its line counts pipelines made at draws, linked at draws and draws left out.

**Learned** (vkft1's harness: x86-64 port with the probe, headless sway on an RX 5700 XT, RADV / Mesa 26.3.1,
2560x1440, MSAA 4, FXAA, Smooth Gradients, draw distance 4, uncapped)
- vkft1's re-warm prototype alone left 127 of 150 pipelines made at draws on a cold start: 124 of them "not listed".
  The compiled-in list was a one-sample play-through's and had no night shaders; the lists, not the warm-up's timing,
  were most of it.
- Cold start (empty game and Mesa caches, LS drive): main 150 pipelines made at draws, 540 ms, worst frame 64.6 ms.
  Fixed: 0 made at draws, 16 linked (1.1 ms in all), 17 draws left out in 2 frames of the loading screens, none in
  play.
- Grove Street at midnight (warm caches): main 205-207 made at draws (194-216 ms), worst frames 56.6 and 57.2 ms.
  Fixed: 0 made at draws, 18 linked, no draw left out in play.
- Without the library (the fallback): cold start 3 frames in play with one draw left out each, night 5 frames (8
  draws); before the fuller lists, 27 frames (60 draws).
- Draws left out in play came from shaders built in play (sets not in the prebuild list: their parts weren't made
  yet) and from parts queued behind whole pipelines; the shader list and the thread's order fixed both.
- The run-to-run noise here was large: other agents' builds took the machine to a load average of 10-25, and frames
  with long waits on the 1 MB render queue (#5786) came and went with it. The fix's numbers are the pipeline counts;
  frame times are compared only where the load was the same.

**Decided**
- A render target's draw still waits for its pipeline when no parts are there: a skipped draw there could leave a
  kept texture wrong. Only the render target pipelines of the first loading screens are still made there.
- Draws left out rather than waited for on drivers without the library: a frame or two without one draw, at most a
  few times in play, against hitches of 11-67 ms.

**Next**
- Drivers without fast linking (older AMDVLK, some mobile ones) keep the fallback; the list now covers what the runs
  met, so its draws left out are a few loading-screen ones.
