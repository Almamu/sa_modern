# 2026-12-30: cast2, src/Game/Objects without C-style pointer casts (#6074)

**Done.** This is the Objects folder of #6074. lim1's and lim2's pull requests, which changed it, have merged.
`src/Game/Objects` had 57 C-style pointer casts, and now has none.

- **No cast left:**
  - `GetRwClump` 15 times;
  - `RwRenderStateSetValue` 5 times;
  - the typed REGREF twice (the dummy's related object, the winch's object);
  - `CCutsceneObject::SetModelIndex` gives the anim blend clump its move speed as `&m_vecMoveSpeed.x`, the
    `float *` it wants;
  - `AsObject`, `AsPed`, `AsVehicle` and `AsVehicleModelInfo` after their type tests.
- **Named casts left:**
  - **18 `static_cast`:**
    - the pools' `void *`;
    - the clump model infos;
    - the procedural objects' list items (`EntityItem_c`);
    - the damage entity as a vehicle or a car, which PC doesn't test;
    - the two `nullptr`s that pick `AttachEntityToEntity`'s overload.
  - **15 `reinterpret_cast`:**
    - the break manager's single allocation, cut into its arrays by byte offset;
    - its "present" flag kept in the info pointer;
    - an object's `RwObject` as its atomic.
- **Later:** the procedural objects' lists can become `TList_c<EntityItem_c>` once #6111 (Effects) merges.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy over the folder, ctest, `save-roundtrip.py codec` and `codec --ps2` against main's, and the headless
pixel compare against main, through the no-audio wrapper.
