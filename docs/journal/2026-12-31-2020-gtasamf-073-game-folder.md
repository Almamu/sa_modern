# 2026-12-31: gtasamf 0.7.3, mods and resource packs in the game folder on every platform (gtasamf-073)

**Done**
- `thirdparty/gtasamf` goes from 2e822ce to 176fc2c: Almamu/gtasa-multiplatform-modding#28, core 0.7.3. The embed
  ABI is unchanged.
- **Where gtasamf looks**: `mods/`, `resourcepacks/` and `modloader/` are read from the game folder on every platform,
  as retail Windows always did, and gtasamf's state (`mods.ini`, `resourcepacks.ini`, mod data, `provenance.tsv`,
  caches) goes in `<game folder>/gtasamf`. Before, the Linux and macOS ports used the user folder
  (`~/.local/share/gtasa-pc`, Application Support). The user's call: a pack or mod is dropped into the game folder on
  every platform, so the release's built-in fix packs (`resourcepacks/<pack>/`, #6226) install by unzipping.
  - The game folder is `gtasamf_embed_resources.game_dir` when set, else the exe's folder (Windows), else the folder
    the game runs from (Linux, macOS). sa_modern passes none: on Windows `gta_sa.exe` is in the game folder, and the
    ports go to the data folder (`PortSelectDataDirectory`, `--data`) before `gtasamf_embed_start`, also after the
    menu's restart (#6221, which goes back to the start folder and runs the selection again).
  - State an earlier version kept in `<user folder>/gtasamf` is copied into the game folder's once, item by item where
    it has none: players keep their mods' order and on/off. Logs stay in the user folder.
  - A read-only game folder still reads its packs and mods; gtasamf logs `STATE_READ_ONLY` and keeps order and on/off
    changes for the session only.
- **Test tools**: the game folder is now written by gtasamf when it can be, so `tools/bench.py`,
  `port/linux/tools/xvfb-check.py` and `port/linux/tools/side-by-side.py` (which runs on `deps/game` itself) mount the
  data folder read-only in their bwrap sandbox, as `tools/save-roundtrip.py` already did: `deps/game` is never
  written (CONTRIBUTING). `tools/playtest.py` (wine, the exe copied into `deps/game`) is #6180's, unchanged here.

**Checked**
- Linux x86-64 with warnings as errors.
- `xvfb-check.py` on `deps/game` (scratch HOME, XDG folders and GTASA_USER_DIR, no input, audio off): the log has
  `CORE_START: core=0.7.3`, `STATE_READ_ONLY: folder=".../deps/game/gtasamf" saved=0`, `PACKS: ... folder=".../deps/game/resourcepacks"`
  and `STARTUP_OUTCOME: ready`; nothing was made in `deps/game`.

**Next**
- #6226's release texts lose the ports' "also copy the packs into the user folder" note (the datafix work).
