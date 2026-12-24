# 2026-12-24: #5854 cleanup, Control: scripts and the rest

**Done.** The 20 FAKEMATCH mentions in 12 files (tags, and the "accepted as readable / was FAKEMATCH" notes) are
gone, with the forms they kept: script8.cpp's IL-only includes and unused ScriptReturnIntMax stub, the tube checkpoint's colour read from COLMISSIONTUBE (same 255, 0, 0) where it read COLMISSIONTORUS for .rdata order, ADD_FLOAT_VAR_TO_FLOAT_VAR's global pointers named pGlobalVar again, pedpath's dead NodeCoors store, and the matching notes. Behaviour-neutral: same evaluation order, integer widths and float operations;
code removed was dead (`if (0)`, false `bDebug` flags, stores nothing reads, functions nothing calls).

**Learned.** The issues those tags name (#2104, #2686, #2748, #2781, #4010, #4216, #4262, #4374, #4398, #4402, #4405,
#4415, #4918, #4966, #4979) no longer exist in sa_modern or gtasa-windows-matching, so there was nothing to close.

**Decided.** Where the readable form would change a float expression's order or an integer's width, the
code stays as it is and only its matching notes went.

**Next.** The other cleanup agents' areas (#5854 phase 3).
