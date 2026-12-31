# Saves

sa_modern reads and writes PC 1.0's save format, `GTASAsf<n>.b`, on every build: Windows x86 and x64, Linux i386,
x86-64 and aarch64, macOS arm64 and x86_64. A save moves between PC's own exe, every sa_modern release and every
platform, and that has to stay true through any change of the code ([CONTRIBUTING](../CONTRIBUTING.md#rules), "Saves
stay PC's"; #5854, the user: "existing saves must keep working"). This page says what's in a save and how the builds
are held to it.

## The file

A save is always 0x31800 bytes (202,752; `SAVE_FILE_SIZE`): 28 blocks (`CGenericGameStorage::eBlocks`), each opened by
the tag `BLOCK`, written in pieces of `SAVE_WORK_BUFFER_SIZE` (51,200 bytes), then padding (whatever the work buffer
held) up to the last 4 bytes, the sum of all the bytes before them. `GenericSave` and `GenericLoad`
(`src/Game/SaveLoad/GenericGameStorage_overlap.cpp`) call each block's `Save` and `Load`; those are in
`src/Game/SaveLoad/savegame_overlay.cpp`. Every one writes and reads with `SaveDataToWorkBuffer(&x, sizeof(x))` and
`LoadDataFromWorkBuffer`: either a value (a count, a flag, an array of them) or a whole structure, byte for byte.

| Block | Written by | What's in it |
|---|---|---|
| 0 SIMPLE_VARIABLES | `GenericSave` | `CSimpleVariablesSaveStructure` (0x138 bytes): the version key, the mission name, the clock, the weather, the camera, the time of the save (a `SYSTEMTIME`) |
| 1 SCRIPTS | `CTheScripts::Save` | main.scm's global variables (`ScriptSpace`, in 51,200-byte pieces), `script_brain_struct`s, the building swaps and invisible entities (a code and a pool index each), `connect_lods_objects`, `anim_group_attached_to_char`, the script counts, then each running script: its index, a `CRunningScriptSerialize` (0xe0, PC's 32-bit `CRunningScript`, its pointers as PC's addresses in `ScriptSpace`) and its PC and stack as offsets |
| 2 POOLS | `CPools::Save` | the player on foot (its handle, model, ped type, `CPedSaveStructure` 0x18c with its `CWeaponSaveStructure`s, `CPlayerPedDataSaveStructure` 0x84 with `CPedClothesDesc`), then the mission objects (each one's handle, model and `CObjectSaveStructure` 0x30). No vehicle: PC's `CPools::Save` calls only the ped and object pools, and `SaveVehiclePool` (the empty mission vehicles, `CVehicleSaveStructure` 0x68 with a `CMatrixSerialize`, and `CDamageManager` 0x18 for an automobile) has no caller |
| 3 GARAGES | `CGarages::Save` | the counts and flags, the safehouses' `CStoredCar`s (0x40), each garage as a `CSaveGarage` (0x50) |
| 4 GAMELOGIC | `CGameLogic::Save` | the after-death start points (`CVector`s and headings) and the game state |
| 5 PATHS | `CPathFind::Save` | the switched road nodes (`CNodesSwitchedOnOrOff`, 0x1c) |
| 6 PICKUPS | `CPickups::Save` | every pickup as a `CPickupSerialize` (0x20), the collected list |
| 8 RESTART | `CRestart::Save` | the hospital and police restarts (`CVector`s, headings, when to use them), the overrides |
| 9 RADAR | `CRadar::Save` | every blip as an `sRadarTraceSerialize` (0x28) |
| 10 ZONES | `CTheZones::Save` | the level, the counts, the navigation and map zones (`CZone`, 0x20), the zone infos (`CZoneInfo`, 0x11: the gang territories), the zones visited and revealed |
| 11 GANGS | `CGangs::Save` | each gang's `CGangInfo` (0x10) |
| 12 CARGENERATORS | `CTheCarGenerators::Save` | the counts, each generator in use as a slot and a `CCarGenerator` (0x20), the special plates (`TSpecialPlate`) |
| 15 PLAYERINFO | `CPlayerInfo::Save` | a `CPlayerInfoSaveStructure` (0x28): money, collectables, the player's perks |
| 16 STATS | `CStats::Save` | the float and int stats, the peds killed by type, the last mission passed, the favourite stations, the missions attempted, the stat messages shown |
| 17 SETPIECES | `CSetPieces::Save` | the count and every `CSetPiece` (0x20) |
| 18 STREAMING | `CStreaming::Save` | each resource's streaming flags if it's loaded, by resource number (models, then texture dictionaries by `CTxdStore` slot, collision files, IPLs...) |
| 19 PEDTYPE | `CPedType::Save` | each ped type's acquaintances |
| 20 TAGS | `CTagManager::Save` | the count and each tag's alpha (sprayed or not) |
| 21 IPLS | `CIplStore::Save` | which IPLs are loaded |
| 22 SHOPPING | `CShopping::Save` | the price modifiers and the items bought |
| 23 GANGWARS | `CGangWars::Save` | a `CGangWarsSaveStructure` (0x58) |
| 24 STUNTJUMPS | `CStuntJumpManager::Save` | the count and every `CStuntJump` (0x44) |
| 25 ENTRYEXIT | `CEntryExitManager::Save` | the entry-exit stack, then each entry exit's index, flags and link, -1 last |
| 26 RADIO | `CAERadioTrackManager::Save` | the stations' track histories and the DJ banter's state |
| 27 USER_3DMARKERS | `C3dMarkers::SaveUser3dMarkers` | the five script markers (`user3dMarkers`, 0x1c each) |

Blocks 7 (PHONEINFO), 13 (PEDGENERATORS) and 14 (AUDIOSCRIPTOBJECT) are empty on PC: only their tags are written.

**STREAMING's numbers are PC 1.0's.** A resource's number is its place in PC's numbering, so a texture dictionary's is
its `CTxdStore` slot, and the slots are handed out in turn (the fonts, the HUD, the images' and the IDEs' dictionaries).
A slot of sa_modern's own would move every dictionary after it, and an old save's flags would land on the neighbouring
dictionary. So sa_modern's own textures take no slot: the pads' glyphs, `models/padbtns.txd`, are read into a
dictionary of their own (`CPadGlyphs::Initialise`, #5974). From #5634 to #5974 they had one, and a save made then has
those dictionaries' flags one place on: minor, as the script sets the flags it needs again.

**The 64-bit builds.** Some of PC's structures hold pointers, which are 8 bytes on x64 and arm64. The save code never
writes those structures themselves there: it writes their 32-bit form (`src/Game/Core/Arch64Serialize.h`, #4421),
with each pointer as a 32-bit value (`fakePtr`), as Android's arm64 build does: `CMatrixSerialize` for `CMatrix`,
`CWeaponSaveStructure` for `CWeapon`, `sRadarTraceSerialize` for `sRadarTrace`, `CPickupSerialize` for `CPickup`,
`CRunningScriptSerialize` for `CRunningScript` (its script pointers as PC's addresses in `ScriptSpace`). Every build,
32-bit or 64-bit, writes these, so the bytes are the same.

## The save's name

Block 0's `m_MissionName` (100 bytes at 4, PC's text a byte a character, cut to 22 characters) holds, since #5865, the
name's GXT key: the last mission passed (`CStats::LastMissionPassedName`), `MPACKID` in a mission pack or `ITBEG`, then
its terminator, then the tag `GXTKEY` and its terminator at 80 (`CGenericGameStorage::MakeSaveMissionName`). The save
list shows the key's text in the language in use, in any script (the text is UTF-8: [docs/fonts.md](fonts.md)). The
field's size and place are PC's, so the layout checks hold.

`CGenericGameStorage::SaveMissionNameText` reads either kind: the tag there and the key a text of the table, the
text (cut as PC cut it); the tag there and no such text, the key; no tag (a save of PC's or of a build before #5865),
the 24 characters PC's list read, PC's 8-bit text with its font's codes, as UTF-8. Old saves keep showing their names;
PC's exe and older builds show a new save's key (`INTRO1`), which the user accepted. Nothing else reads the field.

## The checks

- **The layouts, at compile time** (`src/Game/SaveLoad/SaveLayout.cpp`): every structure written whole, and every
  structure those hold (37 of them), has its size and each member's offset and size `static_assert`ed, 741 checks in
  all. Every build compiles them: MSVC for Windows x86 and x64, clang for Linux and macOS. A member's type, order or
  padding that moves a saved byte fails the build on that platform. The file is written by `tools/save-layout.py`
  from clang's layouts of the i386 port (`-fdump-record-layouts`), checked against MSVC's layout rules
  (`--check-ms`: the same layouts with `-mms-bitfields -malign-double`; none differs) and held to MSVC's own by the
  Windows builds. Two structures with private members (`CCarGenerator`, `CPedClothesDesc`) befriend
  `CSaveLayoutCheck` for it.
- **The values written with `sizeof`** (`SAVED_SIZE`, `GenericGameStorage.h`): each Save and Load function of
  `savegame_overlay.cpp` ends with a `SAVED_SIZE(x, n)` for each value it writes or reads as `sizeof(x)` (a count, a
  flag, a local, an array), and the loads' bounds-checked locals have theirs at their declarations. A type changed
  there (an `int` that becomes a `size_t`, a `UInt16` that becomes an `int`) fails the build.
- **The bit-fields, at run time** (`CSaveLayoutCheck::CheckBits`): no compiler can check a bit-field's place at compile
  time, so each of the 148 (in `CEntity::CFlags`, `CZoneInfo`, `sRadarTraceSerialize`...) is cleared in a structure of
  ones, and the bits that change must be the byte and bits PC's layout has. The round trip runs it first.
- **The round trip, with no game files** (`gta_sa --save-roundtrip <save> <folder>`, `SaveRoundTrip.cpp`, and
  `tools/save-roundtrip.py codec`): each reference save of `tests/saves/` is split at its tags, and each block that
  needs nothing of the game loaded is read by its own `Load` from the block's bytes alone and written again by its own
  `Save`. Every byte written must be the save's own (STREAMING excepted: with no model loaded it's written as all
  `0xff`, so only its size is held), and each block's sha256 must be main's (`tests/saves/roundtrip.txt`). It covers
  17 blocks: GARAGES, GAMELOGIC, PATHS, PICKUPS, RESTART, ZONES, GANGS, CARGENERATORS, PLAYERINFO, STATS, SETPIECES,
  STREAMING, TAGS, SHOPPING, GANGWARS, RADIO and USER_3DMARKERS. And the save's name (#5865): each reference save's (PC's 8-bit text)
  as the save list shows it, an older save's name with PC's font codes ("Peña"), and a name written now (the key, its
  terminator and the tag; with no text table loaded the list shows the key). The others need the world: SIMPLE_VARIABLES (the
  texts and the camera), SCRIPTS (main.scm), POOLS (the models), RADAR (the radar's textures, RenderWare), PEDTYPE
  (ped.dat), IPLS, STUNTJUMPS and ENTRYEXIT (the IPLs' data). Their layouts are still checked at compile time. The
  run needs no window, GPU, sound or game files, and takes under a second for each save.
- **The round trip on the game's files** (`tools/save-roundtrip.py full`, the scene hook): each reference save loaded
  by a hooked headless build as the load menu loads it, and saved again before a frame has run
  (`$GTASA_SAVE_AFTER_LOAD`: into slot 8); all 28 blocks compared with what main's hooked build wrote
  (`tests/saves/full.txt`), with the save's time zeroed (`MASKED`). A load and a save change a few blocks
  (SIMPLE_VARIABLES' times, SCRIPTS' timers, STREAMING, ENTRYEXIT), so the comparison is with main's build, not with the
  file, and the runs are repeatable: three runs of the same build write the same bytes. The expectations are written
  on a folder with the release's files: sa_data_files' data files (`tools/data-files.py --stage`: its resource packs
  in the folder's `resourcepacks/`, which `full` also links into each run's user folder while gtasamf on the ports
  reads packs from there), the scripts compiled from source (`tools/build-scm.py`) and `assets/` (the quickstart's
  "The game files"). With other files some blocks differ for that alone: without the map fixes pack's `gen_intb.ipl`,
  ENTRYEXIT does (VGHSM2's flags, #5900, #5973). So `full` first compares the folder's data files and packs with the
  release's, and its scripts with `build/scm`'s when they've been built, and warns about each one that differs. The
  packs' data files don't change what the save keys on: gta.dat stays the game's (`gtasamf_embed_data_source`, which
  the save translation asks through `CPS2Assets::IsInUse`, names no pack of ours), and the map fixes pack is refused
  while the PS2 disc's map is in use. It needs the game's files, so it isn't in CI: run it for a change to a
  Save or Load function, or to what they read.

`gates` (verify.yml) runs the codec on every platform: Linux i386, x86-64 and the i386 headless build (nix), i386 and
x86-64 from Ubuntu's packages, Windows x86 and x64, macOS arm64 and x86_64. Each compares with the same
`roundtrip.txt`, so a platform that writes a byte otherwise fails.

```sh
# with no game files (CI's)
python3 tools/save-roundtrip.py codec build/linux/gta_sa
python tools/save-roundtrip.py codec build/windows-x86/gta_sa.exe

# with the game's files: a scratch tree with the scene hook, the headless build, then main's and the branch's
git apply port/linux/tools/scene-hook.patch      # in a scratch worktree only
cmake -S port/linux -B build/hook -DGTASA_PORT_WINDOW=headless && cmake --build build/hook
python3 tools/save-roundtrip.py full build/hook/gta_sa --game <the game's folder>
```

Both run the game as the rules want it: a scratch `HOME`, XDG folders and `GTASA_USER_DIR`; `full` in bwrap with no
`/dev/input` or `/run/udev` and the game's folder read-only.

## The reference saves

`tests/saves/*.b` were made by our own builds (the i386 headless port with the scene hook, from a new game), never from
a player's save:

| Save | Made with |
|---|---|
| `grove.b` | a new game, the intro skipped, the scene hook's Grove Street at noon (a car beside CJ), saved by the save menu's code (`$GTASA_SAVE_SLOT`) |
| `grove-garage-gangs-tags-stats.b` | the same, with `$GTASA_SAVE_STATE=garage,gangs,tags,stats`: the car stored in the first safehouse's garage, gang strengths in every zone info (territories), Grove Street's tags sprayed, stats, the score and an AK-47 |
| `skyline-night-stats.b` | a new game, the skyline scene at 21:30 in another weather, no car, `stats` |

A save made by passing missions would need them played: the scene hook can start a mission (`$GTASA_START_MISSION`)
but not pass it, and a save made during one crashes the game that loads it. More saves can be added: make them with the
hook (`$GTASA_SCENE`, `$GTASA_SAVE_SLOT`, `$GTASA_SAVE_STATE`; docs/linux-port.md, the scene hook), put them in
`tests/saves/` and write both expectations from main's build (`codec --write`, `full --write`).

## The scripts' positions (#5954)

The SCRIPTS block holds each running main-section script's position (its PC, its GOSUB returns and a positive cutscene
skip) as an offset into main.scm. main.scm's code starts after its header, and the header's mission table has 4 bytes a
mission, so a main.scm with more missions than 1.0's 135 (sa_scm_sources' two-player games add 16) moves all of its code.
Saves keep 1.0's layout: `CTheScripts::FindMainScriptCodeDelta` (script.cpp) finds the loaded main.scm's code start by
following its header's six jumps, and Save and Load (savegame_overlay.cpp) shift every main-section offset (from 1.0's
code start, 0xdaa8, up to `SIZE_MAIN_SCRIPT`) by the difference. With 1.0's main.scm the difference is 0 and nothing
changes. The globals, the header and the mission area at `SIZE_MAIN_SCRIPT` don't move. The block's `MainScriptSize` and
`NumberOfMissionScripts` stay the loaded file's: no build reads them back. So a save from PC 1.0 or any build loads with
the new scripts, and a save made with them loads in builds without the shift that have their own (1.0-layout) scripts.
The original exe running the new main.scm doesn't shift, so it can't load older saves; the release's
`data/script/README.txt` says so. sa_scm_sources' `tools/check-saves.py` keeps any script change to that one kind of
growth: missions appended and code appended at the main section's end, nothing else moved.

## The script space and the running scripts (#6065)

The script space (`CTheScripts::ScriptSpace`) is the main script's part and then the mission's. PC's are 200000 and
69000 bytes. The space now takes what main.scm's header asks for, its main section's size and its largest mission's,
when that's more (`CTheScripts::ReadMainScript`, `FitScriptSpace`), and never less. With 1.0's main.scm, or any
whose main section fits PC's 200000 bytes, the main script's part is PC's. So every offset the SCRIPTS block holds
below 200000 is the main script's, as in PC, and the mission area starts where PC's does. Only a main section past
PC's size moves the mission area, and PC and the builds before #6065 can't run such a main.scm at all: its saves load
with the same main.scm. The load's bounds (an offset past the script space fails the load, #4427) are the space's
size.

1024 scripts can run at once, PC's 96 first. A save names each running main-section script by its slot in
`CTheScripts::ScriptsArray` (`ScriptIndex`), and PC's exe and the builds before #6065 fail a load whose slot is
past 95. So:

- `CTheScripts::Init` puts the slots past PC's 96 at the end of the idle list, and PC's before them in PC's order.
  The scripts take PC's slots as PC gave them, and the others only once PC's 96 are all running. A stock game never
  runs that many, since PC's would wait for a free one (#4427), so its slots, and its SCRIPTS block, are main's.
- `CTheScripts::Save` names a saved script in a slot past PC's by the first of PC's no other saved script has
  (`GetSavedScriptIndices`). A load starts each script in the slot its save names and nothing else holds a slot, so
  the slot is only where the script runs after the load.
- Only more saved scripts at once than PC's 96 (streamed scripts and brains aren't saved, and a stock game can't
  start that many) keep their own slots past PC's. That's said in the log, and such a save loads only in builds since
  #6065.

The brains (70) are saved whole and stay PC's size.

## The pools' sizes (#6062)

The ped, vehicle and object pools are bigger than PC's (140, 110 and 350): 255, 255 and 1000 by default, sa.ini's
`PoolPeds`, `PoolVehicles` and `PoolObjects` ([settings.md](settings.md#game)), chosen once at the start and never
moved. A save names their entities by handle (the slot above a byte of reuse count, `CPool::GetIndex`) in four blocks:

- POOLS: the player's and the mission objects', each made again at its slot as the game loads;
- SCRIPTS: any handle a script was given, in the globals and each running script's locals, and the invisible
  entities' slots (`SET_VISIBILITY_OF_CLOSEST_OBJECT_OF_TYPE`);
- CARGENERATORS: each generator's last car (`CCarGenerator::LatestCarID`, an `Int16`);
- RADAR: the entity of each blip on a ped, a vehicle or an object.

PC's exe and the builds before #6062 can only read slots below PC's sizes: a mission object past PC's pool fails an
older build's load (the #4427 bounds check) and PC writes past its pool, and PC reads the other handles' slots past
its pools.

So **what a save names takes PC's slots** (`CPool::NewInSavedRange`, Pool.h):

- Each of the three pools keeps PC's size as its saved range (`CPool::SetSavedSize`, the `_SAVED` sizes of Pools.h).
- What a save names by handle is made with `CPools::IsMakingSaved` set: everything the scripts make
  (`CTheScripts::Process`: the player, `CREATE_PLAYER`; the missions' peds, cars and objects) and the car generators'
  cars (`CCarGenerator::DoInternalProcessing`). It takes a slot of the saved range. Everything else (the traffic, the
  population, the map's objects made from their dummies, the projectiles) takes the slots above first (`CPool::New`),
  and only those in the range once the slots above are all taken. So the saved range is, for what a save names,
  PC's whole pool, and fuller only than PC's would be with more than PC's pool of the rest.
- An object a script makes takes nothing but a saved slot: with none free it's PC's full pool (`CObject::Create`
  frees the temporary objects among them, `TryToFreeUpTempObjects`, then fails as PC does). A car generator waits
  while the saved slots are all taken, as it waited for a full pool (a slot past 127 wouldn't fit `LatestCarID`
  either). A ped or a vehicle a script makes takes a slot above when the range is full, as peds (but the player)
  and vehicles aren't saved.
- The mission objects are the only objects saved (`CREATE_OBJECT` and `CREATE_OBJECT_NO_OFFSET` outside streamed
  scripts and brains), so every handle in POOLS is below PC's size, and loads in PC's exe and in every build.
- An invisible entity or a blip whose entity is above PC's pool (a map object a script found, a recruit, a gang
  war's ped, a projectile: the population's, never one a script made) is written as none (the invisible entity) or
  as a cleared blip, as `CRadar::ClearActualBlip` leaves it. No build makes such an entity again at its slot as a game
  loads (peds and vehicles aren't saved, and only the mission objects are), so neither showed anything after a load
  before either.
- What isn't covered: a handle of a ped or a car the scripts were given but didn't make (the player's car, a random
  ped), left in a variable when the game is saved. Peds and vehicles aren't saved, so after a load such a handle is
  stale in every build, as on PC; above PC's size, PC's exe reads its slot's flags past its pool (a byte that's
  almost never the handle's, so it's taken as gone), and builds since #6062 test the slot (`CPool::GetAt`).

Old saves load unchanged: their handles are all below PC's sizes. **Replays:** a packet holds a ped's slot in a byte
and a vehicle's slot plus one in a byte (`CPacketPedUpdate`, `CPacketVehicleUpdate`), so the pools go to 256 peds
and 255 vehicles at most and the replay needs no change; its conversion tables are sized for those (replay.h). A
`replay.rep` recorded with more than PC's pools, played by PC's exe, would read past its tables.

## The save record (#6065)

What's past PC's sizes is saved in the record at the end of the padding, the one the PS2 asset set brought (below,
"What PC's map has no equal for"). The file stays PC's: 0x31800 bytes with PC's checksum, the sum of every byte
before it, padding and record included. `GenericLoad` reads the 28 blocks and nothing after the last one, in PC 1.0 as
here.

- **One record, PS2X's.** The limits add kinds from 8 (`SaveExtension::Kind`): `PICKUP_EXTRA`, a pickup past PC's
  620 (`CPickupSerialize`), and `PICKUP_COLLECTED`, a collected pickup's id past them, then the blips', the car
  generators' and the entry exits' from 10, the garages', stunt jumps' and zones' from 15, and a mod's models and
  the ids past PC's from 20, the POOLS' and SCRIPTS' mod models from 25 (below, "Mod models and the ids past PC's"). Builds since
  #5949 with the PS2 asset set decode the whole record but ask only for their own kinds, so a PS2 save made now still
  gives them their entries. A second record would have needed a second trailer at the padding's end, where those
  builds look for `PS2X`.
- **Read and written in any build.** With nothing to keep (a stock game, nothing past PC's sizes) nothing is written,
  so the save is main's to the byte.
- **Room.** The record takes what the padding has after the last block: 20,209 bytes in the reference saves (new
  games, saved by the save menu's code), and 34,187 in a new game saved by the scene hook's `$GTASA_SAVE_SLOT`. A late
  game's running scripts take more of it: 262 bytes each (the slot, PC's 0xe0-byte structure, the PC and 8 returns).
  When the entries don't all fit, `SaveExtension::Encode` keeps whole entries by priority (`SaveExtension::Priority`):
  the PS2 set's first, then mod models' names and what's kept but not placed, then what corrects PC's slots, then
  extras that are hard to make again, then those that come back by themselves (blips, pickups), and last the money
  and weapons the game drops. The rest is left out, with one log line naming the counts by kind:
  `saves: the record at the save's end has room for N bytes; left out: 268 of kind 8`.
- **A save written again by another build** (PC's, a build before #6065) keeps PC's form and leaves the record out,
  or leaves an old one whose stamp no longer fits, which is ignored. What was past PC's sizes is gone then, as it
  never existed in those builds.

**The rules** (the user's decisions for #6065, 2026-12-30):
- **Extended data goes in this record**, in new kinds, and PC's slots stay in PC's form. The file keeps 0x31800 bytes
  and PC's checksum.
- **PC's slots go first to what the scripts and the data rely on**, the saved range: an array is filled from its
  start, as PC filled it, and the scripts' items never go past PC's size, since the scripts' globals hold their
  handles and PC reads those within its arrays.
- **A handle past PC's range is written as cleared in PC's blocks** (none, 0 or -1, as the block clears it), so PC
  1.0 never reads past its arrays; the real one is in the record.
- **Mod content is stored by name, never by id.**
- **A save naming a removed mod's model: "hide it, keep it".** The item doesn't spawn, its record entry is carried
  forward, and it's dropped only when its slot is reused. One notice after the load lists what was skipped.
- **PC's own blocks hold a stock look-alike** of the same type for a mod-only car.

**Pickups.** 2048 slots; PC's 620 (`NUMPICKUPS_SAVED`) are taken first, as PC took them, so a stock game uses PC's
slots. A pickup goes past them only when PC's are all taken, and never one the scripts make (`CPools::IsMakingSaved`):
the scripts' globals hold their ids, which PC reads within its 620. A script's pickup frees a money or timed pickup
as PC did. `CPickups::Update` processes PC's slots in PC's batches, each on the frame PC gave it, and the slots past
them in batches of their own. The PICKUPS block holds PC's 620 as before. An id in `aPickUpsCollected` past them is 0
there (PC would read past its pickups) and kept in the record.

**Blips.** 1024 traces; PC's 175 (`NUM_RADAR_TRACES_SAVED`) are taken first (`CRadar::FindFreeTrace`), and never
those past them for the scripts' blips. The RADAR block holds PC's 175. A trace past them goes in the record
(`BLIP_TRACE`, its `sRadarTraceSerialize` with the entry exit as its full pool index + 1), as does one of PC's that
names a pickup past 620 or an entry exit past 400: PC's form has that one cleared, as `ClearActualBlip` leaves it.
Only the traces still tracking after the save drops tracking (PC keeps it for coordinate and contact blips only) are
kept, since PC's load leaves the others showing nothing. Two blip handles are saved outside the RADAR block, the
frontend map's waypoint (SIMPLE_VARIABLES) and the gang war's attack blip (GANGWARS); one past PC's 175 is 0 there,
and kept in the record (`BLIP_HANDLE`). `GetActualBlipArrayIndex` takes a handle past the traces as none: PC read the
trace at whatever index the handle's 16 bits gave.

**Car generators.** 2048; PC's 500 (`NUM_CAR_GENERATORS_SAVED`) are taken first, never those past them for the
scripts' generators (their indexes are in the scripts' globals). The CARGENERATORS block holds the saved (level 0)
generators of PC's 500; one past them goes in the record (`CARGEN_EXTRA`, its `CCarGenerator`). A generator's last
car (`LatestCarID`, a vehicle handle that PC's `Process` gives to `GetAt` with no test) past PC's 110 vehicles is -1 in
PC's form; no build makes a vehicle again at its slot as a game loads.

**Entry exits.** 1024; PC's 400 (`NUM_ENTRY_EXITS_SAVED`) are the pool's first slots, which it fills in PC's order, so
the game's own `.ipl` entries keep PC's indexes. A stock game fills PC's 400 with them and the burglary houses' doors
as they stream in, and PC refused the doors past 400 (#4427); they're made now, past PC's slots. The ENTRYEXIT block
lists PC's 400, with a link past them as none (-1); an entry past them, or one of PC's linked past them, goes in the
record (`ENTRYEXIT_EXTRA`: the flags and the real link). A burglary house's door past PC's 400, and a link to one,
isn't kept: the doors are made as their houses stream in and go as they stream out, so none is at its slot as a game
loads, and a stock game's save stays PC's to the byte. Its load applies the flags to an entry the data has made, as
PC's form's are, and passes over one it hasn't (a door that hasn't streamed in yet). The stack of the doors the player
went through stops in PC's form before an entry past PC's 400, and the whole stack is then in the record
(`ENTRYEXIT_STACK`).

**Garages.** 256; the game's data fills PC's 50 (`NUM_GARAGES_SAVED`), as a stock game has exactly 50. PC's `AddOne`
had no bound, so a map's 51st `grge` line wrote past `aGarages`; one past the array is refused now. The GARAGES block
holds PC's 50 (its count is theirs), and a garage past them goes in the record (`GARAGE_EXTRA`, its `CSaveGarage`).
A load keeps the data's `NumGarages`, where PC took the save's: the save's garages past the data's are passed over,
and the data's past the save's keep the data's state. A garage from the record goes to the data's garage of its name
(its own slot's, when the name is the same there). `CGarages::Update` tidies the garages in turn over PC's 50 (or the
data's count past them), so a stock game's garages are tidied as often as before.

**Stunt jumps.** 1024. The STUNTJUMPS block holds the first 256 (`NUM_STUNT_JUMPS_SAVED`) in the pool's order, with
their count, and a jump past them goes in the record (`STUNTJUMP_EXTRA`, its `CStuntJump`), made again after PC's at
a load, in their order. They go by their order, not their slots: the pool's `Empty` (a load's restart) leaves its
search place where it was, so a loaded game's jumps can start past slot 255.

**Zones.** 1024 navigation zones and zone infos, 128 map zones; the game's data fills PC's 380, 380 and 39 (a stock
game has 379, 378 and 7). The ZONES block holds PC's sizes. The data's zones past them aren't saved: `Load` keeps them
as the data has them through PC's `Init` (which a load starts with) and adds them after the save's. The infos past
them hold what a game changes (the gangs' strengths, the radar's colours), so they're saved in the record by the
name of a zone they're for (`ZONE_INFO_EXTRA`: the zone's `InfoLabel` and the `CZoneInfo`), and go to that zone's
info at a load, whatever its index then. When the record is short of room they come after the garages and the jumps,
which a load can't make again (the jumps are only in the save once the game has started), where an info left out
falls back on the data's. A zone of PC's 380 whose info is past PC's 380 has info 0 in PC's form, and
its own in the record (`ZONE_INFO_INDEX`). A gang war over a zone or zone info past PC's 380 is none in PC's form (no
war, no zone: PC's exe would read past its zones, and a war with no zone reads through a null one), and kept in the
record (`ZONE_GANGWAR`: the war's two states, the zone info and the zone).

## Mod models and the ids past PC's (#6065)

**The ids.** A resource's id keeps PC's place: the models 0-19999, the texture dictionaries from 20000, the collision
files, IPLs, path regions, animation files, car recordings and streamed scripts after them, to PC's 26316
(`NUM_RESOURCE_IDS`, Streaming.h). So the STREAMING block's 26316 bytes and the IPLS block's 256 are PC's, by position,
for everything PC has. What's past them is numbered after the stock ranges:

- **Models** at the ids their `.ide` lines give, past the stock ranges: 26316 to 32767 (`MODEL_ID_EXTRA_START` to
  `NUM_MODEL_INFOS`, ModelInfo.h), the last an int16 holds, as `CEntity`'s model and every saved model id are int16s. The
  ids between (20000-26315) are the other kinds' and never a model's (`CModelInfo::IsModelIndexValid`); an `.ide` line
  there is left out, as one past the table was. Vehicles take ids there too (PC's 400-611 bound, #6102's, is gone),
  and so do peds: #6064's bound below 800 is gone, as `CDarkel`'s kills by model (`RegisteredKills`, not saved) count
  every model id now. A mod's ped line that names a ped type, an animation group or voices the game hasn't takes a
  stock look-alike's (`CFileLoader::FindPedLookAlike`: PC's ped with the most of the line's others the same); PC's own
  peds keep PC's values.
- **Texture dictionaries, collision files, IPLs and animation files** past PC's 5000, 255, 256 and 180 (their stores
  hold 20000, 2048, 2048 and 512 now) take ranges of their own from 32768 (`RESOURCE_ID_EXTRA`), each as long as its
  store grew. `CStreaming::GetResourceId`, `GetResourceType` and `GetResourceSlot` go between a kind's slot and its id.
  The path regions (the map's 64), the car recordings and the streamed scripts keep PC's counts. When a store is full,
  what the data names past it is left out with a log line, so no save names it: an archive's entry gets no id, and
  an `.ide` line whose texture dictionary has no slot is left out (`CFileLoader::IsModelTxdLoadable`). The data
  leaves the texture dictionaries' last 64 slots (`TXDSTORE_GAME_SLOTS`) to the ones the game adds later (the menus',
  the scripts', the player's skin). PC wrote through a full pool's null slot; with sa_modern's compiler that was a
  hang loading.
- To hold them, `CStreamingInfo`'s links are int32s (they were int16s), `CColModel::m_level` (a model's collision
  slot) a uint16 (a uint8, the bits after it moved into PC's padding byte, so the structure keeps its size), and an
  entity's IPL slot has its high byte in `CEntity`'s padding byte at 0x37 (`m_iplIndexHigh`). None of these is saved. A
  car generator's `m_level`, its IPL slot, is a byte of the saved `CCarGenerator`: a generator of an IPL past 254 has
  255 there and its slot in `CTheCarGenerators::ms_anIplSlot`; generators of streamed IPLs aren't saved anyway (only
  level 0).

**Saved by name.** Anything past PC's numbering goes in the record by its name, never its id:

- `STREAMING_NAMED` (22): a loaded resource past PC's ids with flags to keep: its flags and its image entry's name
  (`limo12.DFF`); a load finds it by name (`CStreaming::FindExtraResource`) and passes over a name it hasn't.
- `IPL_NAMED` (23): a loaded and ignored IPL slot past PC's 256, by its name.
- `MODEL_NAME` (20): the name of a block's slot's model that PC's form can't hold (`CSaveModContent::IsModModel`: a
  model past the stock ranges, a vehicle outside PC's 400-611, or a model at an id PC 1.0 has none at, by
  data\pc-map.txt, such as a mod's ped or object in a free id; with the PS2 asset set its own translation names
  models instead). The car generators (CARGENERATORS, by generator), the safehouses' stored cars (GARAGES, by their
  place in `aCarsInSafeHouse`), the pickups (PICKUPS, by pickup), the mission objects (POOLS, by pool slot +
  `SAVE_MOD_SLOT_OBJECT`) and the scripts' data (SCRIPTS: a ped's or an object's brain by its index, a building swap's
  new and old models at `SAVE_MOD_SLOT_SWAP` + 2 * index and + 1, an attached animation group's ped at
  `SAVE_MOD_SLOT_ANIM_GROUP` + index, a vehicle model the scripts block at `SAVE_MOD_SLOT_BLOCKED` + index) use it. **PC's form holds a stock look-alike** for a car (`CVehicleModelInfo::GetStockLookAlike`: PC's vehicle of the
  same type, car, bike, boat, plane or heli, of the same list, normal, poorfamily..., whose handling's mass and top
  speed are nearest), so PC 1.0 and older builds load the slot as a car they have. A pickup has no look-alike: it's
  none in PC's form and whole in the record (`PICKUP_MODEL`, 21, its `CPickupSerialize`). A load gives the slot its
  named model back when that's loaded, at whatever id it has now.
- **The POOLS and SCRIPTS blocks** (#6065), where PC's form is safest without the model:
  - a mission object of a mod's model is none in PC's form and whole in the record (`OBJECT_MODEL`, 25: its pool
    handle and `CObjectSaveStructure`);
  - a ped's or an object's brain (`PED_STREAMED`, `OBJECT_STREAMED`) has -1 as its model in PC's form, which matches
    no entity, so the slot stays taken as it is in the game;
  - a building swap to or from a mod's model is none in PC's form, which leaves the building as the map has it, and
    whole in the record (`SWAP_MODEL`, 26: type, index, new, old). PC 1.0 would give the building a model it hasn't
    (main's save crashed it at 0x534131);
  - an animation group attached to a mod's ped is none in PC's form and whole in the record (`ANIMGROUP_MODEL`, 27);
  - a vehicle model the scripts block is -1 in PC's form (blocking its look-alike would block a stock car).
  The player's ped (POOLS) is always PC's model 0, and PC saves no vehicles in POOLS.

**Colours** (#6065, car packs: docs/car-packs.md). carcols.dat can give 256 colours, PC's 128. A car generator's or a
stored car's colour past them is written in PC's form as the nearest of PC's 128, and the real ones go in the record
(`COLOURS`, 24: the slot's colour bytes). A load takes the record's when carcols.dat has them. When it hasn't (the
pack's colours taken out) the item isn't hidden: only a missing model hides one. It spawns in PC's form's colours,
the nearest stock ones, every later save writes the real ones again (so putting the pack back brings them back), and
the replacement is in the missing list ("colour 141 replaced", with its block and slot).

**A removed mod: "hide it, keep it"** (`CSaveModContent`, SaveModContent.h). When the name isn't loaded (the mod was
taken out), the item is kept but hidden: the generator makes nothing, the stored car isn't restored, the pickup isn't
shown or collected, not even as the look-alike. Each later save writes its name again, so putting the mod back brings
it back. It's dropped only once its slot holds something else: another generator in its slot, a car stored in its
garage place once the others are taken, a new pickup in its slot. The POOLS and SCRIPTS blocks' items work the same:
a hidden mission object isn't made, a hidden brain keeps -1 (and its slot), a hidden swap isn't applied and a hidden
group isn't attached, and what has no place in the game while it's hidden (the object, the swap, the group) is kept
by `CSaveModContent::HideData` for the next save. They're dropped once the object's pool slot, the swap's or the
group's slot, or the blocked vehicle's slot holds something else. After a load that hid anything, the list of what it hid (each name, block and
slot) goes to gtasamf's Mods window (F10), its "Missing from this save" tab (`CSaveModContent::ReportMissing`:
`gtasamf_embed_missing_begin` at the load's start and `gtasamf_embed_missing_report(kind, name, where)` for each item,
gtasamf 0.7, which logs each as `SAVE_MISSING` with the pack that last had the name), and one short help message points
there (`FES_MMS`, "Some mod content in this
save is missing. See the Mods window (F10) for details.", in the five languages of sa_data_files' texts).

## The PS2 asset set (#5949)

With the player's own PS2 files, in the game's folder or as a resource pack ([ps2-files.md](ps2-files.md)), the map's
model ids, IPL slots and the text IPLs' buildings and dummies are the PS2's, which aren't PC's numbers. The translation
is on when the PS2 asset set is in use (`CPS2Assets::IsInUse`): copied over, by the game's own `gta3.img`; as a pack,
when the map's data files in effect are the accepted pack's, alone or merged with a pack above it
(`gtasamf_embed_data_source`), so a pack above it that replaces the whole map turns it off. The running game's models
are read from the IDEs in effect, through gtasamf, whichever pack they come from. The save stays PC's form on disk:
`src/Game/SaveLoad/SaveTranslation.cpp` turns each value into PC's as it's written and back as it's read. Its tables are
in `SaveTranslationCore.{h,cpp}`:

- **Models** by name: PC's from `assets/data/pc-map.txt` (shipped as `data/pc-map.txt`), the running game's from its
  own IDEs. A number neither set names stays as it is.
- **IPL slots** by name.
- **Buildings and dummies** of the text IPLs by their model and position, PC's from pc-map.txt at the pool indices PC's
  LoadLevel gives them. Checked against PC's own pools: all 9,268 match.
- **Streaming resources:** models and IPLs as above; nodes, car recordings and the script's as they are. Texture
  dictionaries, collision files and animation blocks have no equal.

What's translated: POOLS' mission objects, PICKUPS' models, SCRIPTS' object brains, building swaps and invisible
entities, STREAMING, IPLS. The other blocks hold nothing of the map that differs between the sets:
- the entry exits, garages, text-IPL car generators, tags and zones are the same in both, in the same order;
- the vehicles', peds' and weapons' ids are the same.

**What PC's map has no equal for** is left out of PC's form and noted in the output. It's kept in a record at the end
of the padding, right before the checksum. The record is entries (block, kind, a 16-bit size, the slot, the data), then
their size, a stamp and the tag `PS2X`. The stamp is the CRC-32 of the save's SIMPLE_VARIABLES structure, which holds
the time of the save: a save written again by any other build leaves a record that no longer fits, and it's ignored.
PC's exe, main's build and a game with PC's files don't read past the last block.

**Checked:**
- `codec --ps2`, in CI on every platform: PC's form turned into the PS2's and back gives main's bytes.
- `full` on a game folder with the PS2's files: every reference save loads, and its blocks are main's but STREAMING
  (what's loaded follows the files).
- A save made that way loads with PC's files and in main's build: saved again, its blocks are what a PC save gives
  through the same two cycles, but STREAMING.
- Loaded again with the PS2's files, its record comes back whole, and STREAMING is the first save's.

## Changing the format on purpose

A failing check is a broken save: put the structure or the code back. The format changes only with a decision to
leave PC's (none so far): then the structure changes, `tools/save-layout.py --build <an i386 build> --check-ms` writes
`SaveLayout.cpp` again, the `SAVED_SIZE`s change with it, both expectations are written again from the new build, and
the pull request says why old saves still load (a version check, a conversion) and how older builds treat new saves.
