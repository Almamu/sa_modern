# 2026-12-25: MSVC /W4 warnings in src/RenderWare and src/Game/RwStuff (mod4c, #5854 phase 4)

**Done.** Nothing in src/RenderWare or src/Game/RwStuff hits #5914's MSVC error list now, on x86 or x64.
- Integers passed as pointers say what conversion happens. Unsigned sentinels and colours go through `uintptr_t`:
  the driver's `0xffffffff` "nothing set yet" caches and `RWRGBALONG`. Signed render states and the material index
  go through `intptr_t`.
- Palette sizes shift a `size_t` (`(size_t)1 << depth`). The depth is at most 8, so the value is the same.
- Signed/unsigned compares cast to the type the compiler already compared in: the alpha test function, the back
  buffer's width and height, and the index buffer pool's size.
- Unused locals are gone (`geometry`, `pipe`).
- matfx's pixel shader arrays are `RwUInt32`, the type `RwD3D9CreatePixelShader` takes (DWORD is also 32 bits).
- `levels` is passed as the `DWORD *` that CheckDeviceMultiSampleType takes.
- rwplcore.h `#undef`s TRUE before defining RenderWare's own, so the redefinition is out loud and the value is the
  one it already had. `E_RW_NOERROR` is written `-2147483647 - 1`.
- cpuext.c's `GetVersionEx` calls get crashreport.cpp's `#pragma warning(suppress : 4996)`.

**Fixed (64-bit only):** `PipelineCalcNumUniqueClusters` searched for the next cluster definition below
`(RxClusterDefinition *)0xFFFFFFFF`. On x64 (and in Linux PIE builds) the static cluster definitions are above 4 GB,
so it counted none. `_ReqCreate` then allocated 0 request entries, and `_ReqAddEntry` wrote past them into the
pipeline's stalactite memory. The search now starts at `UINTPTR_MAX`, which is the same value on x86.

**Next.** The other src/Game folders, then mod4b's area.
