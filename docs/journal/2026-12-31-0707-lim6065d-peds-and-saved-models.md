# 2026-12-31: mod peds past 800, and a mod's models in POOLS and SCRIPTS by name (lim6065d, #6065)

**Done.** The first two gaps #6196's and #6200's agents listed.
- **Peds at any model id.** #6064 kept ped lines below 800 for `CDarkel::RegisteredKills`, the kills by model. The
  table now has every model id (32768 x 2 int16s, 128 KB; it isn't saved), so a mod's peds, and vehicles past the
  stock ranges, are counted. `FindTotalPedsKilledByPlayer` sums PC's first 400 ids as before, plus a count of a
  mod's peds past them (`ms_anKillsOfPedsPastPc`). `ResetModelsKilledByPlayer`'s loop counter was an Int16, which
  never reaches 32768: it's an int32.
- **A mod's ped's data.** A ped line naming a ped type, an animation group or voices the game hasn't takes a stock
  look-alike's (`CFileLoader::FindPedLookAlike`: among PC's peds below the special characters, the one with the most
  of the line's other values the same). Only for peds PC 1.0 hasn't (past 299, or at an id data\pc-map.txt has no
  model at): the first run showed PC's own BMYMIB and the ten special characters have voices -1 in peds.ide, which
  PC keeps.
- **Saves by name** (`CSaveModContent`, docs/saves.md). `IsModModel` also takes a model at an id PC 1.0 has none at
  (`CSaveTranslation::IsPcModel`, pc-map.txt; not with the PS2 asset set), so a mod's object or ped in a free id below
  20000 is named too. New record kinds 25-27:
  - POOLS: a mission object of a mod's model is none in PC's form, whole in the record (`OBJECT_MODEL`).
  - SCRIPTS: a ped's or an object's brain has -1 in PC's form (it matches nothing and keeps its slot); a building swap
    to or from a mod's model is none in PC's form, whole in the record (`SWAP_MODEL`); an animation group attached to
    a mod's ped likewise (`ANIMGROUP_MODEL`); a vehicle model the scripts block is -1 in PC's form.
  - "Hide it, keep it": a hidden object isn't made, a hidden swap isn't applied, a hidden group isn't attached, and
    `CSaveModContent::HideData` keeps their entries for the next save; a hidden brain keeps -1. Each is dropped once
    its slot holds something else. The missing list names where each was ("script brain", "building swap",
    "animation group", "vehicle the scripts block", "mission object").

**Learned.**
- PC saves no vehicles in POOLS (`CPools::Save` is the peds and the objects), so a mission vehicle needs nothing.
- Main's save with a mission object and a building swap of a mod's models crashes PC 1.0 when loaded (a page fault
  at 0x534131): PC's form held the ids, past PC's model table.
- The player's ped (POOLS' only ped) is always model 0.

**Measured.** A scratch mod (never committed, never in deps/game): peds limped (26400: a ped type, group and voices
the game hasn't), limped2 (26401) and limped3 (900); objects limobj, limobj2 and limobj3 past the stock ranges; the car
limcar (28400). A scratch save state of the scene hook made a mission object of limobj, brains for limobj2 and limped,
a swap of a Grove Street building to limobj3, a group attached to limped, limcar blocked, and spawned and counted a
kill of limped.
- Main: the three ped lines left out ("outside 0-799").
- This build: limped takes male01's type, group and voices; the kill counts (total 0 -> 1, limped's 1). The save has
  the six names and three whole entries; loaded without the mod, all six are hidden and in gtasamf's SAVE_MISSING;
  saved again, all are carried forward; loaded with the mod, all come back.
- PC 1.0 under wine: main's save crashes it; this build's saves (with the mod, and carried forward) load and play.

**Checked.** See the pull request: codec, codec --ps2, full, stock frames, builds and checks.
