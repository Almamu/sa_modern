# 2026-12-30: cast2, src/Game/Maths without C-style pointer casts (#6074)

**Done.** This is the Maths folder of #6074. `src/Game/Maths` had 16 C-style pointer casts, and now has none.

- **No cast left:** `CMatrix::CopyToRwMatrix` copies its four rows through `GetRight`, `GetForward`, `GetUp` and
  `GetTranslate` (each a `CVector`, which is an `RwV3d`). Before, it cast each row's first float to `RwV3d *`
  again.
- **Named casts left:** 8 `reinterpret_cast`, those same accessors' views of a row's first float (`xx`, `xy`, `xz`,
  `tx`) as the `CVector` it starts. They are the only place in the folder where that view is spelled out.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy over the folder, ctest, `save-roundtrip.py codec` and `codec --ps2` against main's, and the headless
pixel compare against main, through the no-audio wrapper.
