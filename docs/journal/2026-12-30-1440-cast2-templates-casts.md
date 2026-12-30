# 2026-12-30: cast2, src/Game/Templates without C-style pointer casts (#6074)

**Done.** This is the Templates folder of #6074. lim2's pool change (#6108) has merged. `src/Game/Templates` had 10
C-style pointer casts, all in `CPool`, and now has none.

- **Two accessors** (Pool.h, protected): `SlotPtr(index)`, the slot at an index as the `T` it holds, and
  `SlotIndex(pT)`, the index of the slot a `T` is in. `New`, `NewInRange`, `GetAt`, `GetSlot`, `Delete`,
  `GetIndex`, `GetJustIndex`, `GetJustIndex_NoFreeAssert` and `IsValidPtr` go through them. Before, each cast
  between `T *` and the byte storage for itself.
- **Named casts left:** 3 `reinterpret_cast`:
  - the two accessors;
  - `Init`'s caller-supplied storage taken as the pool's slots.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy over the folder, ctest, `save-roundtrip.py codec` and `codec --ps2` against main's, and the headless
pixel compare against main, through the no-audio wrapper. The pools hold every entity, so every scene uses this
code.
