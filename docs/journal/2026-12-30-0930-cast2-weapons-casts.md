# 2026-12-30: cast2, src/Game/Weapons without C-style pointer casts (#6074)

**Done.** This is the Weapons folder of #6074, after Animation (#6103). `src/Game/Weapons` had 185 C-style pointer
casts, and now has none.

- **No cast at all:**
  - `CWeapon::Fire` and `FireInstantHit` set `pThisPed` once, from `pEntity` when it is a ped. Their `(CPed *)pEntity`
    casts now use it. Where a ped test of `pEntity` guards them, it is now `if (pThisPed)`, the same test, so clang-tidy's
    analyser can follow it.
  - `DoBulletImpact` does the same with its own `pThisPed`.
  - `FireInstantHit`'s vehicle branch takes `pEntity` as a `CVehicle *` once, into a local, for its 4 uses.
  - Where the code had just tested `pEntity == FindPlayerPed()`, it uses `FindPlayerPed()` itself. That is the same
    pointer, already a `CPlayerPed *`.
  - `CShotInfo::Update` compares its owner with `FindPlayerPed()` with no cast.
  - `CVector` is an `RwV3d`, so the `(RwV3d *)` casts of `CVector`s were only upcasts.
- **The shared helpers:**
  - `AsPed` 43, `AsVehicle` 24, `AsPhysical` 14, `AsObject` 5, `AsVehicleModelInfo` 2, `AsPlayerPed` 2 and
    `AsPedModelInfo` 1, each after a type test of the same entity, a `case ENTITY_TYPE_...` of a switch on its type,
    or, once, its model (the Sentinel).
  - `GetRwClump` 27 times, `RwRenderStateSetValue` 25 times, and the typed REGREF 3 times.
- **Named casts left:**
  - **13 `static_cast`:** downcasts that PC makes without a test:
    - the bullet's, the shot's and the explosion's owners;
    - the shot scanner's nearby peds;
    - the heat-seeking missile's target, which is the flare or the locked-on entity;
    - the satchel charge's thrower, cast once into a local;
    - `DoDoomAiming`'s shooter;
    - the driver in `DoDriveByShootings`;
    - the car whose occupant is shot;
    - and `CMemoryMgr::Malloc`'s `void *`.
  - **1 `const_cast`:** `AddGunshell`'s `const CVector &` position, passed to `FxSystem_c::AddParticle`, which takes
    an `RwV3d *`. Effects is still being changed by lim1, so making `AddParticle` take a const pointer waits for
    the later pass.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy over the folder, ctest, `save-roundtrip.py codec` and `codec --ps2` against main's, and the headless
pixel compare against main, through the no-audio wrapper.

**Found on the way.** The counter (cast.py) took `sizeof(RpGeometry *) * n` for a cast of `* n`. cast2's counter
skips a parenthesised type that follows `sizeof`. On main this matters only in RwStuff, which has 127 casts and not
130. Nothing cast1 rewrote had the form.

**Next.** RwStuff, without the plugin offsets (NodeNamePlugin, PipelinePlugin and TxdStore's parent slot).
