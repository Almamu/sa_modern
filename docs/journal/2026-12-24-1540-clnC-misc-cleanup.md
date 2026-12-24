# 2026-12-24: #5854 phase 3, Weapons', Animation's, ModelInfo's, Event's and Interiors' FAKEMATCH forms rewritten (clnC)

**Done.** Every FAKEMATCH tag and "was FAKEMATCH" note in `src/Game/Weapons/`, `Animation/`, `ModelInfo/`,
`Event/` and `Interiors/` (28) is gone: the projectile update's `if (1)` (#2820), FireSniper's two identical
arms (#2269), the unused VecTarget, the photograph's written-out Magnitude, the auto-aim's bracketed range local,
the TakesPriorityOver tests as one expression, the event source's dead else, the vehicle frame's two calls of one
test, the skin weights' bracket, IsWeaponFlagSet's `?:`, and the includes read only for their IL in the animation
units (#4918, #4966).

**Decided.** CAnimBlendSequence's flag bitfield stays (its union with m_bitsFlag is the class's layout).
