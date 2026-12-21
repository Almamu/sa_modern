# The bike school's three prize bikes all appear (#5743)

**Report** (ppastene, v0.2.5 on Fedora): with gold in all six bike school tests only one of the three prize bikes stood
outside the school; after a save and a return still one, after a restart two, never three. Also: the school's success
tune plays for a first medal but not when a test is redone for a better one.

**Cause of the bikes, PC's own.** `initial.sc` makes the three generators (FREEWAY, FCR900, NRG500, high priority,
the population limit ignored) side by side at x 1174.5, 1.6 and 1.9 units apart; `bikesch.sc`'s cleanup switches each
tier on. `CCarGenerator::CheckForBlockage` takes anything within the two bounding spheres (2D) as in the way, and a
bike's sphere reaches 1.0-1.4 units out, so the first bike made blocked its neighbour. A blocked generator sets
`bWaitUntilFarFromPlayer` and tries again only after the player has left the 160-unit range; back in range the
generators run one per frame (`CARGEN_PROCESS_STEPS`), the first makes its bike and blocks the next again: one bike
when the middle one runs first, two when an outer one does (the outer two are 3.5 apart). A second way in: the test ran
before the model was asked for, and with the model not loaded there's no collision box, so anything within 2 units
blocked it. The code is PC's (the same in Android's and the PS2's `cargen.cpp`); v0.2.5 and main have the same.

Measured with a scratch hook on the x86-64 Linux port (never committed): a new game, the player put where the
school's pass puts him, the three generators switched on as the cleanup does, then away (900 units) and back twice;
the hook logged every blockage (`gen 38 (FREEWAY, radius 1.186) blocked by FCR900 ... radius 1.438, 2D distance
1.598`). Before: 1, 1, 2 bikes at 30 fps and 144 fps. After: 3, 3, 3 at both.

**Fix** (`cargen.cpp`): a vehicle the spheres find blocks only when its collision box, seen from above, meets the new
vehicle's (separating axes, with a quarter unit of room round each); peds keep the sphere test. The model is asked for
before the test, and the test waits for it. A gameplay change, so the pull request is a draft for the user to test.

**The tune: PC's own design, left.** `bikesch.sc` plays `SOUND_BIKE_AWARD_TRACK_START` only in its "opening next
level" branch (`IF bs_open_tests = N` and a score over 69): the first pass of the newest test, which opens the next.
A better medal on a test already passed goes through the medal branch only (the medal flags, the score screen), which
has no sound. Every revision of the script in sa_scm_sources (REV 1, the original release; REV 2; PC's REV 3) has it
the same, so it isn't a fix.
