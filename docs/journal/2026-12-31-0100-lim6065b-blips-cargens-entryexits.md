# 2026-12-31: blips, car generators and entry exits past PC's sizes, in the save record (lim6065b, #6065)

**Done.** The next three of #6065's saved arrays, in #6178's record (docs/saves.md, "The save record"), with the
user's rules for it written down there.
- **Blips:** 1024 traces, PC's 175 first (`CRadar::FindFreeTrace`), never past them for the scripts.
  - A trace past 175 goes in the record (`BLIP_TRACE`), and so does one of PC's 175 that names an entry exit past
    400; PC's form has that one cleared. One on a pickup past 620 is cleared and not kept, since PC's load drops a
    pickup blip's tracking anyway.
  - The waypoint's and the gang war's blip handles past 175 are 0 in PC's form and kept (`BLIP_HANDLE`).
  - `GetActualBlipArrayIndex` takes a handle past the traces as none.
- **Car generators:** 2048, PC's 500 first, never past them for the scripts.
  - Saved generators past 500 go in the record (`CARGEN_EXTRA`).
  - `LatestCarID` past PC's 110 vehicles is -1 in PC's form.
- **Entry exits:** a pool of 1024, which fills PC's 400 first in PC's order.
  - Entries past 400, and links past them, go in the record (`ENTRYEXIT_EXTRA`). The stack is cut in PC's form
    before an entry past 400, and kept whole (`ENTRYEXIT_STACK`).
  - The burglary houses' doors that PC refused once its 400 were taken are made now. Past 400 they aren't saved:
    they stream in and out, so a stock game's save stays PC's.
- **Kinds 10 to 14.** The garages', stunt jumps' and zones' pull request takes 15 to 19.

**Measured.** The stress save used a scratch map `.ipl` with 600 entry exits and 700 car generators on top of the
game's own, plus 900 blips made outside the scripts by the scene hook.
- In use: 991 entry exits (15 of them burglary doors past 400), 908 car generators and 947 blips.
- The record had room for 24,205 bytes. It kept 200 car generators, 576 entry exits and 1 link past 400, 192 blips
  (1 of them of PC's 175, on an entry exit past 400) and 1 handle. The log named what it left out: 580 blips and 1
  handle.
- Stock: 391 entry exits in use at Grove Street and 376 at downtown Los Santos, none past 400, and no record.

**Checked.**
- The stress save, loaded and saved again, has the same 971 record entries, byte for byte.
- Main's build loads it. Saved again, its 28 blocks are the branch's re-save's. Against the stress save itself, only
  SCRIPTS, POOLS and STREAMING differ, the same in both builds: they're what a load and an immediate save change.
- PC 1.0 under wine loads it and plays in Ganton, with no faults. It ran from drive `G:\` mapped to a scratch game
  folder, with a copy of deps/wine-game as the prefix, in bwrap with deps/game read-only.
- `codec` and `codec --ps2` give main's bytes. `full` gives the same 84 block hashes as main's hooked build, build
  against build, since tests/saves/full.txt is with the user.
- Stock frames at Grove Street and downtown Los Santos, main twice and the branch twice: the branch's differences
  from main are within main's own run-to-run differences.
- Linux x86-64 with warnings as errors, i386, clang-tidy on the changed units, `format.py --check` and
  `check-system-calls.py`. ctest: `crash_notice` fails as on main, because its sandbox has no `mv`.

**Next.** Garages, stunt jumps and zones (their own pull request), then dynamic ids and car packs.
