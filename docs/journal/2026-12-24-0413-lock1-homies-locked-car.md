# 2026-12-24: Recruited homies no longer get into a car locked to CJ (lock1, #5849)

The user's report: "homies being able to get into a locked car. It's a known exploit used in Life's a Beach to get the
doors open."

**Learned.** Life's a Beach is `strap1.sc` (`MUSIC1`, mission 31). Its sound van (a Pony) is `LOCK_CAR_DOORS ...
CARLOCK_LOCKOUT_PLAYER_ONLY` until the DJ gets in (`TASK_ENTER_CAR_AS_PASSENGER m1_DJ`, then `LOCK_CAR_DOORS
CARLOCK_UNLOCKED` once `IS_CHAR_IN_CAR m1_DJ`). `CVehicle::CanPedOpenLocks` lets every non-player through that lock,
which is how the DJ gets in. A player's group follows the leader into a car by `EVENT_LEADER_ENTERED_CAR_AS_DRIVER`.
`CTaskComplexEnterCar::CreateFirstSubTask` raises it as soon as CJ *starts* to enter, before any lock is looked at. The
followers' `CTaskComplexEnterCarAsPassengerWait` waits in `CTaskSimpleWaitUntilPedIsInCar` only until the leader stops
walking to the door, then sends them in as passengers (`CTaskComplexEnterCarAsPassengerTimed`). The lock then turns CJ
away (`TASK_SIMPLE_CAR_OPEN_LOCKED_DOOR_FROM_OUTSIDE`, then stand still, then finished), but nothing tells the group, so
the homies open the van's doors and get in. A `CARLOCK_LOCKED` car stops them at the handle (they rattle it too) and
its doors stay shut. PC already has the event for a leader who gives up, `EVENT_LEADER_QUIT_ENTERING_CAR_AS_DRIVER`
(`IsPlayerToQuitCarEnter`: the player walks away mid-entry). It applies only while the group is answering a
leader-entered event, and its response sends the followers' enter tasks to a `CTaskComplexLeaveCar` and gets
followers already inside out.

**Done.** In `CreateNextSubTask_AfterSimpleCarAlign`, when the lock refuses a driver who leads a group, the group gets
`EVENT_LEADER_QUIT_ENTERING_CAR_AS_DRIVER`, under the same test `CreateFirstSubTask` uses before it raises the entered
event. `CanPedOpenLocks` is unchanged, so mission peds (the DJ) and script-tasked entries still get into player-locked
cars. Unlocked cars are unchanged.

**Checked.** The headless Linux x86-64 port (Vulkan, headless sway, scratch HOME/XDG/`GTASA_USER_DIR`, no input
devices), with a scratch hook on top of the scene hook:
- Grove Street: a Pony beside CJ, one or two Families peds added to his group, F tapped every 1.5 s (0.7 s and 1.0 s
  tried too). Locked to the player (3): before, a homie opened a door and sat in the van every time (a rear door with
  two homies, the front passenger door with one). After, they stand down and the van stays empty. Unlocked (1): CJ
  and the homie get in, the same before and after. `CARLOCK_LOCKED` (2): nobody gets in, before or after.
- Life's a Beach itself: MUSIC1 started from a new game, CJ put by the sound van (lock 3, rear doors open) with a
  recruited homie, F tapped. Before: the homie opens the front passenger door and sits in the van (and with CJ
  nearer a perimeter Voodoo, `CARLOCK_LOCKED`, he rattled its handle). After: he stands down and the van stays empty.
  The mission's own way in (the DJ, then the unlock) doesn't go through the changed branch. The images are in the
  wiki's `images/5849/`.
- CJ following a homie in through the door the homie opened didn't happen in these runs. CJ's driver door choice
  (`GetNearestCarDoor`) avoids a door a groupmate is getting in at or sitting behind, and a door that isn't fully open
  still gets the lock test. CJ was seen heading for the van's front passenger door while the homie had it open. The
  fix takes away the open doors as well, because the homies don't go in at all.
