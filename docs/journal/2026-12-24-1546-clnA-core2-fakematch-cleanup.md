# 2026-12-24: #5854 cleanup, Core: the rest

**Done.** The 34 FAKEMATCH mentions in 22 files (tags, and the "accepted as readable / was FAKEMATCH" notes) are
gone, with the forms they kept: headers read only for their IL (Clock, ControllerConfig, QuadTree, Timer, cutscenecamera), Game.cpp's dead `if (0)` references, the Range classes' guessed dead drawing, the unused PC stubs (ReturnFloat, ReturnFloatMax, CPad::IsPhaseEnded and GetAverageWeapon), Entity.cpp's two invented inlines (now nvc and nvcClump directly), CMousePointerStateHelper's steering Init call, Fire.cpp's dot product written out (now DotProduct), a redundant bracket in Main.cpp, and Ropes.cpp's 120-line matching log. Behaviour-neutral: same evaluation order, integer widths and float operations;
code removed was dead (`if (0)`, false `bDebug` flags, stores nothing reads, functions nothing calls).

**Learned.** The issues those tags name (#2104, #2686, #2748, #2781, #4010, #4216, #4262, #4374, #4398, #4402, #4405,
#4415, #4918, #4966, #4979) no longer exist in sa_modern or gtasa-windows-matching, so there was nothing to close.

**Decided.** Float expressions written in a matching order that differs from the natural one (Renderer's camera-still sum,
Physical's spring products, the Alpha/Beta brackets in Camera.cpp) keep their order: only the notes went.

**Next.** The other cleanup agents' areas (#5854 phase 3).
