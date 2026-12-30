# 2026-12-30: cast1, src/Game/Vehicles without C-style pointer casts (#6074)

**Done.** This is the third folder of #6074, after Task (#6078) and Control (#6082). `src/Game/Vehicles` had 553
C-style pointer and reference casts, and now has none.

- **The shared helpers:**
  - `GetRwClump`: 94 uses, and the clump model's own `CClumpModelInfo::GetClump` (Android's) for two
    `m_pRwObject` reads of a model info.
  - the typed REGREF / TIDYREF overloads: 29 casts gone.
  - `AsVehicleModelInfo` 79, `AsPlayerPed` 30, `AsAutomobile` 23, `AsVehicle` 15, `AsPhysical` 12, `AsTrain` 10,
    `AsPed` 10, `AsTask<T>` 5, `AsBike` 4, `AsObject` 2 and `AsPedModelInfo` 1.
- **The helpers #6082 added:**
  - `AsPlane` 9, `AsHeli` 4, `AsBoat` 3 and `AsBmx` 1.
  - The rewriting script now also takes an unqualified test on `this` (`GetVehicleType() == VEHICLE_TYPE_PLANE`
    inside a CVehicle method, or a `switch` on it) as a type test.
- **`RwRenderStateSetValue` (RwStuff/RenderState.h, the coordinator's design, 2026-12-30):**
  - RW's `RwRenderStateSet` takes every value as a `void *`, and C++ has no named cast from an enum to a pointer. A
    blend mode, a cull mode, TRUE / FALSE or an alpha reference now goes through this one inline, which does the
    conversion once: 48 calls here.
  - It takes an `intptr_t`, so a signed value widens as the C cast widened it, and an unsigned one too.
  - A pointer (a raster, `nullptr`) still goes to `RwRenderStateSet` itself, with no cast.
  - No getter twin: `RwRenderStateGet` already takes `&value` as a plain `void *`.
  - It stays out of src/RenderWare, which is RW's own code.
- **Named casts for the rest:**
  - 117 `static_cast`:
    - unchecked downcasts (`CAutomobile`, `CPlane`, `CHeli`, the water creatures taken from their list);
    - `RwV3d` to `CVector`;
    - `void *` callback data.
  - 50 `reinterpret_cast`: RW plugin and callback data, including integer user data such as
    `VEHICLE_ATOMIC_DONTCULL`, written `reinterpret_cast<void *>(static_cast<intptr_t>(x))`; `RwObject` to
    `RpAtomic` (22); `RwMatrix` and `CMatrix` views of each other.
  - 3 `const_cast`: in `CVehicle::CanPedJumpOutCar`, a const method that slows the vehicle when a ped jumps out.
    PC's code changes the vehicle's speeds there, through `this`.

**Checked.** The same checks as #6078 and #6082, listed in the pull request:

- the x86-64 and i386 ports with warnings as errors;
- `format --check`;
- clang-tidy over Vehicles;
- ctest;
- the save round trip `codec` and `codec --ps2`;
- the pixel compare on four scenes against main.

**Next.** Peds, Event and EventHandler, then Renderer with `RwRenderStateSetValue` (after the gfx1 and smap2 pull
requests on its shadow files merge).
