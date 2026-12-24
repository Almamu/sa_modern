# 2026-12-24: a ped near a Pay 'n' Spray can't die (#5840)

**Done**
- The user's report: a ped near a Pay 'n' Spray loses all its health but doesn't die, and keeps walking and fighting at 0
  health. It happens on our build and on the original PC 1.0 US exe.
- The first headless runs found nothing: the respray itself sets no proof, collision or frozen flag on any ped, and a
  ped placed in the garage could be shot, punched and blown up after the respray. The case only showed in the user's
  order of events: punch a ped so it fights CJ, then get resprayed while it's near the door.
- A scratch dump of the player's lock-on target (pns1's `live-dump.patch`, never committed) in the user's own build
  showed the cause. The ped's event group (16 slots) held 16 `CEventScriptCommand`s, queued one a frame. The history's
  current event was the punch (damage, priority 65), and the kill task on CJ was its response. Every later
  `CEventDamage` was dropped by `CEventGroup::Add`, the one that took its health to 0 among them.
- The two adders: `CWorld::CallOffChaseForAreaSectorListPeds` and `CPlayerPed::KeepAreaAroundPlayerClear`.
  - The garage calls `CallOffChaseForAreaSectorListPeds` every frame of CLOSING and CLOSED, and of OPEN while CJ's car
    is within 8 m. It queues a stand-still for each ped in the garage's box plus 10 m whose active kill task is after CJ.
  - `KeepAreaAroundPlayerClear` runs every frame while CJ's controls are off (`DisableControlsGarages`). It queues a
    smart flee, testing only the first queued script command for one.
  - The headless repro had 8 of each in the queue. Android's code is the same in both places. SilentPatch has no fix
    for it.
- The fix: both adders skip queueing when a script command with the same task is already queued, through
  `CPedIntelligence::HasScriptCommandOfTaskType`, a wrapper of `CEventGroup`'s own test. Before, the headless repro's
  ped took four punches, with all four damage events dropped, and fought on at 0 health. After, the queue holds at most
  3 events and the fourth punch kills it.

**Learned**
- A `CEventScriptCommand` is valid for as long as its ped lives, and it is taken only when it outranks the current event
  (53 against damage's 65). Code that queues one every frame for a ped busy with a higher event fills the ped's event
  group in 16 frames. From then on the ped takes no new event at all: no damage response, no death.
- `KeepAreaAroundPlayerClear` deletes nearby random peds that are off screen while CJ's controls are off. That's why
  headless peds behind a fixed camera vanished in the early runs.

**Next**
- Other code that queues script commands every frame without such a test could do the same. None was found among the
  per-frame callers (`ClearTasks` and `KeepAreaAroundPlayerClear` test already, the latter now properly).
