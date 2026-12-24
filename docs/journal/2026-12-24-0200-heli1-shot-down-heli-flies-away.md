# 2026-12-24: a police heli shot down keeps falling when the wanted level is cleared (heli1, #5831)

The user's report: shoot down a police helicopter, then enter AEZAKMI before it hits the ground. The heli flies away
still burning instead of finishing its fall and blowing up.

**Found.**

- A random police or news heli that's shot down isn't wrecked yet. `CHeli::BlowUpCar` gives it
  `MISSION_HELI_CRASH_AND_BURN` and health 0, and `CCarCtrl::SteerAIHeliToCrashAndBurn` spins it down. It blows up when
  it lands (`CAutomobile::ProcessControl`'s crash-and-burn test). Only then is it `STATUS_WRECKED` and scorched.
- `CHeli::UpdateHelis`' last loop sends away every heli in `pHelis` over the number the wanted level asks for
  (`CWanted::NumOfHelisRequired`). It skipped only the helis already on `MISSION_HELI_FLY_AWAY_FROM_PLAYER`. Once the
  wanted level was cleared (AEZAKMI's `CheatWantedLevel(0)`, the level lost or lowered, or
  `SWITCH_POLICE_HELIS off`), the falling heli was given `MISSION_HELI_FLY_AWAY_FROM_PLAYER` with a 100 m fly-away
  height. It climbed away on fire, never landed or exploded, and was removed far away.
- The reverse is the same bug. A heli shot down while it was already leaving got crash-and-burn from `BlowUpCar`, and
  the next `UpdateHelis` put it back on fly-away.
- The other police vehicles that are told to leave aren't affected. A burning car blows up on its own burn timer, which
  doesn't depend on its mission. News helis are in the same `pHelis` list and get the same fix. Script helis aren't in
  the list.

**Done.**

- `UpdateHelis`: a heli on `MISSION_HELI_CRASH_AND_BURN` keeps its mission and isn't counted against the helis wanted,
  as a scorched heli isn't (that one has already left the list). A live heli leaves as before.

**Checked.**

- The x86-64 Linux port with the scene hook, run headless at Los Santos airport. The hook gives wanted level 3, places
  the police heli the game generates near CJ, and shoots it down as a rotor hit does (`BlowUpCar`). It also makes CJ
  blast-proof, so the wreck doesn't kill him.
  - Shot down, then AEZAKMI 1 s into the fall. Before: crash-and-burn (58) turned into fly-away (42) at the cheat, and
    the heli climbed from 22 m to 94 m on fire. After: it kept falling, landed, blew up and was wrecked (status 5,
    scorched).
  - AEZAKMI, then shot down 2 s into its flight away. Before: back to fly-away within a frame, climbing from 38 m to
    89 m. After: it fell and blew up on the runway.
  - Shot down with no cheat (the control): the same fall and explosion as after the fix.
- Every platform builds (gates).
