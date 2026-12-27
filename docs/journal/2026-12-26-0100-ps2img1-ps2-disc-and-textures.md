# 2026-12-26: the player's own PS2 disc, and its textures read natively (ps2img1, #5949)

The first part of #5949, the PS2 asset set (the user's design decisions of 2026-12-22 to 2026-12-26 are on the issue):
the game finds and checks the player's own PS2 disc, and every renderer reads the PS2's native textures. Nothing uses
them yet: the asset set comes with the PS2 model reader and the map switch, in the next pull requests.

**Done.**
- `src/Game/Core/PS2Disc.{h,cpp}`: the disc's folder is sa.ini's `[Display] PS2Disc`, else a `ps2disc` folder in the
  user folder, then in the game's. It's taken only if it's PAL SLES-52541 v1.03: `SYSTEM.CNF` names `SLES_525.41` and
  1.03, and `MODELS/GTA3.IMG` has 480,456,704 bytes, 16,243 entries and its directory's SHA-1
  (8201328871cc7ce7f164a45b9a0ee92f7730cef1; half a megabyte read, not the 458 MB file). The game names the disc's files
  `PS2:<path>`, which fits its fixed name buffers (`CStreaming`'s 40 bytes, the CdStreams' 64); `CFileMgr::OpenFile` and
  both CdStreams' opens turn such a name into the file, taking the game's `ps2/<path>` first: a disc file we had to fix
  ships whole there (sa_data_files' `ps2/` set, the user's decision of 2026-12-26).
- `src/RenderWare/driver/sky2/`: the PS2's native texture (platform "PS2", the Sky driver's device 6) read in
  `RwTextureGtaStreamRead` (TxdLoad.cpp, the game's own TXD reader) and `RwTexDictionaryStreamRead` (babintex.c), for
  every renderer, ahead of the renderer's own native read. The pixels are decoded with ports of the PS2's own code
  (gtasa-ps2-matching's `basky.c`: `_rwSkyRasterUntwiddle8`/`4`, `SkyRasterMinMipSize`, the raster layout of its
  create; `skyconv.c`: the CLUT order and `SkyRGBAFrom8888`'s alpha), into an RwImage set on an ordinary 32-bit raster
  (888 where every texel is opaque, so the D3D9 driver's alpha flag doesn't sort it as translucent) with
  `rwRASTERFORMATAUTOMIPMAP`: the renderer makes the mip levels, as the user chose (2026-12-26). The filter becomes its
  mipmapped form. D3D9 and RWMBR (Vulkan, GL ES 2, Metal) both create and fill it through their own raster functions, so
  each has the texture as its own; the null renderer takes it as any other.
- `port/linux/tests/ps2_texture.cpp`: rasters stored with the PS2's own twiddles (`_rwSkyRasterTwiddle8`/`4`, ported)
  and palette order decode back to their images; a damaged one is refused. With `GTASA_PS2_DISC` and `*` it decodes
  every texture of the disc's gta3.img: all 25,785 decode.

**Learned.**
- The disc's TXDs are 90% 4-bit (PSMT4, 8888 palette of 16), 9% 8-bit (PSMT8, 256 in CLUT order), 79 32-bit; 25,512 of
  25,785 have one level. All are stream version 2: their pixels are kept as the GS upload takes them, each level after
  a five-quadword GIF header, an 8-bit one twiddled for a PSMCT32 upload of half the width and height, a 4-bit one for a
  PSMCT16 one, the palette after `sysMemSize` bytes with a header of its own.
- The game reads TXDs with its own `RwTexDictionaryGtaStreamRead`, not RenderWare's; it calls the driver's native read
  directly, so the PS2 case had to go in there (the first try only hooked babintex.c, and the Vulkan reader read a PS2
  texture as a D3D9 one). The PS2's dictionaries say device 6; RenderWare's own reader refused another device's.
- Tested with a scratch build that layered the disc's TXDs over PC's (never committed: the user chose no mixing): the
  PS2 textures draw on Vulkan and GL ES 2. The Windows exes (x86, x64) and macOS (Metal) build.

**Next.** The PS2's native geometry (the VIF packets of its building, vehicle and skinned pipelines, decoded into
ordinary RpGeometry: positions 1/128 or 1/1024, UVs 1/4096, the day/night colours, strips by batch with the ADC bit
and the winding by the vertex's place in its batch, checked against PC's triangles), then the asset-set switch with the
disc's map and the save translation.
