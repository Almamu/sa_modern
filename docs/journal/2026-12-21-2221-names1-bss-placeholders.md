# 2026-12-21: the unused placeholder globals removed (names1, #5752 follow-up)

## Done

- The user chose (on names1's #5752 report) to remove the globals kept only for PC's .bss/.data layout. Removed, each
  with no reference in src/, port/, ide/, tools/, scm/ or thirdparty/gtasamf beyond its own definition (sa_modern has no
  asm): MainUnusedBss, MainUnusedData, DebugUnusedBss, ControllerConfigUnusedBss, PedFightUnusedBss,
  PlayerPedUnusedBss, the replay's aReplayUnusedByMode, aReplayUnusedByPlaybackCam, nReplayUnusedByStoredCam,
  nReplayUnusedByStoredClock, nReplayUnusedByPoolConversion, bReplayUnusedByLookAroundCam, nReplayUnusedBssStart,
  Camera.cpp's fUnusedCamData1-4 (and the extern-only fUnusedCamControl1-3), RealTimeShadow.cpp's four
  g/fRealTimeShadowUnused, osw.cpp's oswUnreferencedWords/Word1/Word2, genericGameStorageUnreferencedWord and
  network.cpp's networkUnreadGuid.

## Kept

- nReplayClearedByInit1-5: CReplay::Init writes them (dead stores, but written). Globals with Android's or the
  DWARF's names that nothing reads (gFaceFacingCamera ...): the original's own.
