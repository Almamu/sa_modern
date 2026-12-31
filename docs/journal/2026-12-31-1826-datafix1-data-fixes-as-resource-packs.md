# 2026-12-31: the data fixes as gtasamf resource packs, and archive entries in sa_data_files (datafix1)

**Done**
- **The survey** (the user's "the issues that depended on data files being changed"): only three issues were held
  because their data couldn't ship.
  - #5847: the Fort Carson Beagle, a model id in the binary IPL `countn2_stream1.ipl`.
  - #5763: grass in the sky, four z values in `countryw_stream5.ipl`.
  - #5731: models whose textures aren't in their TXDs. That needs DFF and TXD changes in gta3.img, gta_int.img
    and cutscene.img.

  The rest is settled already: #5791's *data* rows, #4956 and #5007 (whose BMX-for-Beagle was a data choice not
  taken). sa_data_files has no issues.
- **sa_data_files** (its pull request, the submodule pinned here):
  - The five fixed text files move, unchanged, into two gtasamf resource packs laid out as gtasamf reads them,
    to drag and drop.
    - `resourcepacks/sa_modern fixes/`: `timecyc.dat`, `object.dat`, `peds.ide`.
    - `resourcepacks/sa_modern map fixes/`: `gen_int5.ide`, `gen_intb.ipl`, and later the archive entries. Its
      `pack.ini` has `[sa_modern] requires = pc-map`.
  - `archives.sha256` lists the sha256 of every entry of PC 1.0's gta3.img, gta_int.img and cutscene.img (19,434).
    An archive entry's fix is "base, then fix", as the ps2/ set's are. The archives' own sha256s: gta3.img
    `ff7c6608...`, gta_int.img `134f6c6a...`, cutscene.img `e065f1b4...`.
  - `data/prelit_buildings.dat` stays outside the packs: it's sa_modern's own feature file, which PS2 Visuals needs
    whatever packs are on. The texts stay outside too, because gtasamf doesn't serve `.gxt`. `ps2/` stays as well.
- **`tools/data-files.py`:**
  - A pack's file's base is the base's file at its path in the game.
  - An archive's entry's base is the "base: " commit's, held to `archives.sha256`.
  - `--fixes` leaves out a commit that only moves files unchanged.
  - `--stage` copies each pack whole, with its `pack.ini`.
  - `--diff` shows a binary IPL as its records.
- **`tools/binipl.py`:** a binary IPL as text (`dump`, the git diff driver sa_data_files' `.gitattributes` names;
  `decode`/`encode`). All 190 binary IPLs of gta3.img and gta_int.img come back byte for byte. The entries are
  stored binary, as gtasamf reads them; this is only for review.
- **`CPS2Assets::CheckEntry`:** a pack whose `pack.ini` says `requires = pc-map` is refused while the PS2 disc's map
  is in use: copied over the game's files (`CPS2Disc::IsReady`), or a pack taken for it earlier in the same start.
  gtasamf checks entries from the top of the list, and a new pack goes to the bottom.
- **Release:**
  - `release.yml` ships `resourcepacks/` in every archive, and checks that the packs are there.
  - The PC-1.0 hash check also takes `archives.sha256` and skips `pack.ini`.
  - The release texts say how to install the packs, and that without them the game reads 1.0's data.
- **`save-roundtrip.py full`:**
  - It compares the game folder's `resourcepacks/` with the release's.
  - It links them into each run's user folder.
- **Docs:** README, docs/saves.md, docs/ps2-files.md, the quickstart, tools/README.md.

**Learned**
- **A pack's cutscene.img entries were never served.** `CGtasamfResources::ArchiveName` handed gtasamf the archive's
  name as gta.dat's IMG line leaves it, `MODELS\CUTSCENE.IMG ` with LoadLine's trailing space. gtasamf opens the
  archive by that name to read its directory, found nothing, and matched none of its entries. gta3.img and
  gta_int.img come from the code, without the space, so they worked.
  - The fix: `ArchiveName` gives the name without trailing spaces.
  - Seen with #5731's TXDs. A probe asking for `csbobcat92.txd` after a scene's start found it unserved before, and
    `PACK_SERVED kind=archive` after. `PACK_ARCHIVES overridden` went from 70 to 97.
  - Still not served: cutscene.img's models (`.dff`), which LoadCdDirectory keeps in `ms_pExtraObjectsDir` rather
    than in streaming slots. A gtasamf limitation, for its session; no fix here needs them.
- gtasamf's packs folder is `<exe folder>\resourcepacks` on Windows (the release installs there). On Linux and macOS
  it's `<user dir>/resourcepacks`, not the game folder. The user calls that a gtasamf bug, and the coordinator has
  reported it to the gtasamf session. Until it's fixed, the release texts tell port players to copy the packs into
  the user folder too.
- `check_entry` gets the pack's asset and data files, not its `pack.ini`. `RequiresPcMap` opens `<folder>pack.ini`
  itself (`CFileMgr::OpenFileAsIs`, which works before RenderWare starts). gtasamf reads only `[pack]`, so an
  `[sa_modern]` section is safe.
- A pack's binary IPL named like an archive entry replaces it (`PACK_ARCHIVES overridden=`, `PACK_SERVED
  kind=archive`). The prototype pack for #5847 and #5763 showed it.

**Decided** (the user, through the coordinator)
- **No copy step and no install code:** the packs are part of the release, at gtasamf's path, to unzip or drag and
  drop.
- **Two packs**, so that the time cycle, `object.dat` and `peds.ide` fixes stay on with the PS2 set. Only the map
  pack is refused.
- **Archive entries are stored as gtasamf reads them.** `binipl.py` is a diff tool, not a build step.

**Checked** (Linux x86-64, the scene-hooked build, headless sway with Vulkan on the RX 5700 XT; scratch HOME, XDG
and GTASA_USER_DIR; no input, no audio; deps/game bound read-only, scratch symlink farms):
- **PC's files with both packs:** `PACK_FOUND` lists both packs, and five `DATA_FILE ... from=entry` lines name
  them. `PACK_SERVED kind=data` shows each of `timecyc.dat`, `peds.ide`, `gen_int5.ide`, `object.dat` and
  `gen_intb.ipl`. `DATA_GTA_DAT from=game`. The files are main's fixed files byte for byte, moved. The Grove Street
  frames against the old layout (the fixed files copied into `data/`) differ by no more than two runs of either
  layout do.
- **The PS2 disc as a pack plus both packs:** `PACK_REFUSED id=sa_modern map fixes reason="it fixes PC's map, and
  the PS2 disc's map is in use"`. `sa_modern fixes` serves its three files, the PS2 pack the map
  (`DATA_GTA_DAT from=entry id=PS2 (your disc)`), and the PS2 set is in use from the pack.
- **The disc's files copied over the game's, plus both packs:** the same refusal, `sa_modern fixes` on, the PS2 set
  in use.
- **Tools:**
  - `data-files.py --check` reports `matches`;
  - `--fixes` doesn't list the move;
  - `--stage` gives the two packs, `data/prelit_buildings.dat`, `ps2/` and the texts;
  - `save-roundtrip.py codec`: 51 blocks of 3 saves, the same as main's;
  - `check-build-tools.py`, `format.py --check`.

**Next**
- #5763 and #5847 (binary IPLs in the map pack), then #5731 (models and textures, a draft for the user to test).
- Done in datafix1b (2026-12-31-2045): gtasamf 0.7.3 (#6231) reads the game folder's `resourcepacks/` on every platform, so the
  ports' copy notes (the release texts, the README, the quickstart) and `save-roundtrip.py full`'s links into the user
  folder are gone.
