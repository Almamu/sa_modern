# 2026-12-31: garages, stunt jumps and zones past PC's sizes, in the save record (lim6065b, #6065)

**Done.** The last three of #6065's saved arrays, in the save record (docs/saves.md, "The save record"), with kinds
15 to 19. The blips', car generators' and entry exits' pull request takes 10 to 14.
- **Garages:** 256 (PC's 50 are `NUM_GARAGES_SAVED`).
  - `CGarages::AddOne` had no bound, so a map's 51st `grge` line wrote past `aGarages`. It's refused now (wiki
    Fixes).
  - The record holds the garages past 50 (`GARAGE_EXTRA`), and a load puts each at the data's garage of its name.
  - A load keeps the data's `NumGarages`, where PC took the save's. With no garages from the data (the codec round
    trip) it takes the save's.
  - The tidy cycle stays PC's 50 for a stock game.
- **Stunt jumps:** 1024. The first 256 in pool order are in PC's form, the rest in the record (`STUNTJUMP_EXTRA`).
  The order matters, not the slots: `Empty` leaves the pool's search place, so a loaded game's jumps can start past
  slot 255. The first try went by slot, and a reload saved them all in the record.
- **Zones:** 1024 zones, 1024 infos and 128 map zones (PC's 380, 380 and 39).
  - `CTheZones::CreateZone` had no bound either (wiki Fixes).
  - Zones past PC's sizes are data, so a load keeps the data's through `Init`.
  - Infos past 380 are kept by their zone's name (`ZONE_INFO_EXTRA`). They come last when room runs short, since a
    load falls back on the data's info.
  - A zone of PC's 380 whose info is past 380 gets `ZONE_INFO_INDEX`. A gang war past 380 is none in PC's form and
    kept (`ZONE_GANGWAR`).

**Measured.** The stress save used a scratch map `.ipl` with 100 garages, 400 stunt jumps and 600 zones, with gang
strengths set in every zone info.
- In use: 150 garages, 470 jumps, 979 zones and 978 infos.
- The record had room for 21,473 bytes. It kept 100 garages, 166 jumps and 1 info, and logged the 48 jumps and 597
  infos it left out.
- Main on the same data crashes in its first script frame (SIGSEGV in `LoadCollisionModelVer3`): the garages and
  zones written past their arrays.

**Checked.**
- Loaded and saved again, the record is the same 267 entries, byte for byte.
- Main's build loads the save on the game's own data. Saved again, its 28 blocks are the branch's re-save's.
- PC 1.0 under wine loads it and plays (drive `G:\`, a copy of deps/wine-game, deps/game read-only).
- `codec` and `codec --ps2` give main's bytes. `full` gives main's hooked build's 84 block hashes (build against
  build).
- Stock frames at Grove Street and downtown Los Santos are within main's run-to-run noise.
- Linux x86-64 with warnings as errors, i386, clang-tidy, `format.py --check`, `check-system-calls.py`. ctest:
  `crash_notice` fails as on main (no `mv` in its sandbox).

**Next.** Dynamic ids (COL slots past 255) and car packs.
