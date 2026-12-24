# 2026-12-24: the airport flight's cinema mode stuck after the plane is destroyed (cin1, #5837)

**Done.** The user: "if you manage to blow up the plane, the cinematic mode gets stuck instead of reset". It turned out
to be the airport flight between cities (planes.sc, bought at the ticket machine).
- planes.sc's flight loop does all of its work inside `IF NOT IS_CAR_DEAD pl_plane`.
- **The AT-400 explodes:** the player inside is wasted. The script's cleanup turns the cinema camera off and the HUD
  on, but not the widescreen the flight switched on. planes.sc isn't a mission (no `CMissionCleanup`), and
  `CGameLogic::RestorePlayerStuffDuringResurrection` doesn't touch the widescreen. The player came back at the
  hospital with the bars for good: no HUD, no radar, no camera-mode button.
- **The plane is dead and the player alive** (wrecked in water, `IS_CAR_DEAD`'s drowning case): the loop idled for
  ever, with the cinema camera on and the controls off.
- **The fix is Almamu/sa_scm_sources#28.** The cleanup switches the widescreen off when the flight had switched it on.
  A dead plane with the player alive calls the trip off as the landing tidies up (fade, the player by the ticket
  machine, camera behind, widescreen off). This PR moves the scripts' pin to it.
- **Cancel, not indestructible:** PC's script checks `IS_CAR_DEAD` at every use of the plane, so it means the plane to
  be destroyable and only misses the reset. Making it proof would change what players can do.

**How it was checked.** A scratch hook on the x86-64 port, headless. In a new game:
- the intro mission is ended by taking the player away, and the first-death hospital help pickups are removed;
- CITIES_PASSED is set to 1, and the player is put on the LA ticket machine's marker, so ADPLANE starts planes.sc;
- CROSS on the virtual pad buys the ticket, and `BlowUpCar` runs 12 s into the flight.

| case | before | after |
| --- | --- | --- |
| blown up | widescreen on for the 30 s after the respawn | off at the respawn, HUD and radar back |
| drowned (plane dead, player alive) | cinema camera flying on, controls off | back by the LA ticket machine with control |

**What threw the harness at first:**
- A new game's INTRO mission still runs in the mission space. Its `MISSION_HAS_FINISHED` cleanup, set off by the
  player's warp into the plane, switched the widescreen off and gave control back mid-flight, which hid the bug.
- The first death's hospital help (an INFO pickup at the respawn) brings its own widescreen and switches it off.
- Starting planes.sc while that cleanup removed the unused car recordings crashed in
  `CVehicleRecording::SaveOrRetrieveDataForThisFrame` (a null playback buffer). That only happens in the harness: a
  player can't start the flight during a mission.
