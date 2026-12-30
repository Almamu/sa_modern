# 2026-12-30: a texture whose mip chain stops before 1x1 is read (#6076, stream1)

**Found** while reproducing #5998 (a texture pack: a purple grid on distant geometry) for #6066.

**The test data.** RoSA couldn't be used, so a synthetic pack was made in a scratch copy of the data (never
deps/game): gta3.img rebuilt with every DXT texture tiled 4x (up to 2048 px). Each level was kept, so each mip chain
ends 2 levels before 1x1, as some texture-pack tools write them. That's 5.4 GB of images.

**Symptom.** A 60 s fly-over of LS on main (Linux x86-64, Vulkan) logged 101-124 `streaming: gave up on TXD ...
its data didn't load` messages and drew the black and magenta checker (`ShowMissingAssets`) for those TXDs. The
streaming memory budget made no difference: 1024 MB on main and Auto's 2165 MB (#6066) gave the same TXDs.

**Cause.** The ports' reader of PC's TXDs (`texcreate.cpp`, `_rwOpenGLNativeTextureReadD3D9`, RWMBR: every
renderer but the Windows exes' Direct3D 9) read mip levels until 1x1 whatever the texture's `numMipLevels` said.
- A texture with more than one level but a partial chain made it read the next texture's bytes as levels, and the
  read failed.
- After 5 failures the streaming gave the TXD up (#5711).
- PC's Direct3D 9 reads exactly the file's levels.
- Every TXD given up had such a texture (124 of 124). 1.0's gta3.img has none (0 of 2759 TXDs).

**Done**
- The reader reads exactly `numMipLevels` levels.
- The smaller levels a file hasn't are made from the last one it has (`SubsampleMip`, in place: every other texel,
  or every other 4x4 block for the compressed formats), so the GL, Vulkan and Direct3D textures keep every level, as
  they were made with.
- Levels a file has past 1x1 are skipped, so the next texture is read from its start.

**Checked**
- **The pack's fly-over:** 0 TXDs given up, where main gave up 101.
- **bench shots of the pack** (ls-downtown, fly-ls, freeway, chiliad): the checker is gone, and the tiled textures
  show.
- **1.0's data:** bench shots of seven scenes, main against this branch. The differences are within main against
  main (two runs).
  - Main against this branch differed in 71-104,037 pixels per scene, and main against main in 474-87,292.
  - The pixels that differ are the trees' sway and CJ's idle (rand()), not textures. sf-downtown's 1,860 against 71 was
    looked at.
  - 1.0's own gta3.img has no partial chains, so its textures take the same path as before.
- The x86-64 build. CI builds the others.
