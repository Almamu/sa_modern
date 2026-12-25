# 2026-12-24: #5854 phase 4, clang-tidy's analyzer findings in mod4a's area outside Task

**Done.** The clang-analyzer findings in Animation, Buildings, Effects, Event, EventHandler, Interiors, ModelInfo and
Peds (the Weapons ones went with the bugprone pull request; the ones the uninitialised-read pull request #5897 fixes
are left to it). Rewritten so the analyzer can follow, with no change: IplStore's binary header read field by field
(it walked consecutive pointer members as an array), the auto-start of a few locals (fxEmitter's raster keeps the
current one, a cutscene repeat's object, AddPed's weapon, an attractor heading with no effect), ModelInfo's backward
search clamped to the array, CPlayerPed's ped loop variable. Guarded where PC could crash or write out of bounds:
IPL LOD lookups with no index array, gas damage from a non-ped (now chokes as a ped's), a gun-aimed-at event whose
aggressor has been cleared, CEventHandler's bike knock-off response for any other event, a fall-force damage event
with no inflictor, removing an empty group slot, furniture lines before any known GROUP, GetTileStatus past m_tiles.
One NOLINT: Population's pick loop, which the analyzer reads past aWeights.

**Next.** The analyzer's findings in src/Game/Task, then modernize-use-nullptr/override/using.
