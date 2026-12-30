# 2026-12-30: cast2, src/Game/Effects without C-style pointer casts (#6074)

**Done.** This is the Effects folder of #6074. lim1's shadows-and-effects pull request (#6099) has merged, so
nothing open changes the folder now. `src/Game/Effects` had 259 C-style pointer casts, and now has none.

- **Proper types:**
  - **`TList_c<T>`** (fxList.h): a `List_c` whose items are all one kind, `T`, which derives from `ListItem_c`. It
    has no member of its own, so the layout is the same. Its `GetHead`, `GetNext`, `GetTail`, `GetPrev`,
    `RemoveHead`, `RemoveTail` and `GetItemOffset` hand out a `T *`. The effects' lists use it:
    - `m_fxSystemList` and `m_fxSystemBPList` (FxSystem_c, FxSystemBP_c);
    - `m_entityFxList` (FxEntitySystem_c);
    - `m_particleList` and `m_emitterParticleList` (Particle_c).

    That removes 21 casts. Interiors, Ragdoll, Objects and Vehicles have `List_c`s of one kind too, and can use it
    in their own pull requests.
  - **`FxMemoryPool_c::GetMemArray<T>(count, alignment)`** (fxMem.h): `GetMem(count * sizeof(T), alignment)` as a
    `T *`. Its 39 uses replace each `(T *)GetMem(n * sizeof(T), ...)` cast, and with it the `sizeof` that repeated
    the type.
  - **One local per function for the settings:** each FxInfo `GetValue` casts its `void *settings` once, into
    `pEmission`, `pMovement` or `pRender`, and uses that. Before, it cast at each use; one function cast nine
    times. There are 28 of these locals.
  - Smaller ones:
    - `FxSystemBP_c::Load` keeps its new emitter in an `FxEmitterBP_c *` local;
    - `UpdateBoundingBoxCB` casts its particle and box once each;
    - the camera-relative trail takes the camera's position as `CVector(camMat->pos)`.
- **No cast left:**
  - `RwRenderStateSetValue` (#6086) 14 times, including the emitter's blend table entries, its vertex alpha flag
    and the PS2 fog it saves and puts back;
  - `GetRwClump` once.
- **Named casts left:**
  - **54 `static_cast`**, besides TList_c's own 7:
    - the 28 settings locals, and 4 single uses of `settings`;
    - the emitter's particles as `FxEmitterPrt_c`. Particle_c's only kind is the emitter's, and `m_particleList`
      belongs to the base `FxPrimBP_c`;
    - the emitter's blueprint as `FxEmitterBP_c`, and the bounding box callback's `void *` box;
    - `CMemoryMgr::Malloc`.
  - **No `reinterpret_cast`**, apart from `GetMemArray`'s.

`semdiff.py` lists only these intended changes: the locals, `GetMemArray`, the retyped lists and the trail's
`CVector`.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy over the folder (11 units), ctest, `save-roundtrip.py codec` and `codec --ps2` against main's, and the
headless pixel compare against main, through the no-audio wrapper.
