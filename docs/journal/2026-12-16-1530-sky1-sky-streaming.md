# 2026-12-16: on-screen models still streamed while flying high (#5704)

**Done**
- `CRenderer::ScanSectorList` (Renderer.cpp): while `ms_bInTheSky` is set (in a vehicle, >50 m over the ground and
  >10 m over the buildings, main map), the priority sectors (within 100 m, or within 0.36 rad of the camera heading)
  still request their on-screen entities' models, with PC's occlusion and `m_loadingPriority` logic. The rest of the
  wide view requests nothing, as on PC, which requested nothing at all there.
- sa.ini `[Game] SkyStreaming`, `1` (default) or `0` (PC's rule), no menu row (docs/settings.md).

**Learned** (sbud1/sbud2's harness: x86-64 port, RX 5700 XT, GL ES and Vulkan offscreen, main with #5717/#5718; an
80 m / 120 m/s flight and a 20 to 150 m climb, 30 and 144 fps)
- Blank on-screen entities a frame: 28-29 to 2.3-2.6 in the high flight, 11.3 to 1.4-1.6 in the climb, at both frame
  rates and on both renderers. The request list (mean 1-2) and the on-screen wait (one frame) don't change, and
  frame-time p50/p99 don't either. Visible entities drawn go up 8-15%.
- Under the 50 MB budget, evictions go from 208 to 2792 a minute (high) and from 652 to 1929 (climb), and 5-12% of
  loads are models evicted less than 5 s before. With #5719's 512 MB budget, evictions stay as with PC's rule and
  re-loads are 0%.
- A 2D distance cap on the sky's priority sectors: 400 m changes nothing (the entities' draw distances already stop
  the far requests), and 200 m leaves 3x the blanks for 8% fewer evictions. So there's no cap.
- Rare single TXD conversions of 0.1-0.9 s were seen on both sides (one with PC's rule), so they're not this change.

**Next**
- #5708 (smem1's memory budget) removes the eviction cost this adds.
