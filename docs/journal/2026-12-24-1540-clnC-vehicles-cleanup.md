# 2026-12-24: #5854 phase 3, Vehicles' FAKEMATCH forms rewritten (clnC)

**Done.** Every FAKEMATCH tag and "was FAKEMATCH" note in `src/Game/Vehicles/` (51) is gone, with the code that was
kept only for the original's bytes: two dead statements that took no code (FlyingControl's `bDebug` products,
RenderHighDetailWaterRectangle_OneLayer's `EscapeWaveLocals` block), stand-in locals and blocks (the splash
`vecSplash`, `fTemp`/`radius`, Plane's two unused vectors, the unused `bSimultaneousFire` flags), invented
brackets, a `== true` test, a written-out DotProduct, a hand-built CVector product, the bike's 16-bit counter
in a block of its own, a while loop for a for loop, CBmx's two stubs defined out of class (now in Bmx.h, as
libGTASA has them) and VehicleAnimGroupData.cpp's include read only for its IL (#4918). The long matching logs
in the comments ahead of Plane::PreRender, CTrain::ProcessControl, CHeli::ProcessControl and others went too.

**Decided.** Only rewrites that compute the same values in the same order: brackets dropped only where they
repeat C++'s own grouping, MIN/MAX left where a NaN would make the if form differ, the buoyancy constant left as
its literal (0.008 * 10 / 0.75 folds one bit off it).

**Next.** Peds, Audio, FrontEnd and the smaller folders, one pull request each.
