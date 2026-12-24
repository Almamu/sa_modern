# 2026-12-24: Vulkan's blending with MSAA 4x cost 3.5 times GL ES 2's (#5826)

**Done**
- **The cause:** the Vulkan backend drew the multisampled back buffer (PC's Antialiasing) in `VK_IMAGE_LAYOUT_GENERAL`,
  like its other colour images. In `GENERAL`, RADV keeps a multisampled image's colour compression (FMASK and CMASK) off,
  so every blend read and wrote all four samples of every pixel. At 2560x1440 with 4x MSAA and Smooth Gradients'
  R16G16B16A16 targets that's about 236 MB of memory traffic for each screen-covering layer, which is about what one cost
  (0.46 ms at the RX 5700 XT's 448 GB/s). radeonsi keeps the GL ES 2 renderbuffer compressed, so it was 2.6 times cheaper.
- **Fix (8ca8214cb):** `backMultisampled` is drawn in `COLOR_ATTACHMENT_OPTIMAL` (moved there in `BeginRendering`) and
  resolved from `TRANSFER_SRC_OPTIMAL` (`ResolveBack`). It's cleared in `TRANSFER_DST_OPTIMAL` when made. `LayoutScope`
  has the attachment layout's stages and accesses. Nothing else changed: the format, the resolve, the swap's pass.
  `docs/linux-port.md` says why this image is the exception to "colour in `GENERAL`".
- **Measured** headless on the x86-64 port, RX 5700 XT (RADV, Mesa 26.3.1), the user's sa.ini (2560x1440, MSAA 4x, FXAA,
  Smooth Gradients, Draw Distance 4), uncapped. The microbench is a scene hook drawing N screen-covering rectangles at
  alpha 8 a frame, at 300 m over Los Santos with the volumetric clouds off. The cost per layer is (median frame at 50
  layers − median at 0) / 50:

  | Settings | Vulkan main | Vulkan fix | GL ES 2 |
  | --- | ---: | ---: | ---: |
  | Smooth Gradients + 4x | 0.459 ms | 0.128 ms | 0.175 ms |
  | 8-bit + 4x | 0.179 ms | 0.027 ms | 0.083 ms |
  | Smooth Gradients, 1x | 0.108 ms | 0.107 ms | 0.109 ms |

  Whole frames, median ms (the flight: its worst second):

  | Scene | Vulkan main | Vulkan fix | GL ES 2 |
  | --- | ---: | ---: | ---: |
  | The microbench's view, 0 layers | 2.30 | 1.00 | 1.27 |
  | Flight into PC's cloud bank, 300 m, CLOUDY_LA noon (cloud1's) | 34.9 | 10.8 | 13.3 |
  | Grove Street, rain (weather 8), noon | 11.2 | 3.5 | 8.1 (p10 3.0, p90 12.7) |
  | Grove Street, sandstorm (weather 19), noon | 7.7 | 4.6 | 4.9 |
  | Grove Street, clear, 22:00 | 4.6 | 3.6 | 3.2 |

- **Same image:** main and the fix's screenshots of the same frame (the 300 m view, with and without the 50 layers, and
  Grove Street at night) differ in no pixel by more than 1-2%. That's the same as two runs of main against each other.
  Rain and sandstorm differ only where their random particles are.
- **Validation layer** (Khronos 1.4.357, from the pinned nixpkgs, as a test tool only): no messages from main or the fix.
- **Evidence** in the wiki's `images/5826/`: the per-layer cost chart, the flight's frame time, Grove Street at night
  (full frame and a 1:1 crop of MSAA edges) and the rain, main on top.

**Learned**
- `RADV_DEBUG=nofmask` made no difference in cloud1's tests because FMASK was already unused in `GENERAL`.
- Dropping `TRANSFER_DST` from the image's usage (keeping `GENERAL`) didn't help (0.468 ms a layer). The layout is
  what turns compression off.
- 8-bit MSAA gained the most (6.7 times): it was paying the same uncompressed traffic at half the bytes per sample.
- The render targets (camera rasters, single-sampled) stay in `GENERAL`: without MSAA, Vulkan and GL ES 2 blend at the
  same cost (0.108 against 0.109 ms), so `GENERAL` isn't costing anything there.

**Next**
- Nothing for this issue. Not looked into: GL ES 2's rain frame time varies a lot (p10 3.0 ms, p90 12.7 ms), and on the
  clear street at night GL ES 2 is still a little faster than the fixed Vulkan (3.2 against 3.6 ms), so the cost there
  isn't blending.
