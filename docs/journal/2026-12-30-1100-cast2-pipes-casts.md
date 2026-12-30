# 2026-12-30: cast2, src/Game/Pipes' C-style pointer casts (#6074)

**Done.** This is the Pipes folder of #6074, after RwStuff (#6107). `src/Game/Pipes` had 126 C-style pointer casts
and now has 29. All 29 are RenderWare plugin offsets, which this issue leaves as they are:

- the car pipeline's material and atomic extensions (`offsetInObject`, `ms_envMapAtmPluginOffset`, and the
  material macro in CustomCarEnvMapPipeline.cpp and .h);
- the building DN pipeline's geometry extension (`ms_extraVertColourPluginOffset`, `DNGEOMNIGHTCOLTABLE`,
  `DNGEOMEXTENSION`).

The rewriter skips those statements (`SKIP_STMT` in cast2's copy of the script).

- **Proper types:** the DN pipeline's night colour stream callbacks, `pluginExtraVertColourStreamWriteCB` and
  `GetSizeCB`, get their geometry as `const void *`. They now read it as a `const RpGeometry *`, not through a cast
  that dropped the const.
- **No cast left:** `RwRenderStateSetValue` (#6086) 25 times. That includes the grass's PS2 alpha reference and the
  plants' saved cull mode, which went through `(void *)(uintptr_t)`.
- **Named casts left:**
  - **36 `static_cast`:**
    - RW callbacks' `void *` objects and data;
    - the resource entry's `void *` vertex declaration and vertex buffers, as D3D9 interfaces;
    - `RWSRCGLOBAL(curCamera)`;
    - `RwD3D9GetCaps`;
    - `CMemoryMgr::Malloc`;
    - the plant manager's entity list node;
    - the atomic model info that `GetModelType` has just checked.
  - **34 `reinterpret_cast`:**
    - the D3D9 resource entry header and instance data that follow their headers;
    - the locked vertex buffer's `void **`;
    - `RwTexCoords` read as `RwV2d`;
    - an `RwRGBA` and the specular float read as their 32 bits;
    - the prelight colours as `uint32`;
    - the mesh array after its header.

**Windows-only units.** Linux doesn't compile the four D3D9 pipelines in Pipes/MBR (port/linux/platform-units.cmake).
They hold 92 of the folder's casts. They were checked with clang against mingw-w64's headers
(`~/.cache/gtasa-maintainer/cast2-scripts/wincheck.sh`, #6107's journal), as main's are. That check caught the two
const drops above. The MSVC build of `gates` is the final check.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy over the folder, ctest, `save-roundtrip.py codec` and `codec --ps2` against main's, and the headless
pixel compare against main, through the no-audio wrapper.

**Next.** Effects, which lim1's merged pull requests no longer change.
