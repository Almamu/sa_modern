# 2026-12-16: the streaming memory budget, ms_rwObjectInstances and cheaper eviction bookkeeping (#5708)

**Done**
- sa.ini `[Game] StreamingMemoryMB` (docs/settings.md, no menu row): 50 (PC's) to 1024 (512 on the 32-bit builds:
  the x86 Windows exe, the i386 port), default 512. `CStreaming::ChooseMemoryBudget` (streaming.cpp)
  sets it from `Init2`, where PC set 50 MB and 22 vehicles over stream.ini's lines. stream.ini's `memory` and
  `vehicles` lines now count where they ask for more (1.0's own, 13500 KB and 12, are below PC's values, so the shipped
  file changes nothing). Streaming.h's comment that stream.ini set them after was wrong; fixed.
- `NUM_RW_OBJECT_INSTANCES` 1250 (SilentPatch's) to 6000.
- `IsTxdUsedByRequestedModels` and `AreAnimsUsedByRequestedModels` read per-TXD and per-anim-file counts of the
  waiting models (requested, or in a channel), kept by `CStreamingInfo::SetStatus` (now out of line), instead of
  walking the request list and both channels. That fixes PC's `i`/`index` bug (#5713): a parent TXD whose child was
  in a channel wasn't seen as in use.
- `CStreaming::RenderEntity` moves a rendered model, its TXD and the TXD's parent to the front of the loaded list
  (`MarkModelUsed`), so `RemoveLeastUsedModel` starts from the least recently rendered.

**Learned** (smeas1's/sbud1's trace rebuilt in a scratch worktree; x86-64 port, RX 5700 XT, GL ES and Vulkan offscreen,
the "Management Issues" save; before = main with #5717; low plane, plane 80 m up, drive; 30 and 144 fps; 60 runs)
- At 128 MB and up, the re-requests of models let go less than 5 s before fall from 305 to 1.5 a minute (plane, 30
  fps) and from 625 to 1.5-3.8 (plane, 144 fps): 19.6% of the loads to 0.1%. Evictions a minute fall from 2178-2835 to
  126-147 (plane) and 1228-1406 to 76-120 (drive) at 256 MB.
- The 80-135 s paths use 183 MB at most, so 256 and 512 behave the same on them. A 15 km flight over the three cities
  (100 m/s, back over LS at the end) fills 256 MB and uses 282-312 MB of 512: on its return over LS at 30 fps, blank
  entities a frame go from 11.45 (PC's 50 MB) to 2.56 (256 MB) and 0.88 (512 MB). Hence the default of 512.
- `ms_rwObjectInstances` unbounded used at most 3190 links (draw distance 1.8), the same from 128 MB to 1024 MB. At
  1250 the list was full in every moving run (1565-5967 forced deletes a run).
- Blank entities a frame (plane): 3.4 to 2.7 at 30 fps, 1.4 to 0.9 at 144 fps; on the tour's return at 144 fps,
  1.12 to 0.34. 80 m up it stays at about 28 a frame at every budget: that's `CRenderer::ms_bInTheSky` (#5704),
  not memory.
- Real memory, x86-64, at the tour's peak: RSS 234 to 379-399 MB, VRAM 217 to 447-489 MB. The i386 port's address
  space (VmPeak) on the tour: 756 MB with PC's budget, 883 MB at 256 MB, 926 MB at 512 MB. The x86 Windows exe wasn't
  run this way (the harness can't fly it); D3D9's managed pool adds at most about the VRAM figure, about 1.4 GB of its
  4 GB at 512 MB.
- `RemoveLeastUsedModel` is cheap either way: 15-35 µs a call, p99 0.1-0.3 ms a frame; at 256/512 MB it isn't called
  on these paths.
- The AFTER matrix ran twice at once by mistake (two queued copies of the batch); the plane and the drive, BEFORE and
  512 MB, were run again one at a time and agree within a few percent.
- Frame times are unchanged (p50/p99). The machine was shared (load average about 20), and both sides have single
  outliers of 70-530 ms that aren't in the streaming code (the loop and eviction times of those frames are under
  2 ms).

**Next**
- #5704's second cause (`ms_bInTheSky` stops on-screen requests above 50 m) is what's left of the pop-in when flying
  high.
