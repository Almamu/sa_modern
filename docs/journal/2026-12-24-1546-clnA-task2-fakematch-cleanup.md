# 2026-12-24: #5854 cleanup, Task: the rest

**Done.** The 21 FAKEMATCH mentions in 12 files (tags, and the "accepted as readable / was FAKEMATCH" notes) are
gone, with the forms they kept: IL-only includes (four files), TaskAnims' dead forward call, TaskCollisionResponse's five FINISHED cases written apart (one label list now), TaskFlee's assignment written in both arms (once now), TaskPolice's guessed model-index test, TaskCarUtils' duplicated switch arm, its always-false quick-jack test (now `return false`, as PC compiled it), two locals in IsVehicleHealthy, and TaskCarUtils' 1,000-line matching log. Behaviour-neutral: same evaluation order, integer widths and float operations;
code removed was dead (`if (0)`, false `bDebug` flags, stores nothing reads, functions nothing calls).

**Learned.** The issues those tags name (#2104, #2686, #2748, #2781, #4010, #4216, #4262, #4374, #4398, #4402, #4405,
#4415, #4918, #4966, #4979) no longer exist in sa_modern or gtasa-windows-matching, so there was nothing to close.

**Decided.** Where the readable form would change a float expression's order or an integer's width, the
code stays as it is and only its matching notes went.

**Next.** The other cleanup agents' areas (#5854 phase 3).
