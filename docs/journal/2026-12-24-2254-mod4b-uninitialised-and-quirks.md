# 2026-12-24: uninitialised reads, never-true compares and the like in Core, Control, Vehicles and Audio (mod4b, #5854 phase 4)

**Done.** The last compiler warnings of mod4b's area (`-Wsometimes-uninitialized`, `-Wuninitialized`, `-Wmultichar`,
`-Wtautological-constant-out-of-range-compare`, `-Wconstant-conversion`, `-Wreturn-type`,
`-Wdelete-non-abstract-non-virtual-dtor`, `-Wdynamic-class-memaccess`) are gone from
`src/Game/{Core,Control,Vehicles,Audio}/`.

Garbage reads fixed (behaviour changes only where PC read garbage):

- `CCamera::CamControl`: `pDoor1`/`pDoor2` start NULL. For a zone like a garage with no garage (a bike on stairs,
  `CCullZones::CamStairsForPlayer`), PC skipped `FindDoorsWithGarage` and then dereferenced both uninitialised.
- `Render2dStuff`: `weaponType` starts as `WEAPONTYPE_UNARMED`; with no player ped PC read it uninitialised.
- `vorbisCloseCB` returns 0 after the close (PC fell off the end; libvorbisfile ignores the result).
- Impossible paths made explicit: `GetVolForPlayerEngineSound`'s default (every caller passes a handled sound),
  `COMMAND_START_NEW_SCRIPT`'s index (a main script label, never negative: now always the parameter, as Android),
  `SWITCH_START`/`SWITCH_CONTINUED`'s second arm an `else`, `CShopping::GetKey`'s paint-job key (shopping.dat has
  none), `RenderHighDetailWaterTriangle_OneLayer`'s `HighLight` (the highlight layer no caller draws).

PC quirks kept and written out, one issue each:

- #5901: `CTaskSimpleFight::GetHitLevel` compared a `char` with `'HL'`/`'LL'`/`'GL'`: melee.dat's long hit levels read
  as H/L/G, so the long-reach code never runs. The never-matching branches are gone, with a comment.
- #5900: `CEntryExitManager::LinkEntryExit` passed `EEFLAG_ENABLED` (0x4000) as a `uint8`: the mask is 0, written so.
- `CTimeCycle::CalcColoursForPoint`'s `!= -1` tests on `uint8` colours were always true: now plain blocks, with a
  comment (no issue: the stock timecyc has no -1 colours).

Others: `CAEDataStream` and `CAEGlobalWeaponAudioEntity` are `final` (deleted as themselves; no virtual destructor
added, so no vtable change); the replay's `CCamera` copies cast to `void *`.

**Next.** clang-tidy's findings in the area.
