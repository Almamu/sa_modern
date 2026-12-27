# 2026-12-27: PC ColourFilter's two additive quads merged into one (`experimental/more-performance`)

**Done:**

- `src/Game/Renderer/PostEffects.cpp`: `CPostEffects::ColourFilter` (PC path
  only; the PS2 branch still returns to `PS2ColourFilter` first) now draws one
  additive front-buffer quad when the two original contributions fit in 8 bits
  per channel.
- PC's filter was two quads with `rwBLENDSRCALPHA`/`rwBLENDONE`, vertex alpha
  enabled and each colour's alpha: their RGB sum is
  `(col1.rgb * col1.alpha + col2.rgb * col2.alpha) / 255`. The single quad
  uses that premultiplied colour rounded to 8 bits with alpha 255, so the
  result differs by at most the rounding of one addition. When any channel
  exceeds 255 (for example the nighttime `extraMultiplier` on bright timecyc
  colours) the original two-quad path is kept, since one quad cannot add more
  than the channel range. The front-buffer copy before the filter is unchanged.
- Destination alpha can differ (one quad adds a single source-alpha term instead
  of two); the back buffer's alpha is not read afterwards on the PC path and
  the front buffer is copied before the filter, so the player sees no change.

**Learned:**

- Tested on the GeForce 310M laptop with the CI `windows-x64` build of
  `eea45a1dd`, 800x600 windowed D3D9, RenderScale 1.0, VSync on, new game,
  cutscene skipped, ~3 minutes of open-world walking and camera spinning. The
  run shut down cleanly via `WM_CLOSE`, wrote the summary (350.2 s, 17,716
  frames), and left no crash reports; `sa.ini` and the game files were restored
  afterwards.
- World gameplay samples (`game.state=9, menu=0, cutscene=0, draw_calls>500`)
  in `sa_perf_colour.jsonl`: 186 samples / 9,884 frames / 189.2 s, weighted
  52.23 FPS, dt mean/median 19.71/18.59 ms, 2643 draws, 302,444 primitives,
  state total 7261, 8.0 meshes and 13.6 entities culled per frame. The route
  and session differed from the earlier culling run, so overall numbers are
  only a guide; the matching 3000-3300 draw-call bin averaged 49.79 FPS (62
  samples, dt 20.43 ms, present 5.36 ms) against 49.61 FPS (39 samples, dt
  20.48 ms, present 5.34 ms) for the culling-only build and 43.93 FPS for the
  no-culling baseline. The merged quad's one-draw/one-pass saving was below
  pickup noise on this CPU-bound 800x600 test; it removes a full-screen
  additive pass without changing the image.
- The day path uses the merged branch for normal timecyc rows; the two-quad
  fallback still covers saturated sums and nighttime multipliers.
- 1366x768 fullscreen A/B at the user's real settings: culling-only
  `c8fcae8ae` (`sa_perf_cull2_fs.jsonl`, 165 world samples / 7507 frames /
  168.7 s, 44.50 weighted FPS, 3427 draws, 407,221 primitives, scene 12.56 ms,
  present median 4.27 ms) vs this build (`sa_perf_colour_fs.jsonl`, 153 samples
  / 6878 frames / 156.0 s, 44.08 weighted FPS, 3567 draws, 425,857 primitives,
  scene 13.01 ms, present median 4.28 ms). The matching 3000-3300 draw bin was
  48.64 vs 47.91 FPS. Routes and spawned traffic differed, so the delta is
  noise; the important result is that the game is CPU draw/state-submission
  bound at 1366x768 too (real GPU present work is only ~3-4 ms), so the next
  phases should target draw/state overhead rather than resolution.
- The first fullscreen launch with a hidden console spent time unfocused and
  auto-paused; the measurements above come from the filtered world samples
  after restoring focus, starting a new game and skipping the intro. F12
  screenshots confirmed the 1366x768 frame. The user's original `sa.ini`
  (1366x768 fullscreen) and game files were restored afterwards and the test
  `Screenshots` folder was removed.

**Decided:**

- Keep the merge (one fewer draw call and full-screen fill pass per frame on
  the PC renderer) with the exact two-quad fallback for saturated sums.
- No before/after image is needed for this phase: it is visually identical
  within 8-bit rounding, and only reduces offscreen submission/fill.

**Next:**

- Continue with the monitor's biggest costs: per-mesh material/texture state
  churn, draw submission overhead, and adaptive RenderScale/sharpening; use a
  repeatable route and test both 800x600 and 1366x768 fullscreen.
