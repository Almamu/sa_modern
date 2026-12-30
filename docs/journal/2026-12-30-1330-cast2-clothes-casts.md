# 2026-12-30: cast2, src/Game/Clothes without C-style pointer casts (#6074)

**Done.** This is the Clothes folder of #6074. `src/Game/Clothes` had 39 C-style pointer casts, and now has none.

- **Typed accessors** (ClothesBuilder.cpp, next to `BoneIndices`): `GetSkinBoneIndices(RpSkin *)` and
  `GetSkinBoneWeights(RpSkin *)`.
  - They hand out a skin's per-vertex bone indices, as `BoneIndices`' four bytes, and its weights, which the
    builder rewrites in place when it blends and copies the player's body parts.
  - RpSkin hands both out const, so each accessor does the one const_cast (and, for the indices, the
    reinterpret_cast) that four functions repeated.
- **No cast left:**
  - `GetRwClump` 4 times, for the player's clump in `CClothes::RebuildPlayer`;
  - `AsPedModelInfo` once.
- **Named casts left:**
  - **7 `static_cast`:**
    - the clump model infos of the clothes slots;
    - the name search's `void *` data;
    - the oct tree pool's `void *` memory.
  - **19 `reinterpret_cast`:**
    - the bone bytes and weights written by index;
    - the locked rasters and palettes as `uint32` and `RwRGBA`;
    - `PC_Scratch` as the temporary palette;
    - the streaming buffer as the TXD stream's bytes;
    - an atomic as the `RwObject` the name search returns;
    - the new skin's indices.
  - **3 `const_cast`:**
    - the two accessors;
    - the source skin's skin-to-bone matrices, which `RpSkinCreate` takes as `RwMatrix *`, as the RW SDK has it.
  - The source geometry's bone indices are read as `const BoneIndices *`, so that cast keeps their const.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy over the folder, ctest, `save-roundtrip.py codec` and `codec --ps2` against main's, and the headless
pixel compare against main, through the no-audio wrapper. The builder runs when a script or a cheat rebuilds the
player (`CClothes::RebuildPlayer`), so the shots are a check of the scenes, not proof of the builder itself.
