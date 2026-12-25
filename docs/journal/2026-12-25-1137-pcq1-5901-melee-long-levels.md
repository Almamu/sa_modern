# 2026-12-25: #5901, melee.dat's long hit levels (HL, LL, GL) are read

**Done** (pcq1): `CTaskSimpleFight::GetHitLevel` compares the whole string with "HL", "LL" and "GL" before the single
letters, so `MHIT_LEVEL_HIGH_LONG`, `LOW_LONG` and `GROUND_LONG` are returned. PC compared the first character with
the multi-character constants after testing H, L and G, so every long level was read as its short one.

**What changes in play**: the 17 attacks melee.dat gives a long level: every moving/running attack (AMOVING) of the
fist, boxing, kung fu and kickboxing sets, the bat, knife, golf club, katana, chainsaw, dildo and flowers; kickboxing's
second attack, KICK_STD's second; the chainsaw's three standing attacks; the bat's ground attack (GL). Against peds
(not cars or objects) they now get what the code gives the long levels: half the attack's radius more in the
bounding test and, when the first sweep misses, a second sweep 1.5 radii further on. Their strike points are the same
(melee.dat's LEVEL_HL/LL/GL offsets equal H/L/G's). `CTaskSimpleBeHitWhileMoving`'s HIGH_LONG branch stays unused: PC
never makes that task.

**Checked**: x86-64 Linux port, headless, with a scratch hook (never committed): the fist's running attack
(UNARMED_1 AMOVING, radius 0.4) struck through `FightStrike` at a ped standing 1.0-2.4 m ahead. Before: hits up to
1.2 m. After: hits up to 1.8 m; the ped reels in the frames. The loaded levels: AMOVING 0 (HIGH) before, 4 (HIGH_LONG)
after.

**Learned**: no mission depends on these attacks reaching less far. The forced fights (the gym trainers, the mission
brawls) use the same combos for both sides, so a running attack connects a little further for the player and the
peds alike; nothing in main.scm measures a melee's reach.
