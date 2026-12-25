# 2026-12-25: #5854 phase 4, -Wwritable-strings in mod4a's area

**Done.** The `char *`s that take string literals in mod4a's area are `const char *`: IKChainManager_c's LookAt /
PointArm / AddIKChain ids and IKChain_c::Init's, the IK tasks' constructors and Update*Info, the partner tasks'
constructors, Fx_c / FxManager_c's blueprint names and file names (CreateFxSystem, FindFxSystemBP, LoadFxProject,
LoadFxSystemBP, FxSystemBP_c::Load), RwObjectNameIdAssocation::pName and the upgrade prefixes, and the name tables
(CWeaponInfo::ms_aWeaponNames, aPedTypeNames, the decision makers' file names, the bullet piece names, the cutscene
vehicles' names). The pointers keep their size, so no layout changes; none of these is saved.

**Left to their owners** (callees outside the area): `CFileMgr::Write` (MemoryHeap.cpp's "#") and
`CRadar::SetEntityBlip` (ProjectileInfo.cpp's "CODEPRJ").
