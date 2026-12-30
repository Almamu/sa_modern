# 2026-12-30: the save record in any build, and pickups past PC's 620 (lim6065, #6065 part 3)

**Done.** The user's choices for #6065: what's past PC's sizes goes in the record at the save's end.
- **The record framework.**
  - `SaveExtension` (PS2X) is read and written in any build now, and its tag is kept (docs/saves.md, "The save
    record").
  - `Encode(stamp, room, dropped)` keeps whole entries by priority, as many as fit the padding, and counts the rest
    by kind for one log line.
  - With nothing to keep, nothing is written.
- **Pickups:** 2048 slots, PC's 620 first.
  - The scripts' pickups never go past PC's slots.
  - `Update` keeps PC's batches for PC's slots.
  - Extras and collected ids past 620 go in the record (`PICKUP_EXTRA`, `PICKUP_COLLECTED`).

**Measured.**
- The reference saves end their last block at 182,539, which leaves 20,209 bytes of padding.
- A new game saved by the scene hook ends at 168,561, which leaves 34,187.
- The stress save (1200 pickups made outside the scripts by a scratch hook, 1122 of them past 620): the record kept
  854 extras (34,172 bytes, 15 left) and logged the 268 it left out.

**Checked.**
- The stress save loads here, and saved again its record is the same.
- Main's build loads it: its PICKUPS block is the same after main saves it again, and the record is dropped.
- `full` gives main's bytes (build against build on the release's files; tests/saves/full.txt is with the user).
- `codec` and `codec --ps2` give main's bytes.
- The new ctest checks the record's priorities.
- **PC 1.0 under wine:** not done. The compact 1.0 exe crashed at start-up in every scratch run (a read at 0x34 in
  its first seconds), before any save was loaded: with a scratch prefix, with a copy of deps/wine-game, with and
  without the intro. That's an environment problem to solve first.

**Next.** Blips (and their pickup and entry-exit handles), car generators, entry exits, garages, stunt jumps and
zones, in the same record.
