# 2026-12-29: Direct3D 11 and 12 feature parity, and their Frame Pacing (dxfin, #6018, #6019)

**Audit.** Agent dxfin checked every renderer-facing feature and setting Vulkan has against the two Direct3D backends:
the code (the `RQC_*` caps, the glue functions each backend calls, the swap paths), plus runs under wine (dx12b's hooked
x64 exe, the scene hook with the HUD on). D3D12 ran on vkd3d, D3D11 on DXVK 2.7.1 and Vulkan on winevulkan, all on
lavapipe. Whole-frame PSNR against Vulkan:

| Scene (grove, 1024x768) | D3D11 | D3D12 |
|---|---|---|
| PS2 Visuals, radiosity | 32.2 dB | 42.8 dB |
| PS2 Visuals, speed blur (#6022's 640x448 copy) | 41.4 dB | 61.4 dB |
| Render Scale 0.5 + MSAA 4x | 31.3 dB | 40.8 dB |
| Render Scale 2 + Smooth Gradients | 36.4 dB | 41.4 dB |
| HUD, Vector Map and Icons | | 49.7 dB |

D3D11's lower numbers are noise centred on zero (about ±1.2 a channel on average), as on the laptop before. Vector Map
and Icons works on D3D12 (#6019's step 5 listed it): the radar's tiles and the HUD's icons come from the SVGs, the same
as Vulkan's. They are plain 8888 rasters made with `RwRasterCreate` and `RwRasterLock`, like the font atlas. The caps,
gamma, MSAA with alpha to coverage, FXAA, Smooth Gradients, screenshots, VSync, tearing and mailbox, and the shared
window layer's modes all match Vulkan. So does the 120 fps menu cap, which is osw.cpp's for every renderer. Device loss
is logged and not recovered, as on Vulkan. Frame Pacing was the one thing missing, on both.

**Done: Frame Pacing on both** (`rq/dx/RQDXPacing.h`, common code beside `RQDXBC`). Each swap chain has DXGI's
frame-latency waitable object at a frame latency of 1. DXGI releases that semaphore when a present leaves its queue,
which the flip model does as it shows the frame.

- A paced swap at lag 0 waits after its present, at most 100 ms: that is Vulkan's present wait. The next swap's wait
  for a free buffer is then skipped, since the paced wait already took its release.
- At lag 1 the wait for a free buffer is the frame before's.
- A limit of the refresh over 2 to 4 presents with that sync interval: those are Vulkan's timed presents.
- Three timeouts in a row turn it off until the swap chain is made again.
- Direct3D 11's swap chain gains the object and the wait for a free buffer that Direct3D 12 has had since #6041. Before,
  DXGI's default let three frames queue.
- `tools/bench.py` takes `--renderer d3d11` and `d3d12`.

**Learned.**
- The waitable object is a semaphore. Lowering its frame latency while frames are queued leaves extra counts that stay
  there, so the latency is set once, at 1, and the pacing changes only which wait is made. A resize keeps the
  object and what the last wait took of it. Starting over there would make the next wait for a buffer that no
  present will free.
- Under wine both backends say once at the start that "no swap chain buffer came free within a second" (Direct3D 12
  did before this change too). With Frame Pacing on, wine's presents don't come back within 100 ms, and it turns
  itself off. Wine can't show pacing, as lavapipe can't for Vulkan.
- To see what the display did, a test-only build logged DXGI's frame statistics each frame
  (`GetLastPresentCount` and `GetFrameStatistics`): the frames queued behind the display, and how many refreshes each
  shown frame stayed for.

**Checked on the laptop** (grove, 1920x1080, Vertical Sync on, the 120 Hz panel; the test-only build above):
see the pull request's table.
