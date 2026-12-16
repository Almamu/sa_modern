# 2026-12-16: streaming's ped, gang and car timers count PC's 25 fps frames (ftim1, #5709)

Part of #5705 (streaming) and #4956 (high frame rates).

**Done**
- `CStreaming`'s frame-counted timers (streaming.cpp) now count 40 ms steps of the game clock, PC's frame at its
  25 fps (Timer.h's reference for every #4956 fix):
  - `StreamZoneModels`' next zone ped (300 frames, now 12 s) and next gang members (550, 22 s), and
    `StreamVehiclesAndPeds`' next car (350, 14 s): the countdowns go down by `StreamingFramesElapsed()`, the 40 ms
    steps the frame passed (`GetStepsElapsed`, none when the clock goes back), and try when below 0 only on a frame that
    passed a step. They still count only while those functions run (`!IsVeryBusy()`), as PC's frames did.
  - `StreamVehiclesAndPeds_Always`' check for fewer than 3 appropriate cars, every 64th frame on PC:
    `IsNewStep(64 * 40)`.
  - `Update`'s boats check, `(m_FrameCounter & 127) == 106` on PC: once every 128 × 40 ms, 106 × 40 ms into the period
    (written out like `CCarCtrl::ReconsiderRoute`'s offset steps).
- No other frame count in `CStreaming::Update` and its helpers: `StreamCopModels` already uses the clock, the channels'
  `loadTime` is never counted, and `LoadRequestedModels`' wait backoff (#5718) counts calls on purpose.

**Learned** (smeas1's harness, rebuilt from sbud2's instrumentation: "Management Issues" save, RX 5700 XT GL ES
offscreen, kinematic paths; per minute)

| run | build | 25 fps | 30 fps | 60 fps | 144 fps |
| --- | --- | --- | --- | --- | --- |
| street: gang rotations | before | 2.7 | 3.3 | 6.7 | 15.3 |
| | after | 2.7 | 2.7 | 2.7 | 2.7 |
| street: 350-frame car loads | before | 4.3 | 5.0 | 10.0 | 24.3 |
| | after | 4.3 | 4.3 | 4.3 | 4.3 |
| street: too-few-cars checks | before | 23.3 | 28.0 | 55.7 | 135.0 |
| | after | 23.3 | 23.3 | 23.3 | 23.3 |
| street: boats checks | before | 12.0 | 14.0 | 28.0 | 67.3 |
| | after | 12.0 | 12.0 | 12.0 | 12.0 |
| drive: ped swaps | before | 1.8 | 3.1 | 5.8 | 15.9 |
| | after | 1.8 | 2.2 | 2.2 | 2.2 |
| drive: ped+vehicle MB read | before | 3.6 | 3.9 | 5.1 | 8.2 |
| | after | 3.6 | 3.4 | 3.3 | 3.6 |
| drive: vehicle models evicted | before | 2.2 | 3.5 | 8.8 | 22.1 |
| | after | 1.8 | 1.8 | 1.8 | 2.7 |

- At 25 fps the timers fire exactly as before (every frame is one step). 30 fps now gives 25 fps's counts, as PC's own
  limiter did (its frames alternated 33 and 47 ms, 25 fps on average).
- The street's ped swap depends on the population (a swap needs a ped slot with no references), so it varies (1.7 to
  4.0 a minute) at every rate, before and after.
- With #5719's 512 MB budget no ped model is evicted in these runs; the vehicle evictions follow the extra car loads.

**Decided**
- The reference is 25 fps, not 30: every #4956 fix counts PC's frames as 40 ms (Timer.h, the user's choice of
  2026-12-04), and PC's limiter averaged 25 fps. 30 fps changes by 30/25 slower, to what PC ran at.
