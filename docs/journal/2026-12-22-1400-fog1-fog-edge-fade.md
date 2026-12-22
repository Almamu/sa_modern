# 2026-12-22: things appearing at the fog's edge fade in over time and distance, and are drawn from deeper in the fog (#5782)

**Done** (the user's request: "is there any way to make things appearing at the fog cutoff a bit more visually
appealing?", then "let's work on 1, 2 and 3")
- Three sa.ini `[Display]` settings, all on by default (docs/settings.md, sa.ini comments in `UserSettingsKeys`):
  - **`FogFadeInMs`** (500).
    - A map entity (building or object pool) fades in over this long on the game clock the first time it's drawn
      after it was last seen out of its range, or with its model not loaded, in the last second.
    - `CRenderer::UpdateEntityFadeIn`, `MarkEntityOutOfRange` and `GetEntityFadeInAlpha` keep the state, one slot per
      pool slot, which a new entity in the slot resets (the pool's reference count).
    - It goes through PC's model-alpha fade path. `IsMapEntityOpaque` stands where PC tested the model's alpha, so an
      entity fading in is drawn in the sorted list (`bDistanceFade`), and `CalculateFadingAtomicAlpha` multiplies its
      alpha by the fade-in.
    - While a detailed model fades in, it isn't counted as drawn in its LOD's place, so the LOD stays drawn, opaque,
      behind it.
    - **Not faded in:**
      - what was in range all along: a camera turn, something coming out from behind an occluder;
      - what was drawn in the last 100 ms, which goes on where its fade was;
      - what the last view had out of range before a cut. A cut is a camera jump of more than 25 m in one frame,
        which also covers a teleport.
    - What streams in after a cut still fades in.
    - A new entity in a pool slot fades in as one not loaded did, except in the second after a cut. That covers the
      street lamps, traffic lights and bins made from dummies at about 100 m, a map section (IPL) that loads late
      with its buildings already in range, and what a script makes in view.
  - **`FogFadePercent`** (10). With DrawDistanceToFog, `CRenderer::GetMapEntityFadeLength` makes the fade
    this share of the draw range, not PC's 20 m. It still ends where the entity stops being drawn, so nothing is drawn
    further out. `SetupMapEntityVisibility` and `CalculateFadingAtomicAlpha` both take it, and the ratio is clamped at
    0, which keeps #5734.
  - **`FogDrawPixels`** (3). `GetFogDrawDistance`'s threshold, #5729's 4 before. `0` draws to the far clip.
    The detail models' 16 pixels stay.

**Learned**
- **Harness.** vkft1's harness: the x86-64 port in bwrap with scratch HOME/XDG/GTASA_USER_DIR, on the RX 5700 XT
  through a headless sway at 2560x1440. It ran with the user's sa.ini graphics (MSAA 4x, FXAA, SmoothGradients,
  DrawDistance 4, DrawDistanceToFog 1, VisualFX 3), uncapped.
  - The route is an LS-only loop for the Shamal at 60 m/s, 35 m over the ground, timed for 4 min from the start.
  - Every run took `.gpu-measure.lock`, shared with rq1. Videos were recorded with wf-recorder.
- **Noise.** The same settings vary by about ±5% from run to run: main's measured 104.2, 93.8 and 98.1 fps on Vulkan.
  The first four Vulkan runs had many more >2x-median frames than the rest, so they were run again (the "b" runs).
- **Frame times, Vulkan** (fps, p50 ms, p99 ms):
  - DrawDistanceToFog 0: 135.7, 7.39, 11.75.
  - Main (#5729, 4 px): 98.7 on average (3 runs), about 10.2, 18.6.
  - Fade-in only: 97.2. Fade-in + 10%: 100.7. Fade-in + 15%: 93.3.
  - At 25%, by pixels:
    - 4: 90.9 / 90.6
    - 3: 84.8 / 93.1
    - 2: 80.1 / 86.3
    - 1: 87.7
    - 0 (everything to the far clip): 75.3
  - At 10% (the defaults): 3 px: 98.4, 2 px: 91.1.
- **Frame times, GLES2** (fps):
  - DrawDistanceToFog 0: 132.6.
  - Main: 116.1.
  - At 25%, by pixels: 4: 109.9, 3: 110.3, 2: 96.5, 1: 91.0, 0: 79.3.
  - At 10%: 3 px: 103.5, 2 px: 90.4. Main again: 89.4, with a p99 of 34.7 ms, so something else loaded the machine in that run. The GLES2 numbers are less steady than Vulkan's.
- **What costs.**
  - The fade-in itself costs nothing measurable: few entities are fading in at any one time.
  - A 25% fade band costs about 8% on Vulkan: the band's entities are drawn one by one in the sorted alpha list.
  - At 10% the cost is within the noise.
  - #5729's 4 px against drawing everything to the far clip was about +23 fps on Vulkan (75.3 → 98.7) and +37 on
    GLES2 (79.3 → 116.1). 3 px at 10% keeps nearly all of that on Vulkan. On GLES2 it keeps most of it, at the
    noise's edge. 2 px keeps about half.
- **Pops** (a scratch probe: a map entity first drawn more than 8 px on screen, after fog and alpha, within 60% of
  the half FOV, on a 2-min LS flight at 80 m/s). Main: 622. The defaults before new entities faded in: 612. With new
  objects fading in: 347, the lamp posts and traffic lights gone. With new buildings too: 356, within the noise. Drive (country, 45 m/s): 641 → 432.
  - What's left is entities revealed from behind buildings (PC's occlusion), which were in range all along.
  - At the range edge itself, PC's distance fade already starts at alpha 0, so nothing there is over 8 px at once.
    What the user saw is how fast the alpha ramps: over 20 m, 0.25 s at 80 m/s. With the defaults it takes 0.5 s,
    and over 10% of the range.
- **Looked wrong / left:** 
  - The pop probe's remaining pops come in groups in one frame: things revealed from behind buildings, which PC's
    occlusion culls, and the harness's camera snapping round at a path corner (65 telegraph poles at once on the
    drive). All of them were in range already, so they don't fade in by design.
  - Main's frame rate varies by about ±5% from run to run on this shared machine (rq1 measured on the same GPU,
    under the same lock). The cost of the defaults is within that noise on Vulkan. GL ES's runs are noisier still.
  - The harness's traffic differs between BEFORE and AFTER (a truck in one drive and not in the other). That's the
    population's randomness, not this change.
  - The BEFORE and AFTER videos are aligned by the route's start mark against wf-recorder's start. The dusk flight's
    AFTER is a fraction of a second behind.
- **Evidence:** wiki `images/5782/`: fly-noon.mp4, fly-dusk.mp4, drive-noon.mp4, drive-dusk.mp4 (BEFORE on top) and
  fog-edge-closeup.png. On the wiki's Fixes-Visuals page.

**Next:** the user tests the draft.
