# 2026-12-24: #5854 cleanup, Core: Camera and World

**Done.** The 28 FAKEMATCH mentions in 3 files (tags, and the "accepted as readable / was FAKEMATCH" notes) are
gone, with the forms they kept: Camera.cpp's invented count-payment enum, its guessed zero `heightOffset` and always-true tolerance test (twice), SetCamDirectlyBehind(false) written out twice (now the call), a vector built member by member, a second object expression for the player's vehicle; World.cpp's doubled brackets round four DiCo numerators, two 2D sums written out (now Magnitude2DSqr), TestForBuildingsOnTopOfEachOther's guessed dead debug block (the function is empty, as PC compiled it), and the matching notes on all of them. Behaviour-neutral: same evaluation order, integer widths and float operations;
code removed was dead (`if (0)`, false `bDebug` flags, stores nothing reads, functions nothing calls).

**Learned.** The issues those tags name (#2104, #2686, #2748, #2781, #4010, #4216, #4262, #4374, #4398, #4402, #4405,
#4415, #4918, #4966, #4979) no longer exist in sa_modern or gtasa-windows-matching, so there was nothing to close.

**Decided.** Float expressions written in a matching order that differs from the natural one (Renderer's camera-still sum,
Physical's spring products, the Alpha/Beta brackets in Camera.cpp) keep their order: only the notes went.

**Next.** The other cleanup agents' areas (#5854 phase 3).
