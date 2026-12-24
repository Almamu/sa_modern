# 2026-12-24: clang-analyzer's findings in Core and Vehicles (mod4b, #5854 phase 4)

**Done.** The gate's clang-analyzer checks are clean in `src/Game/Core/` and `src/Game/Vehicles/` (but
`UserSettings.cpp`'s stream read, which #5907 changes).

Behaviour changes where PC read garbage or out of bounds:
- `CAutomobile::SetBumperDamage`/`SetPanelDamage` looped over four bouncing panels of three (`i <= 3`): the fourth
  was `ChassisDoor` read as a panel (and could be set as one). Now three.
- `CFileLoader::LoadCollisionFile`: a model without its col model got a new one in an inner `pColModel` that hid the
  outer one, and the data went into the outer (unset, or the last model's): now into the new one.
- `CRenderer::SetupEntityVisibility`/`SetupBigBuildingVisibility` returned ENTITY_VISIBLE without a distance (the
  vehicles, the peds, the draw-last ones), and a fading entity was sorted by the caller's last value: now the camera
  distance. (Rendering: a fading vehicle's or ped's place in the alpha-sorted list.)
- `CDoor::Process`/`IsPushedOpen`: the aircraft canopies' `DOOR_AXIS_Y` left the push unset; now 0 (#5917 for the
  Y case the code meant).
- `CCamera`'s cinema cams read their shot table at -1 (14 for the heli and boat) when the cinema cam was already
  running for another vehicle: `CinemaShotCam` gives MOVIECAM0 there.
- The train generator's `PreviousNode` (unset when it didn't step), the rope's people pickup (read `RoofCoors`,
  unset there: the ped's position now), `SprayPaintWorld`'s alpha with `bFadeUp` false (unused).
- Crash guards: a crime with no victim, a vehicle's freebies with no driver and no player, a STATUS_PLAYER boat
  without its pad, `CFileLoader`'s non-atomic model, the aircraft gunflash index.

Impossible paths made explicit (defaults for the attach look direction, the wanted level, the entity and physical
type switches, the water's quad kinds, the cargen's boat class, the door anims' doors; zeroed `ColBoxOffset`, the
door times, the vehicle anim group lines' values, the screenshot row) and NOLINT with a reason where the analyzer
can't know (the idle cam's target, CamControl's target, the stat tables, the weapon aim offsets, the water quads'
corners, the mission train's engine, the gunflash table).

**Next.** The modernize pass in the area, then -Wwritable-strings.
