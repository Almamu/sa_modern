# 2026-12-24: #5854 phase 3, Peds' FAKEMATCH forms rewritten (clnC)

**Done.** Every FAKEMATCH tag and "was FAKEMATCH" note in `src/Game/Peds/` (34) is gone, with what was kept only for
the original's bytes: PositionPedOutOfCollision's two always-true tests (#2303), the acquaintance scanner's two
run-once do-while loops (#2672), LoadDecisionMaker's call of the empty ClearDecisions (#4255), the stuck checker's dead
store of the player data, the run-over stand-in block under the always-zero nForceStep, ChooseCivilianOccupation's
stand-in test, PickRiotRoadBlockCar's never-true `C < 0` tests, DoesPlayerWantNewWeapon's always-false flag test, a
constant-first loop bound, PedGroup's eight unrolled member tests (a loop again), IsFollower's result flag,
AddEvent's `else` after a return, the extra locals and brackets in PedGeometryAnalyser, PedIK and PlayerPed, and
Gangs.cpp's include read only for its IL (#4331). The matching logs ahead of AddAcquaintanceEvent,
ComputeResponseLeaderEnteredCar and others went too.

**Decided.** Only rewrites that compute the same values in the same order; tests that are removed are the ones that
are always true or always false at their place and call nothing with side effects.

**Learned.** PickRiotRoadBlockCar's removed test was `C < 0` on the loop counter, never true; the model index it
reads isn't tested for an empty slot either way (unchanged here).
