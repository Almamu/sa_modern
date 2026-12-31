# 2026-12-31: Windows dumps: held objects deleted under homies, the reference pool full of stale building references (#6202)

**Done.** Three Windows Error Reporting dumps (x64, Intel Iris Xe) from a player who also saw homies holding a pole or
a fence in place of their bottle or cigarette, read on Linux (the Python `minidump` package, `obj2yaml`, and
`llvm-symbolizer` / `llvm-pdbutil` with the release's PDB).
- **11044 and 18592**: the v0.4.0 x64 release (timestamp 6b3118a6, size 0x11c8000, PDB GUID
  a967d9a5-2888-4210-9520-517a19e426cb, `revision=6d80a7309a51` in its data), Direct3D 9 (its D3D9 pipelines in the
  data; d3d9, dxgi, opengl32 and vulkan-1 are loaded by the renderer dialog's probes, d3d11 and d3d12 aren't).
  11044 crashed in `CTaskSimpleHoldEntity::ProcessPed` (TaskSecondary.cpp:489, the held object's `SetIsStatic`
  through its vtable), 18592 jumped to 0xa6465747261 ("arted\n") from `CPed::DropEntityThatThisPedIsHolding`
  (`DeleteRwObject`) under `CTaskComplexPartner::ControlSubTask`; both on the main thread from `CWorld::Process`.
  In both the held entity's vtable was `CPlaceable`'s: the object had been deleted, and its hold task still pointed
  at it. Neither is in a renderer.
- **Why the pointer wasn't cleared.** `CReferences::aRefs` (3000, in the dumped .data) was full in both: `pEmptyList`
  null, so `RegisterReference` had silently registered nothing for the hold task. At least 1300 and 1750 of the 3000
  were stale (the same address in several entities' lists), all on buildings, which `PruneAllReferencesInWorld`
  (peds, vehicles, objects, every 64 frames) and `RegisterReference`'s own fallback never visit:
  - 292 and 633 pointed into `CPlantMgr::m_ColEntCacheTab`: `CPlantColEntEntry::AddEntry` fails for a building with
    no collision loaded (or no triangles) and leaves its reference registered on the unused list's head, which the
    next add takes for another building. #5824's 120 entries and Grass Distance's range reach further than the
    loaded collision, so more of them fail;
  - 825 and 969 were `&ped->m_pEntityStandingOn` (one residue modulo the ped slot's 2504 bytes, the member's offset):
    `CPed::ProcessEntityCollision` registers the new ground without cleaning up the old one's.
  Android has the same code for both: PC's own bugs. The wrong prop fits: the deleted object's pool slot went to the
  next object (a lamp or fence knocked loose), which the homie then held.
- **7764**: a local build (C:\github\sa_modern\build\windows-x64\gta_sa.pdb, GUID 7ed93179-340d-4e8f-9ef9-44750214862f,
  timestamp 6b1acfb0, size 0xb3f000, no version string), not any release, so no PDB. OpenGL (its GLSL and OpenGL
  pipelines in the data), a read of 0x35888 in Intel's OpenGL driver (igxelpicd64.dll+0x2bc3a2) on a thread the game
  started (gta_sa+0x46a9cb, +0x481eb7, +0x481ee4 under it); only that thread is in the dump. Not explained.
- **Fixed** (main has all of it, and #6062's bigger pools made it worse: 255 peds on 3000 references):
  `AddEntry` cleans up its reference when it fails; the ped cleans up its old ground's reference
  (`TakeEntityStandingOn`); `RegisterReference` prunes every building as a last resort; and `CReferences::Init`
  scales the references with the ped pool (`CPools::ScaleWithPeds`, 5472 for 255 peds; 3000 for PC's 140).

**How it was checked.** The i386 headless Linux port with a scratch hook (never committed) that teleports CJ around
twelve places in Los Santos every 300 frames with `LoadScene`, and logs the free references and the references on
buildings (and how many are stale) every 100 frames, from a new game, 10,000 frames each: stale building references mean 53.2 and up to 141 before
(8 of 100 samples at 0), mean 9.4 and up to 32 after (36 of 100 at 0); no failed REGREF in either (the teleports
stream buildings out, which frees theirs, so the run never filled the list as the player's long session did). The
last-resort building prune wasn't reached in the run. The crash itself wasn't reproduced.
`wincheck.sh` (x86-64 and i686) on the three units; gates' MSVC builds are the final check.

**Next.** 7764 needs its PDB (or its commit) to say more. Some stale building references are left after the fix
(other REGREF sites); the last-resort prune frees those when the list runs out.
