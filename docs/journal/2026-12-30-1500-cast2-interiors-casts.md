# 2026-12-30: cast2, src/Game/Interiors without C-style pointer casts (#6074)

**Done.** This is the Interiors folder of #6074, the first to use #6111's `TList_c<T>`. `src/Game/Interiors` had
62 C-style pointer casts. It now has none, and only 2 named casts.

- **Proper types:**
  - The interiors' lists are `TList_c`s of the one kind of item each holds. They hand those items out with no
    cast, and that removes 44 casts:
    - `m_furnitureList` (Furniture_c) and `m_subGroupList` (FurnitureSubGroup_c);
    - `m_furnitureEntityList` and `m_furnitureEntityPool` (FurnitureEntity_c);
    - `m_interiorPool` (Interior_c);
    - `m_interiorGroupList` and `m_interiorGroupPool` (InteriorGroup_c).
  - `Interior_c::IsPtInside` takes its point as `const RwV3d *`. It only reads it, so `CInteriorManager` passes the
    ped's position with no cast. That is the one place a cast would otherwise have dropped const.
  - A `CVector` is an `RwV3d`, so the `(RwV3d *)` casts of the room corners were only upcasts.
- **Helpers:** `AsObject` 3 times, after the held entity's type test, and `AsPedModelInfo` 3 times.
- **Named casts left:** 2 `static_cast`: a furniture entity's `void *` data as the object it made.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy over the folder, ctest, `save-roundtrip.py codec` and `codec --ps2` against main's, and the headless
pixel compare against main, through the no-audio wrapper.
