# 2026-12-31: cast4, streaming.cpp's casts; #6074's folder pass is done

**Done.** The last item of #6074's folder pass: the 16 C-style pointer casts left in
src/Game/Renderer/streaming.cpp, which cast3 (#6209) skipped while #6065's streaming work was changing the file.

- **Typed helpers:** `CPtrNode::GetEntity` for the six sector-list walks (`ProcessEntitiesInSectorList` twice,
  `InstanceLoadedModelsInSectorList`, `DeleteRwObjectsInSectorList`, `DeleteRwObjectsBehindCameraInSectorList`,
  `DeleteRwObjectsNotInFrustumInSectorList`); `AsVehicleModelInfo` in `PossiblyStreamCarOutAfterCreation`, whose
  only caller passes a vehicle's own model index.
- **Named casts:**
  - `reinterpret_cast` for the streaming buffer read as bytes (`char *` to `RwUInt8 *` for the RW memory streams,
    `uint8 *` for `CColStore::LoadCol` and `CIplStore::LoadIpl`) and for the image directory's entry count and
    entries read as `char *` in `LargestEntryInImage`;
  - `static_cast` for `CMemoryMgr::MallocAlign`'s `void *`, the player section's `CClumpModelInfo *` and
    `AddToLoadedVehiclesList`'s `CVehicleModelInfo *`: the large-file path calls it with no type test, so a
    checked helper would assert on PC's own assumption in a debug build.

What stays on purpose, as agreed in #6074: Control's script-variable access, SaveLoad's serialisers, the RenderWare
plugin offsets in Pipes and RwStuff, the one script read in win, and the 36 `const_cast`s where a `const` the
original declared meets a call that takes the pointer non-const (`CTask::MakeAbortable(const CEvent *)`'s events,
RenderWare's skin getters).

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy, check-system-calls, ctest, `save-roundtrip.py codec`, `codec --ps2` and `full` against main's, and a
headless pixel compare against main on streaming-heavy runs (fly-overs and straight drives through Los Santos, San
Fierro and Las Venturas), through the no-audio wrapper.
