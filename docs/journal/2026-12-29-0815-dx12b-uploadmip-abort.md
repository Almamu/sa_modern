# 2026-12-29: Direct3D 12 aborted as the 3D scene streamed in (dx12b, #6019)

**Done.** `Renderer=d3d12` (as merged in #6027) ended the game on the laptop's GTX 1050 and HD 630 as soon as the scene
hook's 3D scene loaded: the log's last line was "renderer: the render queue overran its reservation", and Windows
recorded the CRT's abort (0xE0000102). `D12Texture::UploadMip` began its `rqTextureMip` command and then asked the
queue for the mip's room (`HasFree`); when that room meant wrapping the queue, the queue found a command's bytes
queued and not applied, and aborted. The room is now asked for before the command begins, as Vulkan's and Direct3D
11's `UploadMip` do. The log's feature level also reads `12_1` now instead of `c_1`.

**Learned.** Under wine, with the menus only, the queue never had to wrap during an upload, so the menus ran fine. The
3D scene's texture streaming fills the queue.
