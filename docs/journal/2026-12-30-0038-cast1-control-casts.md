# 2026-12-30: cast1, the casts of src/Game/Control (#6074)

**Done.** This is the second folder of #6074, after Task (#6078). `src/Game/Control` had 2,267 C-style pointer and
reference casts. 1,648 are left, and every one of them reads or writes a script's parameters or variables. That is
the script parameter decoding #6074 leaves as it is:

- `(float *)&ScriptParams[n]` (1,344 of them);
- the `pGlobalVar` / `pLocalVar` reads;
- `*(Int32 *)&temp_float` into ScriptParams;
- `CTheScripts::ScriptSpace` in onsctime.cpp;
- `pCurrentProgramCounter`.

The other 619 are gone:

- **The shared helpers from #6078:**
  - `GetRwClump` (38);
  - the typed REGREF / TIDYREF overloads (46);
  - `AsTask<T>` (30), `AsAutomobile` (30), `AsVehicleModelInfo` (26), `AsBike` (19), `AsPed` (10), `AsVehicle`
    (10), `AsObject` (7), `AsEvent<T>` (4), `AsPedModelInfo` (3) and `AsTrain` (2).
- **New helpers:** `AsPlane`, `AsHeli` (both test `GetVehicleType()`), `AsBoat` (`GetBaseVehicleType()`) and `AsBmx`.
  Each is in its own header (Planes.h, Heli.h, Boat.h, Bmx.h), with a const overload.
- **Type tests in a switch:** the rewriting script now also takes `case VEHICLE_TYPE_CAR:` under
  `switch (pVehicle->GetBaseVehicleType())` as a type test, and so carctrl's PlaceOnRoadProperly switches use
  `AsAutomobile` and `AsBike`.
- **`reinterpret_cast` (125):**
  - the replay buffer's packets (`CPacket...` at `&Record.m_pBuffer[offset]`);
  - the vehicle recordings' `CVehicleStateEachFrame` frames;
  - the path nodes read from the file (their 32-bit pointers, widened through `u_native`);
  - the tags' `RwObject` to `RpAtomic`;
  - the gang zones' 8-byte text labels;
  - `PC_Scratch` used as an entity list.
- **`static_cast` (259):**
  - downcasts the code makes without a type test, such as a script handle's vehicle that the command knows is a car;
  - `void *` data.
- **`const_cast`:** one, the script's `CTaskComplexUseEffect` on a `const C2dEffect &`.

**Learned.** The rewriting script had three bugs, all found and fixed in this folder:

- It took a `/*` inside a `//` comment for the start of a block comment, and skipped every cast after it. It now
  masks comments and strings properly. Task's count (1,241) is the same either way, but Control's was 1,801 by the
  old mask and is 2,267.
- It removed `(CEntity **)` from any `&x`. It now does that only inside REGREF, TIDYREF and
  CleanUpOldReference.
- It didn't see through a cast to a non-pointer type, as in `(CPathNode *)(u_native)x`.

A second script turns each `static_cast` that clang rejects between unrelated types into a `reinterpret_cast`, at the
error's line and column. A const drop is fixed by hand.

**Checked.** The same checks as #6078, listed in the pull request:

- the x86-64 and i386 ports with warnings as errors;
- `format --check`;
- clang-tidy over Control: 43 units, no finding;
- ctest;
- the save round trip `codec` and `codec --ps2`;
- the pixel compare on four scenes against main.

No save serialiser changes: the only reads touched are the path file, the vehicle recordings and the replay buffer,
and they keep their bytes.

**Next.** Vehicles, then Peds, Event and EventHandler. Core comes after the gfx1 pull requests that touch Renderer.cpp
and UserSettings merge. SaveLoad's serialisers stay as they are.
