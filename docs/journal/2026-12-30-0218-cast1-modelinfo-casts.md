# 2026-12-30: cast1, src/Game/ModelInfo without C-style pointer casts (#6074)

**Done.** This is the ModelInfo folder of #6074. `src/Game/ModelInfo` had 168 C-style pointer casts, and now has none.
Most of the folder is RW callbacks and plugin data, so most of what's left is `reinterpret_cast`:

- **Accessors:**
  - `CClumpModelInfo::GetClump` (Android's own accessor): 25 more uses, for the model's `(RpClump *)m_pRwObject`. The
    entity accessor `GetRwClump` belongs to `CEntity`, which a model info isn't. `GetClump` itself now does its one
    `reinterpret_cast`.
  - `AsVehicleModelInfo`: 12.
- **92 `reinterpret_cast`:**
  - `RwObject` to and from `RpAtomic`, `RpClump` and `RwFrame` (the callbacks' objects, and the frame or atomic an
    id or name association found);
  - integer callback data, such as `VEHICLE_ATOMIC_FLAT`, written
    `reinterpret_cast<void *>(static_cast<intptr_t>(x))`;
  - the anim file index, which holds a name pointer until `ConvertAnimFileIndex` turns it into a number
    (`m_animFileIndex`, an `s_native`);
  - the edited materials' saved words (`STORE_MATERIAL_VALUE`: the address as a `u_native`, and the old value read
    as a word).
- **50 `static_cast`:** `void *` callback data (the name and id associations, the atomic lists) and integer
  conversions.
- **1 `const_cast`:** `RpSkinGetVertexBoneWeights` returns const weights, which PC normalises in place. The comment
  there already said so.

**Learned.** The reinterpret fixer now also turns an integer cast to a pointer into a `reinterpret_cast`, and wraps an
enum's in `static_cast<intptr_t>`. It leaves alone any line that main already has: a type error in a shared header
must not change the header's own code. That rule came from Task.h's `AsTask`, which a Peds build had changed.

**Checked.**

- the x86-64 port with warnings as errors (and i386 before the pull request);
- `format --check`;
- clang-tidy;
- ctest.
- The save round trip and the pixel compare wait until game runs are allowed again.
