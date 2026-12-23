# 2026-12-23: Vulkan on AMD's Windows driver: the window's second swapchain is made again another way, not an abort (#5802)

**Done**
- #5802: on v0.3.2 x64, Vulkan stopped the game as it started on AMD's Windows driver (Windows 10 with an RX 550,
  Windows 11 with an RX 5700 XT), with the driver's error popup; D3D9 and OpenGL ran. The reporter's crash report:
  `abort()` at frame 1 in the menu, on the render queue's thread, in `vk::Check` <- `MakeSwapchain`'s
  `vkCreateSwapchainKHR` <- `Present`. The window's first swapchain (640x480, IMMEDIATE, made as the renderer opens)
  worked; the second (the game's video mode a frame later: 1920x1080, FIFO_RELAXED with vertical sync, made with the
  first as `oldSwapchain`) failed, and `Check` aborts on any failure while the game runs.
- `MakeSwapchain` (RQVKDevice.cpp) now tries again, each failure logged with its VkResult: without the window's
  extension's info (`VK_EXT_full_screen_exclusive`'s, the Windows exe's) and present timing's flag (`swapPlain`
  then keeps them off); where the size is the old swapchain's, the old one is kept (its present mode, until the next
  change asks again); else the old one is destroyed first and the new one made without `oldSwapchain` (`swapFresh`:
  every later swapchain is made so); last with FIFO and the surface's fewest images. Only a driver that makes none of
  them still stops the game, with the message as before.
- `$GTASA_PORT_VULKAN_TEST_MASK` gains `swapchainOld`, `swapchainExtras` and `swapchainMode` (`CreateSwapchain`):
  a swapchain made with an old one, with the extension's info or the timing flag, or with another mode than FIFO
  fails with `VK_ERROR_INITIALIZATION_FAILED`, so each retry can be run on any driver.

**Learned**
- Not reproduced on any GPU here: v0.3.0, v0.3.1 and v0.3.2's Windows x64 zips all run Vulkan into the menus on the
  laptop's GTX 1050 (NVIDIA's driver, with `VK_EXT_graphics_pipeline_library` and `VK_EXT_full_screen_exclusive`)
  and HD 630 (Intel's, neither), and v0.3.2 under wine 11 on the RX 5700 XT (RADV through winevulkan; Xvfb with
  `MESA_VK_WSI_DEBUG=sw`). The Khronos validation layer on the laptop (v0.3.2, NVIDIA, cold pipeline cache,
  antialiasing 4, Smooth Gradients, 3 pipelines linked from parts) reported nothing.
- The swapchain code is the same in v0.3.0, v0.3.1 and v0.3.2 (`git diff v0.3.0 v0.3.2` touches only #5785's
  pipeline library, warm-up and stats in RQVKDevice.cpp), so v0.3.0 most likely failed the same way there; the
  reporter suspected #5785/#5790 (v0.3.1), but the crash isn't in the pipelines. `GTASA_PORT_VULKAN_PIPELINE_LIBRARY=0`
  on v0.3.2 was run on NVIDIA too (it runs); on AMD it would tell whether the library has a part in it.
- Which VkResult AMD's driver gave isn't known: `Check`'s message went to stderr, which v0.3.2 only writes to a file
  with `GTASA_PORT_LOG`. The crash report lists D3D12Core.dll's threads: AMD's driver presents a window's Vulkan
  swapchain through DXGI, which allows one flip-model swapchain per window, and a present mode change (tearing allowed
  or not) needs a new one; destroying the old swapchain first is the likeliest of the retries to work there.
- The reporter also saw the PC power off at times when switching to Vulkan: no code does that; a power or driver
  fault on their side.

**Decided**
- Retries rather than a driver check: every driver gets them, nothing changes where the first attempt works (RADV,
  NVIDIA, Intel: logs identical to before), and the log says which one was needed.

**Next**
- The reporter to try this PR's build (Vulkan, `GTASA_PORT_LOG` set) and send the log's `renderer: Vulkan:` lines
  (and any crash report): they say which retry AMD's driver needed.
