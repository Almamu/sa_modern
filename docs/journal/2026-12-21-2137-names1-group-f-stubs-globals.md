# 2026-12-21: the game's remaining stubs, globals and macros named (names1, group F of #5752)

## Done

- Ported group F of gtasa-windows-matching's placeholder renames (d800adfe1, with d4f741815's two .bss names and
  88d93b45b's ClothesBuilder locals) by identifier: the empty stubs `nullsub_224, 344, 345, 367, 388, 409, 415, 428,
  449, 470, 471, 478, 479` (EmptyPlayerPedFunction2/3, EmptyHudFunction1/2, CPed::EmptyPedFunction,
  EmptyPedFightFunction, EmptySkeletonFunction, EmptyHeliFunction, EmptyStencilShadowsFunction,
  EmptyMemoryMgrFunction1/2, EmptyWeaponFunction, EmptyWeaponEffectsFunction), `unk_c09898`/`bUnusedC0BC14`
  (PedFightUnusedBss, PlayerPedUnusedBss), three macros (HAS_PROGRESS_FOR_TASK, COSINE_EASE_DOWN, RANDOM_IN_RANGE),
  InitUnknownRenderingSubsystem (InitStencilShadows) and ClothesBuilder's frame-offset locals.

## Decided

- Nothing skipped. The stubs are only renamed here; whether they go is #5752's empty-functions step.
