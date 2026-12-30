# 2026-12-30: cast2, src/Game/skeleton without C-style pointer casts (#6074)

**Done.** This is the skeleton folder (RenderWare's application skeleton) of #6074. It had 4 C-style pointer casts,
and now has none.

- **Named casts left:** 4 `static_cast`:
  - the command line events' `void *` parameter as the `RwChar *` string it is;
  - `CMemoryMgr::Malloc` for the preset views and their descriptions.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy over the folder, ctest, `save-roundtrip.py codec` and `codec --ps2` against main's, and the headless
pixel compare against main, through the no-audio wrapper.
