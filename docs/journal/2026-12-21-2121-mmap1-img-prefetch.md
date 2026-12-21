# 2026-12-21: mmap or prefetch of the IMG files on the ports, measured (#5705 row 9)

**Done**
- Measured whether reading the images differently helps the 64-bit ports, on origin/main 32ced3250 (#5717/#5718's
  budget and bounded wait, #5735's DrawDistance 4 with DrawDistanceToFog). Method: smeas1's and ord1's scratch trace
  (never committed) plus page faults (getrusage, process and main thread), RssAnon/RssFile and load marks; x86-64
  port, Vulkan offscreen on an RX 5700 XT; the low flight, high flight and drive at 30 and 144 fps, StreamingBudgetMs 3
  and 0. 193 runs.
- Seven ways of reading behind one scratch switch: pread (main); (a) `posix_fadvise(WILLNEED)` of the next 8 requested
  files after each batch, in disk order, from a helper thread; (b) a helper thread pread'ing those runs into a 16-slot
  pool the reader copies from; (c) mmap of the images with `ConvertBufferToObject` reading the mapping (no copy), plain,
  with `MADV_WILLNEED` of each request on the reader, with `MADV_RANDOM`, and with `MADV_POPULATE_READ` on the reader.
- Disk states: the page cache; a cold NVMe (a reflinked copy of the game, every file dropped with
  `posix_fadvise(DONTNEED)` before the run); and a hard-disk model under the page cache: a FUSE file system that serves
  every read like one disk (files end to end, one request at a time, 0.5 ms + up to 12 ms seek by distance, 120 MB/s),
  so page faults of a mapping, readahead and fadvise pay the same costs as pread. A fresh mount each run starts cold.
  ord1's pread shim was run too, for comparison with #5707's numbers.
- Kept (a), as `[Game] StreamingPrefetch` (0 to 64, default 8; 0 is PC's): `CStreaming::HintNextFilesOnCd` after each
  batch's read, `CdStreamPrefetch` and a prefetch thread in `cdstream_linux.cpp`; paused inside
  `LoadAllRequestedModels`. Draft PR.

**Learned**
- Page cache: all seven are the same (blank entities, waits, frame times). The reader spends 0.5–3 ms a second and
  `ConvertBufferToObject` 2–4; the copy mmap saves is not measurable.
- The hard-disk model: the reader is busy only 10–14 % of the time. Reads start only inside the frame's streaming
  budget, so the disk waits idle for the next frame while the request list is long. Hinting the next files uses that
  time: blank entities a frame at 30 fps fell from 3.4–3.8 to 1.6–1.9 (low flight), 4.2–5.5 to 1.5–1.8 (drive) and
  18–21 to 6.5–10 (high flight); the on-screen wait p90 from 2.4–3.1 s to 1.0–2.0 s.
- (b) the pool did a little better (blank 1.0–1.3 low, 5.1 high) but costs 15 MB, a second copy path, and 0.4 s of
  start-up on the hard disk. (c) mmap with WILLNEED matched (a) on blanks, but the faults land in `ConvertBufferToObject`
  on the main thread: 100–170 ms of each second waiting for the disk; plain mmap 70–120 ms and a 208 ms frame;
  `MADV_RANDOM` 300–440 ms a second, frame p99 112–150 ms, and double the start-up time. `MADV_POPULATE_READ` is pread
  without the copy, and no better.
- Cold NVMe: (a) took blank entities from 0.4–1.3 to 0.03–0.55 for the first minute; the rest are below 1 ms a read
  anyway.
- StreamingBudgetMs 0 (one batch a frame): none of them helps. The frame rate is the limit there, not the disk.
- Start-up and LoadScene: the same with (a), once paused inside `LoadAllRequestedModels`; the hints there only competed
  with the reads asked for.
