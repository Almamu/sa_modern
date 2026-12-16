# 2026-12-16: a ped turns as at 25 fps at every frame rate, so Highjack's intro plays out at 30 fps (hj1, #5667)

drequivalent's report (#5667): in Highjack's intro, after the cutscene, CJ walks to Cesar, turns round and walks
slowly towards the camera with Cesar after him. The user reproduced it on main with the reporter's save, at a frame
limit of 30 only.

**The scene.** desert2.sc's scripted cut gives each a sequence: Cesar `TASK_GOTO_CHAR_OFFSET` to 3 m in front of CJ,
CJ to 5 m in front of Cesar, then a pause and a walk to the bike. A `CTaskComplexSeekEntity` refreshes its go-to's
target once a second and ends only if, when the go-to ends, the ped is within 1 m of the point as it is then. CJ gets
there as the second refresh comes; Cesar's own refresh turns him in the same frames, and the point 5 m in front of him
swings with his heading. If CJ is more than 1 m from it, he walks to the new point, behind him, and from then on each
chases the other's point (the turn and the slow walk in the video).

**Cause.** `CPed::CalculateNewVelocity` turns a ped once a frame: its rate times the time step times a multiplier that
starts at 0.1 and grows by 0.1 a time step; a turn left smaller than that step is halved, and the multiplier with it,
once a frame. The halving and the choice between the two branches go by frames. Cesar's turn in the frame after his
refresh was 3.8 degrees at 25 fps (the halving) and 6.7 at 30 (a full step, the multiplier having grown past the
turn left), so the point was 1.07 m from CJ at the end of his go-to at 30 fps, against 0.88 to 0.95 at 25.

**Fix.** A ped that isn't a player turns in PC's 25 fps frames, 2.0 of time step each, the first of a turn on the frame
it starts; a frame between two shows the step under way as far as its time step has gone. A frame of 2.0 (25 fps) is
PC's step, as before. Players keep PC's turn (theirs is the full rate or the heading at once, the same at every rate).
Three members are added to CPed (it is longer than PC's 0x79c in sa_modern only).

**Checked** on the x86-64 Linux port, headless (Xvfb, bwrap without input devices, scratch HOME/XDG, `GTASA_PORT_SELECT=skip`),
with the reporter's save (Monster, slot 2) and settings, the scene hook (not committed) and a few scratch logs (not
committed): the save loaded, Toreno's call answered with the pad, CJ put on the ranch's marker so main.scm's own trigger
starts the mission, the cutscene played, the frame limiter at the rate, the null renderer (exact frame times); the arrival
check's distance logged.

| frame limit | before: CJ's go-to ends | after |
| --- | --- | --- |
| 25 | 4 of 4 runs fine (0.88 to 0.95 m) | 4 of 4 (unchanged: the same paths) |
| 30 | 0 of 8: CJ turns round (1.07 m) | 8 of 8 fine (0.87 to 0.93 m) |
| 60, 144 | fine | fine |
| 20 | 3 of 4 fine | 3 of 4 fine (20 fps isn't PC's pace either way; not changed by this) |

The GL ES build on llvmpipe at a real 30 fps did not show the turn either before or after (its frames fall otherwise);
the null renderer's exact 30 fps shows it every time, as the user's desktop does.
