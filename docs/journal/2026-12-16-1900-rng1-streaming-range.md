# 2026-12-16: models asked for ahead of a moving camera, and big buildings anywhere on screen (#5721)

**Done**
- `CRenderer::RequestModelsAhead` (Renderer.cpp, new, called from `ConstructRenderList` before `ScanWorld`): ScanWorld's
  sector triangle (300 m, the camera's frustum) moved to where the camera will be `StreamingLookAheadMs` from now at
  its smoothed speed (any camera: from its movement over game time, 0 after a jump over 300 m/s), asking for the models
  of the map entities within their draw range of that place. sa.ini `[Game] StreamingLookAheadMs`, `0` (PC's) to
  `5000`, default `2000`.
- `CRenderer::ScanBigBuildingList`: a big building or LOD on screen is asked for outside PC's priority sectors (within
  283 m or 0.7 rad of the camera's heading). sa.ini `[Game] StreamingBigBuildingsInView`, `1` (default) or `0` (PC's).
- Neither has a menu row (docs/settings.md).

**Learned** (sbud2/sky1/smem1's harness and smeas1's trace with a per-entity pass: x86-64 port, RX 5700 XT, GL ES
offscreen, main with #5717-#5720 and #5723, the "Management Issues" save, draw distance 1.8; low flight 35 m/70 m/s,
high flight 80 m/120 m/s, a 20-150 m climb at 70 m/s, a 60 m/s drive; 30 and 144 fps)
- On main, a "blank" entity (on screen, inside its draw range, no model and no LOD) is rare: 0.07 (low), 0.46
  (climb), 1.1 (high) and 1.8 (drive) a frame at 30 fps. The older metric (#5706-#5720) also counted entities in the
  50 m beyond the draw range that PC asks for but doesn't draw yet.
- Where requests come from: the renderer's sector scan and the big-building scan are about 80% of first requests;
  streaming's own sweep (80 m, below 50 m only) under 2%. A sector-scan request comes 48-50 m outside the entity's draw
  range (`SetupMapEntityVisibility`'s `2 * LOD_FADE_LENGTH + 10`), whatever the speed. A read takes one frame now.
- Most pop-ins left were entities asked for on the very frame they came into their draw range on screen: in the sky
  only the priority sectors ask (side objects come in at about 100 m), entities with a draw range over 300 m are only
  scanned inside 300 m, and in the drive LOD-less buildings 400-900 m off to the side stayed blank for up to 8 s
  outside the big-building priority sectors.
- `StreamingRequestRange` (k x the draw range) was tried: 150% helped the drive (big buildings again) and the flights
  half as much as the look-ahead, for more memory; dropped. Look-ahead 1000 ms was as good as 2000 at 120 m/s; 4000 ms
  was worse (0.42 blank a frame high: far requests queue ahead of near ones). 2000 leaves room for slower disks.
- Cost: the look-ahead scan takes 20-36 µs a frame (ScanWorld 110-180 µs). Memory used +6 to +28 MB on average of the
  512 MB budget, evictions and re-loads unchanged. Frame time at 30 fps unchanged. At 144 fps, five repeats of the
  climb and the drive each: p50 6.9 ms either way; p99 median 7.2 against 7.1 (climb) and 9.6 against 8.2 ms (drive),
  with 2 of 5 runs of each path at 10-15 ms with this change. The slow frames have no measured streaming work in them
  (loop p99 under 2 ms, the scan under 0.1 ms); the machine was shared with other runs (load 14-16). Not explained.

**Next**
- Not checked: the Windows exes (same code) and a cold hard disk.
