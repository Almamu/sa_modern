# 2026-12-21: the camera's placeholder names (names1, group E of #5752)

## Done

- Ported group E of gtasa-windows-matching's placeholder renames (1ff56e867 and dc06f1c5b) by identifier: CCam's
  `field_6c`, `_pad78`, `field_7c` (libGTASA's DWARF names), its PC-only `field_2c ... field_8c` (m_fUnusedAngle,
  m_fUnusedZeroed1-6), CCamera's `_pad1f[0]`/`_pad1f[1]` (m_bInFirstPersonOnFoot, m_bLeftFirstPersonByTargeting), the
  empty stubs `nullsub_292-307` (CCam::EmptyCamFunction1-14, EmptyCameraFunction) and three macros (CAM_SMOOTH_LERP,
  CAM_LERP, CAM_ONE_TO_MINUS_ONE).

## Decided

- Not ported: upstream's ad1663e23, which folds the two first-person flags back into one array
  (`m_abFirstPersonFlags[2]` with index macros) only because the matching build's count windows need one declaration.
  sa_modern has no count windows, so the two named bools stay: the clearer form. The union with `_pad1f` that sa_modern
  had goes, as upstream's dc06f1c5b did.
