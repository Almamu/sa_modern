# 2026-12-30: cast2, src/Game/Buildings without C-style pointer casts (#6074)

**Done.** This is the Buildings folder of #6074. lim1's IPL change (#6105) has merged. `src/Game/Buildings` had 25
C-style pointer casts, and now has none.

- **One cast instead of twelve:** the binary IPL header reader's `OffsetAt` lambda now returns the 32-bit file
  offset already widened into a `void *`, which is what the header's ten `void *` sections hold until the IPL is
  loaded. The two typed sections take it with a `static_cast`, and the ten `(void *)` casts are gone.
- **Helpers:** `AsBuilding` after `GetIsTypeBuilding()` in `CIplStore::IncludeEntity`.
- **Named casts left:**
  - **12 `static_cast`:**
    - the IPL store's `void *` callback data;
    - the pools' `void *`;
    - the two typed header sections;
    - an object from the object pool's loop over `CEntity *`;
    - a dummy after `GetIsTypeDummy()`, which has no helper.
  - **6 `reinterpret_cast`:**
    - the binary IPL's "bnry" tag and its instance and car generator sections, read from the file's bytes;
    - the header offsets widened into pointers.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy over the folder, ctest, `save-roundtrip.py codec` and `codec --ps2` against main's, and the headless
pixel compare against main, through the no-audio wrapper.
