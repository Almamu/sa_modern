# 2026-12-16: streaming within a time budget a frame (#5706)

**Done**
- `CStreaming::LoadRequestedModels` (streaming.cpp) now goes on in passes while a time budget lasts. Each pass
  processes every channel whose read is done (ProcessLoadingChannel's CdStreamGetStatus check, so it never waits for
  the disk) and asks for a batch on each idle channel. It stops after a pass that did nothing, or once the budget
  (CTimer's cycle clock) is spent; the first pass always runs. PC handled one channel a frame, the two in turn: one
  batch a frame at most, and each finished read waited two frames.
- The budget is sa.ini's `[Game] StreamingBudgetMs`, 0 to 50, default 3, with no menu row (docs/settings.md).
  `0` runs PC's code as it was.
- Kept as PC had them: big models (ms_bLoadingBigModel: channel 0 only, one at a time, the two
  STATUS_LOADING_LARGEFILE stages as separate ProcessLoadingChannel calls), the disk-order request pick (#5707),
  LoadAllRequestedModels, the request-list purge and the audio's channel 4.

**Learned** (smeas1's harness rebuilt from its transcript: scratch trace, kinematic plane and drive paths, the
"Management Issues" save, RX 5700 XT, GL ES and Vulkan offscreen; before = origin/main ed646b803)
- Plane at 30 fps: the on-screen wait went from 466 to 99 ms (median) and from 1932 to 333 ms (p90). Blank entities
  went from 11.3 to 3.2 a frame, and batches from 26.7 to 41.2 a second. At 15 fps the wait went from 1466 to 466 ms,
  and at 144 fps from 20 to 13 ms.
- Drive at 30 fps: 166 to 66 ms; at 15 fps, 1066 to 199 ms.
- The loop costs 0.1 ms a frame on average and about 1 ms at p99. Frame-time p99 is unchanged.
- The worst frames are single ConvertBufferToObject calls of a big TXD, which PC's code has too. One 90 ms outlier
  didn't come back on a repeat run. The budget is checked after each pass, so one big model can overrun it, as the
  design allows.
- A pass usually takes both channels' finished reads and starts both next reads. A read started in the frame is
  seldom done before that frame ends, so a frame takes about 1-2 batches, not more.
- Evictions a minute rise with the loads: 1471 to 2217 at 30 fps in the plane run, because the 50 MB budget is full
  (#5708).

**Next**
- #5707 (on-screen requests first) and #5708 (the memory budget, ms_rwObjectInstances) build on this.
