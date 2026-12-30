# 2026-12-30: cast1, src/Game/Event and EventHandler without C-style pointer casts (#6074)

**Done.** This is the next folder pair of #6074, after Task, Control and Vehicles (#6078, #6082, #6086).
`src/Game/Event` and `src/Game/EventHandler` had 376 C-style pointer casts, and now have none:

- **The shared helpers:**
  - the typed REGREF / TIDYREF overloads: 97 casts gone;
  - `GetRwClump`: 7;
  - `AsEvent<T>` 81, `AsTask<T>` 66, `AsPed` 53, `AsVehicle` 13, `AsBike` 5, `AsPlayerPed` 4, `AsCopPed` 2 and
    `AsAutomobile` 1.
  - `(CEvent *)` and `(CTask *)` casts of a pointer that is already one are dropped, not turned into
    `AsEvent<CEvent>`.
- **`static_cast`:** 24 new, for downcasts the code makes without a type test.
- **`const_cast`:** 22. These are the places where PC's code dropped a const that the original declarations have:
  - The event constructors take their entities as `const CPed *` / `const CVehicle *` and keep them in the
    non-const members that REGREF registers (CEventVehicleCollision, CEventPedCollisionWithPed,
    CEventObjectCollision, CEventBuildingCollision, CEventDraggedOutCar, CEventPedEnteredMyVehicle).
  - CPedDamageResponseCalculator::ComputeDamageResponse copies its const inflictor into a new CEventDamage and into
    `pLastDamageEntity`.
  - The const `ComputeEventResponseTask(const CPed &, const CEvent &)` runs a non-const handler on them.
  - The event's `const` vehicle goes on to the hit-by-car and passenger tasks.
  - The look-at calls take the collided ped as non-const.
  - Making those parameters const would spread through the task and IK constructors. That is a later pass.
- `CTaskComplexKillPedOnFoot::GetTargetPed` is const now. It is the same one-line change the Peds pull request makes,
  so whichever merges second gets it unchanged.

**Learned.** A third script tries each const-dropping cast without any cast first, and puts it back as a `const_cast`
only where the compiler then rejects the line. That way a const pointer that is only read keeps no cast at all. Its
first version matched the expression as a substring (`pVehicle` inside `m_pVehicle`) and wrote nonsense, which the
next build caught. It now matches whole identifiers.

**Checked.**

- the x86-64 and i386 ports with warnings as errors;
- `format --check`;
- clang-tidy over both folders: no finding;
- ctest: passes, apart from crash_notice, which fails on main in this sandbox too.
- The save round trip and the pixel compare are made once game runs are allowed again: they're paused while the
  user tests (the coordinator, 2026-12-30).
