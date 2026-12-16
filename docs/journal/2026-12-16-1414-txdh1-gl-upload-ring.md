# 2026-12-16: GL's mips go through an upload ring (#5722)

**Done.** #5722: the rare 0.1–0.9 s texture dictionary conversions (and frames) seen by sbud1, sbud2, smem1 and sky1
on the x86-64 Linux port. The GL ES backend (`rq/es2/RQES2Texture.cpp`, `RQ_Command_rqTextureMip`) now uploads mips
from a 16 MB pixel unpack buffer made at the first upload, used as a ring of four 4 MB parts with a fence per part
(PR #5725).

**Learned.**
- Only GL ES. Over the earlier agents' traces: 22 TXD conversions over 50 ms and 57 over 20 ms in 113,160 on GL ES,
  none over 20 ms in 34,940 on Vulkan. Different TXDs each time, 111–756 sectors: not one bad file.
- The main thread wasn't doing the work. Each slow conversion was one `RenderQueue::Flush` (`UploadMip` queues a
  pointer and flushes when a mip doesn't fit in the queue), waiting on the queue's thread. The game's own rate trace
  said the same (sky1's 908 ms frame: "waited 886 ms on the render queue").
- The queue's thread was in `glCompressedTexImage2D` → Mesa → `amdgpu_bo_alloc` → `ioctl` (backtraces taken by a
  watchdog signal). It was running in the kernel (state R, no wchan), and the system's `compact_stall` count went up
  during each stall. An LD_PRELOAD count of `AMDGPU_GEM_CREATE`: every allocation is 2 MB; the slow ones are all GTT
  (Mesa's upload staging), 14 of a drive's 195 over 5 ms and up to 200 ms; none of the 154 VRAM ones took over 1 ms.
  That points to the kernel compacting memory to find a 2 MB block. The machine had a full swap (48/48 GB) and no free
  blocks of 1 MB or more, so it shows up when memory is fragmented, which any desktop that has been up for days can
  reach. Vulkan's backend never asks the kernel per upload: it copies mips through staging memory it sub-allocates
  (`RQVKMemory.cpp`).
- The same flush also made GL's ordinary conversions slower: p99 1.7–2.7 ms against Vulkan's 0.6–1.0 ms.
- D3D9 (the Windows exe) has no queue thread: the managed pool's textures are filled by `LockRect` on the main
  thread, and the driver's own heaps upload them. This wasn't measured.

**Measured** (sbud1's harness with a scratch trace: low flight, high flight and drive; 30 and 144 fps; GL ES twice per
build, Vulkan once, plus two cold-cache low flights per build; load average 12–29). Summed over all GL ES runs:
- GL ES TXD conversion p99 went from 1.7–2.7 ms to 0.65–1.9 ms, and the max from 7–82 ms to 1.0–2.8 ms;
- frames over 50 ms: 6 → 0;
- Mesa's GTT allocations in play: 1,810 → 48, and the ones over 5 ms: 160 → 2.

Vulkan is unchanged. PR #5725 has the table.

**Decided.** A ring we own rather than a bigger texture pool or spreading uploads over frames: the cost was in the
driver's staging allocations, not in our data or our frame budget. Contexts without GL ES 3.0 (or desktop GL 3.2)
mapping and fences, and mips over 4 MB, upload from client memory as before.

**Next.** Nothing for #5722. `UploadMip`'s flush for big mips is still there: it costs little now, but it still makes
the main thread wait for the queue's thread.
