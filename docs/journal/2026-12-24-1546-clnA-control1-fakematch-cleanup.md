# 2026-12-24: #5854 cleanup, Control: replay, carctrl, pathfind, pickups

**Done.** The 29 FAKEMATCH mentions in 4 files (tags, and the "accepted as readable / was FAKEMATCH" notes) are
gone, with the forms they kept: replay.cpp's `pAddress == pAddress` loop test, its two dead `bDebug` probes and the camera matrix scaled through float pointers (now CMatrix::ScaleAll twice); PickNextNodeToFollowPath's eleven pad locals (#2104) read in place; a three-statement negate-and-scale; CheckGrid's dead count (empty, as PC compiled it); RenderPickUpText's guessed dead block; redundant brackets; about 300 lines of matching notes. Behaviour-neutral: same evaluation order, integer widths and float operations;
code removed was dead (`if (0)`, false `bDebug` flags, stores nothing reads, functions nothing calls).

**Learned.** The issues those tags name (#2104, #2686, #2748, #2781, #4010, #4216, #4262, #4374, #4398, #4402, #4405,
#4415, #4918, #4966, #4979) no longer exist in sa_modern or gtasa-windows-matching, so there was nothing to close.

**Decided.** Where the readable form would change a float expression's order or an integer's width, the
code stays as it is and only its matching notes went.

**Next.** The other cleanup agents' areas (#5854 phase 3).
