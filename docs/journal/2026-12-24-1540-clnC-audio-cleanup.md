# 2026-12-24: #5854 phase 3, Audio's FAKEMATCH forms rewritten (clnC)

**Done.** Every FAKEMATCH tag and "was FAKEMATCH" note in `src/Game/Audio/` (25) is gone: UpdateVirtualChannels' dead
49-statement debug block and its overwritten store (#2740), CAEPedAudioEntity's CLAMP_TO_UNIT macro (a token
sequence spelled for cl's jump threading; now a plain ClampToUnit function giving the same result, a NaN included),
a `return` for a `break` at the end of a switch, a reference local kept only for call order, invented brackets in
CAESoundManager::Service and CAEVehicleAudioEntity, and the includes AEFrontendAudioEntity.cpp and
AETwinLoopSoundManager.cpp read only for their IL (#4918). The matching logs ahead of UpdateVirtualChannels and
Service went too.

**Decided.** Locals that change float results if inlined (fInverseRolloff, fTailRolloffFactor) stay, without the
matching notes.
