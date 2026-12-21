# 2026-12-21: empty functions nothing calls removed (names1, #5752)

## Done

- Removed 131 empty function definitions (130 names; CMBlur::CreateImmediateModeData's two overloads) and their
  declarations: the 42 invented-name stubs (EmptyCamFunction1-14, Empty*Function, ProcessBetaForCar,
  CPad::ProcessPCSpecificStuff ...) and 88 empty real-named ones that nothing calls (debug and PS2 leftovers such as
  CCurves::TestCurves, CMatrix::CheckIntegrity, CPathFind::RegisterMarker, CMBlur's overlays, PrintMetrics, protCheck's
  two notifiers). Comments that only described a removed function went with it; layout notes about the original's
  order that name one stay.

## How the list was made

- The candidates: every empty `.c`/`.cpp` definition in src/Game, intersected with what the Linux link drops as
  unreferenced (a build with `-ffunction-sections -fno-inline` and `--gc-sections --print-gc-sections`).
- Then a text check of every reference to the name in src/, port/, ide/, tools/ and thirdparty/gtasamf (so Windows-only
  units, the IDE projects and gtasamf count too): a function stays if anything other than its declaration or a comment
  names it (a call, a function-pointer use, a table), if any class declares a virtual of that name (vtable slots), or if
  it's a constructor or destructor.
- The linker's list also had empty functions that are called (LLVM drops calls to an empty function): those stay.

## Decided

- Kept: empty functions with callers (CBridge::Init, CPad::StopShaking, member calls like CWanted::ResetPolicePursuit):
  only nullsub-style stubs would have had their calls inlined away, and none of those is called. Virtuals, constructors
  and destructors, RenderWare's API (src/RenderWare) and the ports' shims (port/) are out of scope. The jpeg source
  manager's three callbacks are function pointers. CCranes::Save is virtual-named; CranesLoad, its unused partner, goes.
- Kept: CGame::GenerateTempPedAtStartOfNetworkGame, empty and unused, because port/linux/tools/scene-hook.patch uses it
  as context (verify.yml checks that the patch applies).
- Empty inline functions in headers weren't scanned.
