# 2026-12-26: the PS2's files are found in the game's own folders, with no setting (ps2img2, #5949)

**The user's decision:** "It shouldn't really be a setting at all and depend entirely on what game files the project
finds in its normal folders." This drops #5958's `[Display] PS2Disc` and its `ps2disc` folder search. The player
copies their own disc's files into the game's folders, and the game recognises them by their contents.

**Done** (#5958's branch, which ps2img2 took over from ps2img1).
- **`PS2DiscIsReady`:** the game's own `models\gta3.img` is the PS2's PAL v1.03 file, by the same signature as before:
  its size, its entry count and the SHA-1 of its directory.
- **`PS2DiscPath`:** a `PS2:<path>` name is opened from the first of:
  - the game's `ps2\<path>`, the fixed copies shipped from sa_data_files' ps2 set;
  - the file the asset set chose for the path (`PS2DiscChoose`), for a case-sensitive folder that holds both PC's
    `LAn.IDE` and the disc's `LAN.IDE`;
  - the game's own `<path>`.
  Both folders are absolute paths from the game's folder.
- **Helpers** for the asset set's map check: `PS2DiscImageIs` (any image's signature), `PS2DiscFileSha1` and
  `PS2DiscGamePath`.
- **Settings:** the `PS2Disc` key is gone from sa.ini's keys and from docs/settings.md.

The textures are still decoded by their contents (the PS2 platform id), so a PS2 TXD reads wherever it's found.

**Checked:**
- the x86-64 build with warnings as errors;
- clang-tidy on the changed units;
- `ctest -R "user_settings|ps2_texture"`.
