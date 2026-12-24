# 2026-12-24: the lowrider minigames' car held after a pause (lowr1, #5846)

The user's report: "while playing the rhythm minigames you can move the lowrider car if you pause the game, press
movement keys and unpause".

**Cause.**

- The bounce minigames hold the car with `APPLY_BRAKES_TO_PLAYERS_CAR player1 ON`, set once when the dance is set up:
  `lowrider_game.sc` (LOWGAME, the lowrider meet's challenge) and `sweet6.sc`. It sets `CPad::bApplyBrakes`, which
  `CAutomobile::ProcessControlInputs` turns into full brake, handbrake and no gas.
- `CPad::Clear` cleared `bApplyBrakes` on every call, even with `bOkToClearTheDisableFlag` false, the call that keeps
  the script's control flags. The pause menu calls it that way on opening and on closing (`CMenuManager`), and so do
  the window's focus change (`osw.cpp`, `osw_linux.cpp`), a cutscene's end and the camera running out of film.
- The script never sets the brakes again, so from the first pause on the car drives. Android's `CPad::Clear` does the
  same (its menu clears the pad as well), so this isn't PC-only.
- The same hold is lost in the other scripts that use it (farlie1's driving school, desert2, desert5, doc2, smoke1,
  syn4, bikesch, boat).

**Fix** (`CPad::Clear`, `src/Game/Core/Pad.cpp`): `bApplyBrakes` is cleared only with the script's other control flags
(`Clear(true, ...)`: a new game, a load, the pad's construction). A mission's end still clears it
(`CMissionCleanup::Process`), and every script that sets it also turns it off or ends with its mission. No script change.

**Checked.** The x86-64 Linux port headless (sway, scratch user folders, no input devices), a new game with a scratch
hook: the LOWR mission started at the meet in a Savanna with hydraulics, the bet taken, LOWGAME's dance running. Then
Escape (the pause menu), W held in it, Escape again, and W pressed in play:

- before: `bApplyBrakes` 1 during the dance and 0 after the pause; the car drives off the dance spot;
- after: `bApplyBrakes` stays 1 and the car stays where it was.

Every platform builds (gates).
