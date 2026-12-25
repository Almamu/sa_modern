# 2026-12-24: -Wwritable-strings in Core, Control and Vehicles (mod4b, #5854 phase 4)

**Done.** The `char *` parameters and tables of mod4b's area that take string literals are `const char *`:
`CGarages::TriggerMessage`, `CFileMgr::Write` (also what MemoryHeap.cpp's `Write(fd, "#", 1)` needs),
`CTheScripts::CheckStreamedScriptVersion`, `CTrain::ReadAndInterpretTrackFile`, `CPCKeyboard::GetKeyDown` and
`GetKeyJustDown`'s usage, `CProfile::ms_pProfileString`, `CPickup::FindStringForTextIndex`'s result and
`GetLevelSplashScreen`'s table. No call writes through any of them.

**Left for their owners** (the literal goes to a callee outside the area): `g_fxMan.CreateFxSystem`,
`g_ikChainMan.LookAt`, `CObjectData::Initialise`, the chat task's name, and `sFilename` (FrontEnd/hud.h) for
Init_overlay's weapon/HUD texture table.
