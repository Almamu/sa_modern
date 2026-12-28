# 2026-12-28: perf1 (1c), the render queue's room checked against the main thread's copy of the release pointer

**Done**: `RenderQueue::Reserve`, which runs after every command the main thread queues (`ApplyQueued`) and before
each big one (`PrepareFor`), checks the room against `knownRelease`, the main thread's last look at
`releasePointer`. It reads the atomic again only when that copy doesn't show the room. `ReserveSlow` and a `Flush`
(after the queue's thread started the queue over) bring the copy up to date.

**Why it's safe**: the queue's thread only frees, so the copy can only be behind. What it shows free is free. When
wrapping, a release before `at` shows the room to the end, which is more than one after `at` showed; `ReserveSlow`
always takes a fresh value.

**Learned** (perf1's profile): the queue's thread stores `releasePointer` after every command it runs (`ReleaseTo`),
so the main thread's load of it, once per command queued (about 20,000 a frame), mostly missed the cache:
`RoomAt`/`Reserve` were about 3% of the frame's CPU at Grove Street.

**Measured**: the pull request has the harness's numbers (7 scenes, Vulkan and GL ES 2) and the pixel comparison.
