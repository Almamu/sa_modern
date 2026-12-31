# 2026-12-31: STORE_CAR_CHAR_IS_IN on foot returns -1

**Done**
- `STORE_CAR_CHAR_IS_IN` and `STORE_CAR_CHAR_IS_IN_NO_SAVE` now return `-1` for a
  character on foot instead of taking a vehicle pool index from a null pointer.
- Added a comment at each fix explaining what PC did and why it changed; formatted
  both files with clang-format 21.1.8.

**Learned**
- `CPools::GetVehiclePool().GetIndex(nullptr)` computes a slot from a null pointer
  and reads a flag byte outside the pool, crashing CESAR1 when
  `STORE_CAR_CHAR_IS_IN` runs on foot.
- `-1` is the scripts' handle for no entity and `GetAt` already rejects it;
  `GET_CAR_CHAR_IS_USING` in `script11.cpp` already returns `-1` for a null vehicle.

**Decided**
- Keep the guard in both handlers and use the existing `-1` sentinel; no platform
  switch and no change to the original 32-bit target's code path.

**Next**
- Watch the platform builds and verify CESAR1 on foot with a rebuilt binary; if the
  mission continues to `SET_CAR_COORDINATES` with the `-1` handle, handle that
  separately.
