# 2026-12-24: OG Loc: the burglary doors by Freddy's house are shut again after the mission (ogl1, #5841)

The user's report: "on the mission ogloc, if you fail the mission a nearby house can be entered".

**Learned.** OG Loc is Big Smoke's first mission, `smoke1.sc` (`twar7`, mission 27). It switches `LAHS1A` off at its
start and back on in its cleanup (`SWITCH_ENTRY_EXIT LAHS1A TRUE`), for a fail and a pass alike. `LAHS1A` is the
burglary interior shared by nine houses round Freddy's in East Los Santos (2383-2488, -1280 to -1392): its inside
(`gen_int2.ipl`, area 2) is a plain entry exit, open; each house's door, made from the house model's 2dfx, is a burglary
house's (flags `0x1406`), shut unless the burglary mission is on (`CEntryExitManager::AddOne`, `EnableBurglaryHouses`).
`SWITCH_ENTRY_EXIT` sets `EEFLAG_ENABLED` on every entry exit of the name, so the doors streamed in when the mission
ended were left open (`0x5406`) until the houses streamed out and their doors were made again, shut. A fail by Freddy's
house is where that shows: the player is right there.

**Done.** sa_scm_sources#31: the cleanup also runs `ENABLE_BURGLARY_HOUSES FALSE`, as burglary.sc's own cleanup does.
`scm/sources` moves to that pull request's head (3f2d5a6, on top of master 3b57730, so #26-#28 come along); **the pin
has to be moved to the squash-merge commit once sa_scm_sources#31 is merged.** No variable, the main section the same
(scmrev1's `scmhdr.py`: globals end 43808, main size 194146), mission 27 4 bytes longer: older saves load.

**Checked.** A headless Linux x86-64 port (Vulkan, headless sway, scratch user folders, no input devices) with a
scratch hook on top of the scene hook: a new game, INTRO ended, TWAR7 started as its trigger does, Smoke's car taken
to Freddy's street, the player out of it and the car blown up (mission failed), the `LAHS1A` entry exits dumped, then
CJ put 3.5 m in front of a door and the left stick held forward. Before: the doors open after the fail, CJ inside
(area 2). After: the doors shut, the inside open, CJ outside (area 0). Images: the wiki's `images/5841/`.
