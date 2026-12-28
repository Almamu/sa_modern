# 2026-12-28: perf1 (2a), PS2 Visuals' second alpha pass leaves out the meshes that can't be faint

**Done**:
- **Where:** PS2 Visuals' two-pass alpha (#5988, Renderer.cpp's `RenderAtomicTwoAlphaPasses`) draws every atomic with a translucent material twice. The second pass, with the depth test strictly less, draws only the texels under the first pass's reference (127), and the first pass's depth keeps out the rest of it.
- **What it leaves out:** when the first pass's reference is 127 or less and the atomic's prelit alphas are all 255, any mesh whose material colour alpha is 255 and whose texture has no texel under 128 at any level draws nothing in the second pass. RWMBR now leaves such meshes out (`PortSetFaintAlphaPass`, checked in `RxOpenGLMeshInstanceData::DrawStored` while the depth function is LESS), and skips the whole pass when no mesh of the atomic can be faint.
- **Why a filtered sample can't be faint either:** a filtered or mipmapped sample of texels all at 128 or more stays at 128 or more.
- **How the renderer knows:** RQTexture records what each upload says of its alpha (`NoteUploadAlpha`, in every backend's `UploadMip`, so every raster path counts: TXD reads, Lock/Unlock, the vector art, the converted PS2 assets). It reads 8888, 4444, 5551, LA88 and DXT1A/3/5 blocks; DXT1 and the formats without alpha count as opaque; Android's ATC/PVRTC/ETC1 and render targets count as unknown. Level 0 starts the record again, and each further level can only lower it.
- **D3D9:** the game asks through `PortRasterAlphaOpaque`, a dispatched name (render-sets.txt). D3D9's says FALSE, so D3D9 draws as before.

**Learned** (perf1's counters, the LV strip and Grove Street at the user's settings):
- A first form skipped the whole second pass only for an atomic whose every material was opaque: 22 of about a million second passes qualified. Textures with alpha nearly always have clear texels.
- Per mesh is where the waste is: a second pass draws 3.1 meshes on average, and only 1.1 of them can be faint. The rest are the atomic's opaque materials drawn again.
- With the mesh skip, draws a frame went from 5,600 to 4,860 on the LV strip and from 3,850 to 3,520 at Grove Street.

**Measured**: the pull request has the harness's numbers (7 scenes, Vulkan and GL ES 2) and the pixel comparison.
