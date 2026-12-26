# 2026-12-26: sa_data_files ships only the files a fix changes (#5955)

The user decided: "let's just ship the files that we have to change". Then: "we should still ship the full data file
we change, just not all the unchanged ones". The design is in #5955 and was approved as written.

**Done.**
- **sa_data_files:** one commit removes the 894 files that were still byte for byte their base's:
  - 264 data files;
  - 630 text tables (and fr/de/it's `additions.txt`, already empty in effect).
  The tree keeps:
  - the 5 data files with fixes: `gen_int5.ide`, `gen_intb.ipl`, `object.dat`, `peds.ide`, `timecyc.dat`;
  - each language's `MAIN.txt`;
  - the two manifests (`originals.sha256`, `text/originals.sha256`).
  No force-push. The tags `pc-1.0`, `pc-1.0-text` and `pc-1.0-text-eu` keep the whole base. The README says how a fix
  to a file not in the tree goes: "base, then fix" (a `base: <path> from pc-1.0` commit, then the fix), rebase-merged.
- **`tools/data-files.py`:**
  - The texts: each language's sources are its base's tables with the tree's on top, so every `.gxt` is still built
    whole.
  - `--check` keeps the base checks (git objects only). It adds two:
    - every file and table in the tree differs from its base's;
    - each `base: ` commit only adds base files as they are.
  - `--diff [PATH...]` shows each file against its base.
  - `--fixes` leaves out the texts' bases, the `base: ` commits, and commits that change no shipped file (this
    removal, and #27, which changed only the README). `release-notes.py` now takes its data fixes from `--fixes`.
- **`release.yml`:**
  - The scm job fails on a staged data file that is still PC 1.0's.
  - The archive check requires the changed files and the five `.gxt` files.
  - It fails on `gta.dat`, `handling.cfg`, `effects.fxp`, `stream.ini` or `AudioEventHistory.txt` in an archive.
- **Docs:** the README, quickstart, tools/README, the release's `data-files.txt` and `verify.yml`'s comment.

**Checked.**
- **`--stage` output:** the old tool at 7c3c63c (the full tree) and the new one at the slimmed commit give the same 5
  data files and the same 5 `.gxt` files, byte for byte (`cmp`). The old one also staged the 264 unchanged files.
- **`--check`:** it passes on the slimmed commit. In a scratch clone it flags each case it should:
  - an unchanged file left in the tree (`gta.dat`, `AMBULAE.txt`);
  - a `base: ` commit that changes the file.
  A correct "base, then fix" pair passes, and its fix is listed by `--fixes` and shown by `--diff`.
- **Release check:** its staged-file check, run on both staged sets, passes the slim set and fails the full one
  (`stream.ini`).

**Learned.**
- **Size:** the data and texts in a release archive go from 5,115,356 bytes zipped to about 1.83 MB. That is about
  30 KB of data files and the 1.80 MB of whole `.gxt` files.
- **The tree:** from 908 files and 20.6 MB to 14 files and about 1.6 MB. The clone stays 6.5 MB, because the history
  is kept.
- **timecycp.dat:** PC 1.0's own (the base's, byte for byte the PS2's), so it isn't shipped; it is read from the
  player's game. A copy without it already falls back in `CTimeCycle::LoadColourTables`: timecyc.dat's colours, alphas
  halved for the PS2's filter. Whether Steam's install has the file isn't checked (no Steam copy here).

**Next.** The user merges sa_data_files' pull request. Then `datafiles/sources` moves to its merge commit here, before
this pull request merges.
