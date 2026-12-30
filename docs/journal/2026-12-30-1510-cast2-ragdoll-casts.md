# 2026-12-30: cast2, src/Game/Ragdoll without C-style pointer casts (#6074)

**Done.** This is the Ragdoll folder (the IK chains and bone nodes) of #6074. `src/Game/Ragdoll` had 36 C-style
pointer casts. It now has none, and one named cast.

- **Proper types:** the IK chains' and bone nodes' lists are `TList_c`s (#6111): `m_ikChainList` and `m_ikChainPool`
  (IKChain_c), and `m_childList` and `m_boneNodePool` (BoneNode_c). That removes 8 casts.
- **Helpers:**
  - `AsTask<T>` 19 times: the secondary IK manager task, and its look-at and point-arm slots;
  - `GetRwClump` 7 times.
- **Named casts left:** one `static_cast`, an IK chain's entity as the ped whose bone it aims at. PC doesn't test it
  there.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy over the folder, ctest, `save-roundtrip.py codec` and `codec --ps2` against main's, and the headless
pixel compare against main, through the no-audio wrapper.
