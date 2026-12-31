# 2026-12-31: gtasamf 0.7: data files, the PS2 asset set as a pack, the save's missing list (gtasamf07)

**Done**
- `thirdparty/gtasamf` is at 54c7232: spec 009 (gtasamf#22, data files in resource packs) and gtasamf#23
  ("Missing from this save").
- **Data files.** gtasamf serves them through the existing `gtasamf_embed_open_path` calls:
  - `CFileMgr::OpenFile` and `RwStreamOpen` now pass the name without the spaces that gta.dat's lines end with
    (LoadLine turns the CR LF into spaces), so `DATA\MAPS\LA\LAn.IDE ` matches the pack's `LAn.IDE`.
  - `CFileMgr::LoadFile` (the train tracks) asks gtasamf too.
  - The answer can be a file outside the game's folder: a pack, or gtasamf's merge cache in the user folder.
    Windows' `fopen` takes it because the manifest's code page is UTF-8, and the ports' `fopen` because the path is
    absolute.
- **`check_entry`** (`CGtasamfResources`, then `CPS2Assets::CheckEntry`). A pack with any of the PS2 disc's map (its
  `gta3.img`, its `gta_int.img`, or a map file where PC's differs) must have all of it, checked with the same SHA-1s
  and image signatures as the copied set. Otherwise it's refused with the copied set's message, worded for a pack.
  Every other pack is accepted.
  - The checks open files with the new `CFileMgr::OpenFileAsIs` (no pack, no `PS2:` name) and size them with
    `GetTotalSizeAsIs`. They run inside gtasamf's start, before `RwEngineInit`, and `GetTotalSize`'s
    `RwOsGetFileInterface` was null there: the first run crashed.
- **The PS2 asset set as a pack** (`CPS2Assets::DecidePack`). With the game's own `gta3.img` PC's, the set is in use
  when the pack `check_entry` accepted is among `gtasamf_embed_entries` and the map's data files in effect are that
  pack's, alone or merged (`gtasamf_embed_data_source`). gta.dat's source is logged.
  - In that case nothing is renamed to `PS2:` names.
  - `CFileMgr::OpenFile` takes the game's `ps2\` copy of a map file that the pack alone serves: the two
    sa_data_files fixes.
  - The copied-over layout is unchanged.
- **Streamed IPLs.** The disc has 65 streamed IPLs that PC's archives don't (`lan_stream3.ipl`...). `slot_for_name`
  now gives a `<name>_stream<n>.ipl` an IplStore slot, as LoadCdDirectory does for an archive's.
- **Save translation.** `CSaveTranslation::Active` keys on `CPS2Assets::IsInUse`, which now covers the pack, so a
  pack above the PS2 pack, or a merge, is decided by the data files in effect.
- **`load_ide`** is dropped. Its slot stays in `gtasamf_embed_resources` and is left null.
- **The missing list.** `CSaveModContent::BeginLoad` calls `gtasamf_embed_missing_begin`, and `ReportMissing` calls
  `gtasamf_embed_missing_report(kind, name, where)`. sa_modern's own log line for these is gone, because gtasamf logs
  `SAVE_MISSING`. FES_MMS stays.
- docs/ps2-files.md covers both layouts. docs/saves.md and docs/linux-port.md are updated too.

**Found: gtasamf doesn't add a pack's streamed IPLs.** With the PS2 disc as a pack, the game crashed in `LoadScene`
(LAn.IPL): LOD 4009 (`LODlsfargo1_LAn`) takes its collision from its one child, `wellsfargo1_LAn`, which is in
`lan_stream3.ipl`. That file is only in the disc's archive.
- gtasamf's `CStreamingOverrides::DirectoriesDone` adds only `ASSET_NAMED` files, and streamed IPLs are `ASSET_DATA`,
  so `slot_for_name` is never asked about them.
- I tested a one-line change in gtasamf: the same test `DirectoryLoaded` uses,
  `(m_Kind != ASSET_NAMED && !IsStartOnly(key))`. With it, the 65 streamed IPLs are added
  (`PACK_ARCHIVES overridden=18573 added=92`) and the PS2 map loads.
- This is for gtasamf to land. Until it does, a PS2 pack crashes at start, as it already does on main.

**Checked** (headless sway with Vulkan, or the headless build; scratch HOME, XDG and GTASA_USER_DIR; no input, no
audio):
- **Stock game, Grove Street, main against the branch:** 118 and 979 pixels differ, against 1,329 between two runs of
  main.
- **Save round trips:** `codec` 51 blocks, `codec --ps2` 51 blocks and `full` 84 blocks of 3 saves, all main's.
- **A pack's `timecyc.dat`** (red sky): `DATA_FILE from=entry`, and the sky is red.
- **Two packs' `handling.cfg`** (the Infernus' mass in one, the Admiral's in the other): `DATA_FILE from=merge
  ids="handA,handB"`. The cache's file has both lines, and the game opened it (`PACK_SERVED kind=merged`).
- **The PS2 disc as a pack** (`resourcepacks/PS2 (your disc)/`, with the disc's `GTA.DAT`), with the gtasamf change
  above:
  - `check_entry` accepts it and the set is in use from the pack, with gta.dat from the pack;
  - 1,417 models take PC's draw distance;
  - the frame differs from main's copied-over layout by 94 pixels.
  - Main crashes at start with the same pack.
- **The copied-over layout** (a symlink farm): 1,210 pixels from main's, within noise.
- **A broken PS2 pack** (PC's `LAn.IDE`): refused with `PACK_REFUSED reason="models\gta3.img is the PS2 disc's, but
  these aren't: DATA\MAPS\LA\LAn.IDE. ..."`. The game starts with PC's map (934 pixels from main's).
- **#6200's save with limcar2** in a garage and a car generator, loaded without the car pack: four `SAVE_MISSING`
  lines (two vehicles, two colours) and the FES_MMS message.
- **Builds and checks:** x86-64 with warnings as errors, i386, the hooked headless i386 and GPU x86-64 builds,
  clang-tidy on the changed units, `format --check`, `check-system-calls`, and `wincheck.sh` on the changed units
  (only SaveModContent.cpp's pre-existing `RwBool` without the precompiled header).
  - ctest: every test but `crash_notice`, which fails on main too in this sandbox (its fake `xdg-open` finds no `mv`).

**Next**
- gtasamf adds a pack's streamed IPLs (above); then its quickstart D6 with sa_modern, recorded in its
  docs/verification/data-files.md.
