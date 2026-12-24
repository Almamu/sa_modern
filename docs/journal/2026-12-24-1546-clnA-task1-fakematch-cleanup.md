# 2026-12-24: #5854 cleanup, Task: TaskAttack, TaskPlayer, TaskCar

**Done.** The 29 FAKEMATCH mentions in 3 files (tags, and the "accepted as readable / was FAKEMATCH" notes) are
gone, with the forms they kept: TaskAttack's `goto rhs_join` (now a break), the double hit's command reset written in both arms (once now), redundant brackets round the mass; PlayerControlFighter's direct member reads (now GetPedIntelligence() and GetWeaponLockOnTarget(), as Android) and its invented dead SPRINTAWAY store; TaskCar's eight FINISHED-only cases written apart (one label list again, as Android), an unused pPassenger local, an IL-only include; and the matching notes on all of them. Behaviour-neutral: same evaluation order, integer widths and float operations;
code removed was dead (`if (0)`, false `bDebug` flags, stores nothing reads, functions nothing calls).

**Learned.** The issues those tags name (#2104, #2686, #2748, #2781, #4010, #4216, #4262, #4374, #4398, #4402, #4405,
#4415, #4918, #4966, #4979) no longer exist in sa_modern or gtasa-windows-matching, so there was nothing to close.

**Decided.** Where the readable form would change a float expression's order or an integer's width, the
code stays as it is and only its matching notes went.

**Next.** The other cleanup agents' areas (#5854 phase 3).
