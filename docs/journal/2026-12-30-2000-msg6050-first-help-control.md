# 2026-12-30: #6050, the hospitals' and the police station's first help no longer takes the player's control

**Done** (msg6050, sa_scm_sources#34, a script change): the info pickups at County General, All Saints
(`wasted_help1`, `wasted_help2`) and the Los Santos police station (`busted_help1`), which the player meets on
respawning there after the first death or arrest, played a cutscene in `game_help_loop` (main.sc): control off,
widescreen bars and a fixed camera for 24 s (HOSP_1-3) or 32 s (BUST_1-4), each text `PRINT_HELP_FOREVER` and
`WAIT 8000`, with no way to skip it. Now the player keeps control and the camera, and the same texts are help boxes,
one after another, each for as long as the game shows a help box (its lines and 3 s), the next once no other box is
up, none while on a mission. scm/sources moves to that commit.

**How it keeps saves** (sa_scm_sources' `tools/check-saves.py` passes: 754 bytes appended, one hooked GOTO):
- the new code is at the very end of the main section, after the two-player loop of #5954, and `game_help_loop`'s
  last GOTO goes through it on its way back to `game_help_loop_inner`, as gym_loop's goes through the two-player
  loop. It never waits, so the HELP thread is only ever saved at a WAIT of its 1.0 code;
- no new globals: `wasted_help` and `busted_help` (0 not seen, 1 seen in 1.0) become 2 once the new code has taken
  over (the old block runs only at 0), then 10 * the text's number + its phase (to print, printed, on screen). The
  HELP thread's locals 0-5 and TIMERA, unused by it, hold the rest. A save from before (0) gets the new help; a save
  with 2 or more in the 1.0 scripts shows none, and its pickups do nothing there.

**Learned**:
- The help isn't shown on the death or arrest itself: it's the yellow info pickup by the hospital's or the precinct's
  door, a few metres from the respawn point, so a player who walks the other way never sees it.
- `HAS_PICKUP_BEEN_COLLECTED` consumes the collection (`CPickups::IsPickUpPickedUp` clears its entry), so only one
  test may see it: the arming to 2 keeps the old block from testing at all.
- `game_help_loop` ends itself once its bike, car, drive-by and hub helps are all done, hospital help seen or not,
  as in 1.0; the help boxes are timed ones, so none is left on screen if it ends in the middle.

**Checked** (i386 Linux port, GL ES 2 on a private Xvfb with llvmpipe, a scratch scene hook never committed, scratch
HOME/XDG/GTASA_USER_DIR, no input devices, audio off; `tests/saves/grove.b`, a save from before the change, loaded in
both): the hook kills or arrests CJ 1 s after the load, puts him on the pickup once he has respawned and holds the
left stick forward. Before (main's scripts): controls taken (`DisablePlayerControls` 32) and widescreen for 24 s at
the hospital and 32 s at the precinct, CJ standing still. After: controls never taken, no widescreen, CJ walks off at
once while HOSP_1-3 and BUST_1-4 show in turn (8-10 s each), the save from before playing on. `build-scm.py --check`
passes (the base is untouched); script.img is unchanged. Evidence: `images/6050/` in the wiki.
