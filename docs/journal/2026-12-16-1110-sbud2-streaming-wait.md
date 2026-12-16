# 2026-12-16: the streaming loop waits for a read in flight while its budget lasts (#5706)

**Done**
- After #5717, `CStreaming::LoadRequestedModels` stopped after a pass that finished nothing. Now, while budget is left,
  it waits for the read in flight (the current channel's, which after the switch is the one asked for first, else the
  other's; channel 0's only while a big model loads), then processes it and starts the next batch.
- The wait is `CdStreamWait(cid, microseconds)`, new in CdStream.h, never longer than the budget left:
  - ports (cdstream_linux.cpp): a timed wait on the reader's `done` condition under its lock (monotonic clock; macOS's
    relative wait). The reader never waits for the main thread, so it can't deadlock.
  - Windows (eecdstream_osw.cpp): the channel's semaphore with `sync` set under SilentPatch's lock, as CdStreamSync
    does, plus a high-resolution waitable timer (WaitForSingleObject's own timeout goes by the 15.6 ms tick). A wait
    that times out clears `sync` under the lock, or takes the thread's late post, so the semaphore stays at 0 for the
    next CdStreamSync. Without such a timer it polls `size` with SwitchToThread until the time is up.
  - It doesn't take the read's error: CdStreamGetStatus still reports it.
- A wait that runs out of budget (a disk slower than the budget) makes the next calls skip waiting: 1, 3, 7, 15, then
  31 calls; the first wait that ends in time starts over.
- `StreamingBudgetMs=0` is still PC's code; big-model handling and everything else from #5717 are as they were.
- scene-hook.patch rewritten so it applies over the new include.

**Learned** (sbud1's harness: scratch trace, kinematic paths, "Management Issues" save, RX 5700 XT, GL ES and Vulkan
offscreen; BEFORE = #5717, both at budget 3)
- The on-screen wait is now one frame at every rate, median and p90: low plane flight at 30 fps 99 / 301 → 33 / 34 ms,
  at 15 fps 466 / 1866 → 66 / 67 ms; blank entities 3.2 → 1.5 a frame at 30 fps, 12.0 → 1.6 at 15. Drive and the high
  flight agree; Vulkan agrees.
- The loop now uses its budget: p99 about 3 ms a frame (mean 0.1–0.4 ms). Frame-time p50 and p99 unchanged.
- The high flight (80 m up) keeps about 28 blank entities a frame at every rate: above 50 m `CRenderer::ms_bInTheSky`
  stops the renderer asking for on-screen models (smeas1, #5704's second cause). The remaining spikes in the low flight
  are where it climbs past 50 m. That, not streaming speed, is what's left of the flying pop-in.
- A cold IMG copy (page cache dropped with posix_fadvise) on this NVMe reads in 0.15 ms: same results as warm. An
  LD_PRELOAD shim making each IMG read take 8 ms more showed the wait holds the budget (loop max 3.2 ms) but gains
  nothing, and cost frame time at 144 fps (p99 7.1 → 9.8 ms); with the backoff the loop's mean goes back to 0.2 ms and
  p99 to 8.2 ms.
- Evictions a minute rise with the loads (#5708: the 50 MB budget is full).
