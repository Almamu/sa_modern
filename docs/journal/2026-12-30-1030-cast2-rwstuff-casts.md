# 2026-12-30: cast2, src/Game/RwStuff's C-style pointer casts (#6074)

**Done.** This is the RwStuff folder of #6074, after Animation (#6103) and Weapons (#6106). `src/Game/RwStuff` had
127 C-style pointer casts and now has 27, all of them RenderWare plugin offsets, which this issue leaves as they are:

- NodeNamePlugin.cpp (7): the frame name's slot;
- PipelinePlugin.cpp (11): the atomic's pipeline id;
- TxdStore.cpp (9): the texture dictionary's parent slot.

The folder had 130 by cast1's counter. Three of those were `sizeof(RpGeometry *) * n` in ClumpLoad.cpp, which the
counter took for a cast of `* n`. cast2's counter skips a parenthesised type that follows `sizeof`.

- **No cast left:**
  - `RwRenderStateSetValue` (#6086) 53 times. That includes the states cast1's script didn't take, whose value went
    through `(void *)(uintptr_t)`: the border and fog colours (`RWRGBALONG`), the alpha reference, and the PS2
    visuals' vertex alpha.
  - `RpMaterialGetColor` already returns an `RwRGBA *`, so its two casts are gone.
  - `CVisibilityPlugins::SetClumpModelInfo` takes its vehicle model info through `AsVehicleModelInfo`, after its
    `MI_TYPE_VEHICLE` test.
  - `GetRwClump` twice.
- **Named casts left:**
  - **29 `static_cast`:**
    - the RW callbacks' `void *` data;
    - the ordered render list's `void *` entries (`RenderAtomic`, `RenderEntity`);
    - `CMemoryMgr::Malloc`;
    - the aligned allocations' stored pointer, read back through `void **`.
  - **19 `reinterpret_cast`:**
    - the aligned allocations' address arithmetic (`uintptr_t`);
    - the clump model info that `SetFrameHierarchyId` keeps in the frame's id slot;
    - an `RwObject` as the atomic it is;
    - the mesh array after its header;
    - integers passed through a callback's `void *`;
    - `CFileMgr::Read` into the raster type counts.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy over the folder, ctest, `save-roundtrip.py codec` and `codec --ps2` against main's, and the headless
pixel compare against main, through the no-audio wrapper.

**A Windows check without Windows.** The D3D9 units that Linux leaves out (port/linux/platform-units.cmake) can be
syntax-checked here with the nix shell's clang:

```sh
clang++ --target=x86_64-w64-mingw32 -nostdinc++ -isystem <mingw gcc>/include/c++/16.2.0 \
  -isystem <mingw gcc>/include/c++/16.2.0/x86_64-w64-mingw32 -fsyntax-only -std=c++17 -fms-extensions \
  -I src -isystem src/RenderWare/include -idirafter <mingw-w64 dev>/include <unit>.cpp
```

These are the mingw-w64 headers and its libstdc++ from the nix store. Main's four Pipes/MBR units pass it cleanly.
It isn't MSVC, but it catches a wrong named cast, so it is used for Pipes next. The script is in
`~/.cache/gtasa-maintainer/cast2-scripts/wincheck.sh`.

**Next.** Pipes.
