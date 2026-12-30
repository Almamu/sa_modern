# 2026-12-30: cast2, the events' and tasks' const_casts (#6074)

**Done.** One of #6074's later-pass items: give the event constructors and the task parameters the constness of
what they keep, which removes most of the `const_cast`s. `src/Game` had 59 `const_cast`s, and this leaves 33.

- **Events** (Events.h and Events.cpp):
  - These constructors took the entity as a `const` pointer, then stored it in a non-const member with a
    `const_cast`, because REGREF writes through the member:
    - `CEventVehicleCollision`, `CEventPedCollisionWithPed` (and its two subclasses), `CEventObjectCollision`;
    - `CEventBuildingCollision` (and `CEventPotentialWalkIntoBuilding`);
    - `CEventDraggedOutCar` and `CEventPedEnteredMyVehicle`.

    They now take the non-const pointer they keep.
  - Two `GetVehicle()` getters handed out their non-const member as `const CVehicle *`. They now return it as it
    is.
  - `CPedDamageResponseCalculator` keeps its inflictor as a `CEntity *`, the type it passes on to the damage event
    and to the victim's last damage entity.
  - With those, `CEventHandler` no longer casts the const away from the other ped of a ped collision (7 times),
    from the collision vehicle, or from the knocked-off bike's vehicle (twice).
- **Tasks:**
  - `CTaskComplexWalkRoundCar` takes its vehicle as the `CVehicle *` it keeps.
  - `CCarEnterExit::MakeUndraggedPassengerPedsLeaveCar` and `MakeUndraggedDriverPedLeaveCar` take the vehicle, and
    the dragging ped, non-const, as the events they create need. Their callers already hold non-const ones.
  - `CTaskTimer::IsOutOfTime` restarts a stopped timer, although it is const. Its start time and stopped flag are
    now `mutable`, as that const method needs; the layout doesn't change.
- **Vehicles:** `CVehicle::CanPedJumpOutCar` damps the vehicle's turn and move speed (PC's behaviour, kept). It is
  no longer `const`. Its three callers hold a non-const vehicle.
- **Left as they are:**
  - `CTask::MakeAbortable` and the group event handler set flags on the `const CEvent` they're given; changing
    every task's `MakeAbortable` is a much wider change.
  - `CEventHandler::ComputeEventResponseTask(const CPed &, const CEvent &)`.
  - `CPedGeometryAnalyser::IsEntityBlockingTarget`'s entity: making it const runs through the bounding box
    helpers' corner code.
  - The RenderWare API's const returns (skin data, D3D caps).
  - `FxSystem_c::AddParticle`'s position (the particle chain).
  - `CTaskComplexWalkRoundCar` moving the ped to measure a route, and putting it back.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy, ctest, `save-roundtrip.py codec` and `codec --ps2` against main's, and the headless pixel compare
against main, through the no-audio wrapper.
