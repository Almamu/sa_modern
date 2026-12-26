# 2026-12-26: the save translation layer for the PS2 asset set (ps2img2, #5949)

**The user's decisions** (#5949):
- Saves stay PC's form on disk.
- With the PS2 asset set, values are translated by model name and by building identity (IPL, model, position).
- PS2-only entries go in an extension record in the save's padding.
- An entry that can't be translated is skipped and logged, never a crash or a corrupt save.
- Round trips within one mode lose nothing.
- CI tests the translation without the disc.

**Done.**
- **`SaveTranslationCore.{h,cpp}`** (no game code, unit-tested by `save_translation_test`):
  - name tables;
  - identity tables (model and position in 1/8 m, with a nearest match within ½ m of the same model);
  - pc-map.txt's reader;
  - the extension record and its stamp.
- **`SaveTranslation.{h,cpp}`:** the game's side. PC's tables come from `data/pc-map.txt`. The running game's come from
  its own IDEs (the model infos keep only keys), the IPL pool and the pools' static entities. A swapped building is
  identified by its old model. In PC mode every function is identity, so the bytes are main's.
- **The blocks:** POOLS objects, PICKUPS, SCRIPTS (object brains, building swaps, invisible entities), STREAMING and
  IPLS. GenericSave writes the record at the padding's end; GenericLoad reads it first, from the file.
- **`tools/ps2-tables.py disc`** also writes `tests/saves/ps2-map.txt`: the PS2's default, generic and under-2000 model
  names and ids, and its IPL slots.
- **`save-roundtrip.py codec --ps2`** runs the codec with both tables (`$GTASA_SAVE_TRANSLATION_TABLES`), in CI on
  Linux, Windows and macOS.

**Checked:**
- `codec` and `codec --ps2`: 51 blocks of 3 saves, main's bytes.
- `full`, PC folder with the release's data fixes: main's.
- `full`, PS2 folder: all blocks main's but STREAMING.
- PS2-made saves:
  - loaded in PC mode and in main's build: saved again, the same as a PC save through two cycles, but STREAMING;
  - loaded in PS2 mode: the record comes back whole and STREAMING equals the first save's (SCRIPTS' timers move, as
    they do for PC).
- pc-map.txt's 9,268 building and dummy indices equal PC's live pools.
- Coverage: 9,059 of PC's 9,209 static buildings and 14,664 of its 14,832 models have a PS2 equal.

**Learned:**
- The first codec `--ps2` run failed on the oysters' and horseshoes' pickups (map models 953/954), which the first,
  smaller test table lacked. The table now takes every id under 2000.
- The reference saves have no building swaps, so swaps are checked by the unit test and the identity coverage, not in
  a game run.
