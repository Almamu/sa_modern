# 2026-12-25: #5900, an entry exit links only to an enabled pair, with the data and script it needed

**Done** (pcq1, three repositories, landing together):
- **Code:** `CEntryExitManager::GetEntryExitIndex` takes its flag masks as 16 bits, as Android's, so `LinkEntryExit`'s
  `EEFLAG_ENABLED` is no longer cut to 0 by a byte: a link-to-pair entry exit links only to an enabled one of its name.
  `CEntity::CreateEffects`' "pair off, so switch the new door off" test is gone: it can't pass any more.
- **Load:** `CEntryExitManager::Load` takes each entry's burglary-house bit from the data just loaded, not from the
  save. An entry the save had as a burglary house and the data no longer has is switched on, as AddOne makes it, and
  the reverse is switched off with no burglary on. Every other bit, ENABLED included, is still the save's; the format
  is unchanged.
- **Data (sa_data_files#28):** VGHSM2's inside (gen_intb.ipl) loses its 4096 (BURGLARY_HOUSE), the only one of the
  20 burglary-house interiors that had it, so it's always on like the others.
- **Script (sa_scm_sources#32):** OG Loc (smoke1.sc) no longer switches LAHS1A off and on, and #31's
  `ENABLE_BURGLARY_HOUSES FALSE` after the switch on goes with it.

**Learned**:
- Only the 2dfx burglary doors (78 in gta3.img, all 0x1406 or 0x1006) link during play; every .ipl entry links at
  load, when the only disabled entries are the burglary-flagged ones. With stock data, enabled-only linking changes
  nothing at load, but VGHSM2's doors would find their inside off by day, and OG Loc's switch left LAHS1A's doors that
  streamed in during the mission unlinked. Hence the data and script halves.
- A save stores every entry exit's whole flags word by pool index, so a save made with the old data brings VGHSM2's
  4096 back: hence the Load change.
- Burglary doors carry `EEFLAG_RANDOMLY_CLOSED`: AddOne shuts some for the day on a coin toss seeded by the
  building's address (ASLR), so whether a given door opens varies run to run. PC's design.
- LAHSS1's one 2dfx door has no inside at all and never links, in PC or now.

**Checked** (x86-64 Linux port, headless, a scratch hook never committed; a new-game save made on main, VGHSM2's inside
stored 0x1000): main and the fix with the data both link every VGHSM2 (8) and LAHS1A (11) door by day and in a
burglary, and CJ walks into both houses; with the fix, the inside loads as 0x4000. The code alone with stock data
leaves the 8 VGHSM2 doors unlinked; with OG Loc's old switch emulated, the 11 LAHS1A doors stay unlinked.
`save-roundtrip.py codec` on x86-64 and i386: the same as main's; `full` (headless i386 hook): the same as main's
with stock data, and with the new data only ENTRYEXIT differs, by VGHSM2's flag byte (0x10 to 0x40) and the checksum.
