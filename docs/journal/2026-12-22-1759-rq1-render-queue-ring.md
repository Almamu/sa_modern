# 2026-12-22: the render queue is an 8 MB ring handed over without a lock (#5786)

**Done**
- `RenderQueue.cpp/.h` (every renderer on every platform: GL ES 2, Vulkan, Metal; Linux, Windows, macOS): the 1 MB
  queue the main thread filled from its start and drained at every fill (`Flush`) is an 8 MB ring (512 KB on a
  low-spec device). The main thread publishes the end of what it queued (`mainPointer`) and the queue's thread what
  it no longer reads (`releasePointer`), each with a release store read by acquire loads, in place of the mutex both
  took at every command. At the end the main thread writes `RQ_WRAP` and goes on from the start; it waits
  (`ReserveSlow`, a semaphore) only when the queue's thread is a whole ring behind.
- The client-side vertices and indices a draw reads in the queue (`rqVertexBufferCPU`, `rqIndexBufferCPU`, and GL's
  attribute pointers into them) stay unreleased until `SetSafe` copies them out, which the queue's thread does when
  the main thread waits for that room, as `Flush` did.
- `Flush` (readbacks, the renderer's close, data too big for half the ring) and `Finish` (each frame's end) keep their
  meanings; one-thread mode (after `PortRendererClose`) works as before.
- The queue's thread spins 50 us before it sleeps, so it no longer sleeps between two commands of the main thread and
  makes it pay a futex wake for each.
- `win32_compat.h`'s MSVC atomics take acquire, release and relaxed orders (plain loads and stores on x86 and x64).

**Learned** (vkft1's harness: x86-64 port with the probe, headless sway on an RX 5700 XT, 2560x1440, MSAA 4, draw
distance 4; `GTASA_PORT_RATE` on in every run)
- Main's queue: about 700 flushes a second on a flight (7 a frame), the main thread waiting 300 ms a second on
  Vulkan; the ring: no flushes and no waits for room in any run.
- Uncapped, before -> after: Vulkan flight 169 -> 236 fps (p99 17.6 -> 7.7 ms, max 49.7 -> 12.2), LS drive 139 ->
  203 fps, Grove Street 109 -> 158 fps; GL ES 2 flight 204 -> 304 fps (p99 13.6 -> 8.0), LS drive 143 -> 235, Grove
  Street 126 -> 189. At the 30 fps cap both stay on 33.3 ms with the same few late frames. The issue has the table.
- Without the lock the queue's thread keeps up, and in light stretches it ran out of commands between two of them: up
  to 1,250 sleeps a frame, the main thread's wakes costing it 10-20 ms (a drive through LS: 104 hitches against
  main's 4). The spin brought the sleeps from about 2,500 to 240 a second. On an idle machine the ring without the
  spin was as good; the bad runs came with other agents' builds loading the machine (load average 10-25). The spin
  stays for that case.
- The noise between runs was large under that load: one GL ES 2 flight with the spin had p99 10.2 ms and a 29 ms
  frame where its repeat had 8.0 and 14.9; the table uses the repeat and says so.

**Decided**
- 8 MB for 32- and 64-bit alike: a few frames of lead, and small beside a 32-bit build's address space.
- No throttling of the main thread's wakes: `PortRendererWaitForPresent` waits for a swap the queue's thread must
  have been woken for, and every such wait would need a wake of its own.

**Next**
- The rest of a heavy frame is the main thread's own RenderScene and visibility work (vkft1's third candidate).
