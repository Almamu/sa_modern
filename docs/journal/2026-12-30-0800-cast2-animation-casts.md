# 2026-12-30: cast2, src/Game/Animation without C-style pointer casts (#6074)

**Done.** This is the Animation folder of #6074, after cast1's Task, Control, Vehicles, Event, Peds, ModelInfo and
Audio. `src/Game/Animation` had 152 C-style pointer casts. It now has none.

The count is 152, not 150: cast1's counter missed a cast that clang-format had split across lines, such as
`*(\n CCompressedAnimBlendKeyFrame *)` in `GetCompressedKeyFrame`. cast2's counter allows whitespace inside the
parentheses. On main this finds 2 more in Animation and 3 more in Control's script code, and none in the folders
cast1 did.

- **Proper types (no cast left):**
  - `CCutsceneMgr::ms_pCutsceneObjects` holds `CCutsceneObject *`. `CreateCutsceneObject` only ever puts a
    `new CCutsceneObject` there. `CreateCutsceneObject` and `GetCutsceneObject` return a `CCutsceneObject *`, and
    `AttachObjectToBone`, `AttachObjectToFrame` and `AttachObjectToParent` take one. This removes 7
    `(CCutsceneObject *)` casts. CWorld::Process's use is an upcast to `CObject *`.
  - RpAnimBlend.cpp's own copy of `RtAnimInterpolatorInfo` is gone. Its comment said that the RW36 header had
    `animKeyFrameSize` commented out, but our rtanim.h has the member, so the copy was the same struct. The plugin
    passes RW's struct with no cast.
  - Some casts are not needed at all:
    - `RpAnimBlendClumpInitSkinned` takes each bone's interpolated frame through RW's own `rtANIMGETINTERPFRAME`;
    - `CMemoryHeap::Malloc` returns `GetMemPtrFromHeapBlock(pSmallBlock)`;
    - a free block's header is compared as `&pNewBlock->hb`;
    - `AddAnimAssocDefinition` clears the name through its own `pAnimNames` buffer.
- **Typed accessors, each in its class's header:**
  - `CAnimBlendClumpData::GetVelocity3dPtr()`: the extracted velocity as the `CVector` that the 3d and the
    compressed updates write (8 casts). A ped's velocity is a `CVector2D`, written through `GetVelocityPtr()[0]`
    and `[1]` as before.
  - `CMemoryHeap::GetFirstHeapBlock()` (6 casts) and `GetHeapBlockSizeTo(pBlock, pNext)`. The second replaces the
    3 `(uint8 *)pNext - (uint8 *)pBlock - sizeof(HeapBlockDesc)` sums.
  - `AsHeapFreeBlock(HeapBlockDesc *)` (MemoryHeap.h): a free block starts with its header (9 casts).
  - `CQuaternion::GetData()` (Maths/Quaternion.h): the reverse of the existing `CQuaternion(const QuaternionData &)`.
    It replaces 6 `(QuaternionData &)q` casts in `LoadAnimFile`.
  - `GetRwClump()` (cast1's) 7 times.
- **One cast per callback:** the five non-skinned frame callbacks in AnimBlendUpdate.cpp cast their `void *` data
  to `AnimBlendUpdateData *` once, into a local, as the skinned ones already did. Before, they cast it at each of
  their 3 to 4 uses.
- **Named casts left:**
  - **49 `static_cast`:** `CMemoryMgr::Malloc`'s and the callbacks' `void *` data.
  - **41 `reinterpret_cast`:**
    - the key frames and the IFF blocks over a byte buffer;
    - the heap's block arithmetic;
    - `CreateInstance`'s and a model's `RwObject` as a clump;
    - the integers passed through a callback's `void *`.
  - **3 `const_cast`:**
    - the frame name that `RpAnimBlendClumpFindFrame` passes as its callbacks' `void *`;
    - `AddAnimToAssocDefinition`'s `strcpy` into `aReqAnims`. `aReqAnims` is `const char **` because
      `CAnimBlendAssocGroup::CreateAssociations` takes it that way.

`semdiff.py` lists only these intended changes: the accessors, the retyped cutscene declarations, the hoisted
callback locals, the struct copy's removal, and the multi-line casts that its regex doesn't strip.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy over the folder, ctest, `save-roundtrip.py codec` and `codec --ps2` against main's, and the headless
pixel compare against main, through the no-audio wrapper.

**Next.** Weapons. Effects, Renderer, Core, RwStuff, Objects and Buildings wait for lim1's and lim2's pull requests.
