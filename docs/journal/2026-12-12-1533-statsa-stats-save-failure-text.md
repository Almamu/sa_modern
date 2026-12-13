# 2026-12-12: the Stats screen says when stats.html couldn't be saved (statsA, #4427)

Part of #4427 (PC's own bugs). pathA's user-folder sweep
([#4427 comment](https://github.com/Almamu/sa_modern/issues/4427#issuecomment-7483442394)) left it as PC's: the Stats
screen's S (`CMenuManager::SaveStatsToFile`, Frontend_PC.cpp) says FET_STS, "STATS SAVED TO 'STATS.HTML'", even when
nothing was written, because 1.0's texts have no text for a failure.

**Done.** A new text, `FET_STF` ("FAILED TO SAVE STATS TO 'STATS.HTML'"), in all five languages:
Almamu/sa_data_files#13, worded after FET_STS and FEA_SCF ("FAILED TO SCAN USER TRACKS"), as FED_VSY/FED_SMG/FED_DRP
were added; `datafiles/sources` is pinned to it. `SaveStatsToFile` now counts the save as done only when the user
folder was the current one, `fopen` gave a file, the stream has no error after the last `fprintf` (`ferror`) and
`fclose` returned 0; otherwise it shows the new helper message `HELPER_SAVE_STATS_FAILED` the same way, with the same
fade, as the success one. A .gxt without FET_STF (PC's own) gets the English text, as GOODBOY's does in Crime.cpp.

**Learned.** The full-disk case can't be seen from `fprintf`'s returns alone: stdio buffers, and the ENOSPC comes at a
later flush or at `fclose`, so the stream's error flag and `fclose`'s result are what tell it. A bwrap `--size 16384
--tmpfs` over the user folder makes a full disk without filling a real one (stats.html is about 45 KB).

**Checked.** The x86-64 port (Vulkan, lavapipe) on a private Xvfb, a new game (`GTASA_PORT_PLAY`), the pause menu >
Stats > S through the test pad, scratch HOME/XDG folders with the user folder in `XDG_DATA_HOME`, input devices hidden
(bwrap), the data folder a symlink shadow with the texts built from sa_data_files#13. Main's code against the fix:
writable folder: "saved" and a 45,037-byte stats.html on both; read-only folder (chmod 555): main "saved", nothing
written, the fix "failed"; a 16 KiB tmpfs user folder: main "saved" with at most 16 KiB of the page written, the fix
"failed"; PC's own american.gxt with a read-only folder: the English stand-in.

**Next.** This lands after sa_data_files#13; once that is squash-merged, `datafiles/sources` moves to its commit on
sa_data_files' main.
