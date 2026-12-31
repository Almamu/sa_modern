# 2026-12-31: cast3, src/Game/Renderer without C-style pointer casts (#6074)

**Done.** This is the Renderer folder of #6074, free since #6101 merged. It had 701 C-style pointer casts, and now
has 16, all in streaming.cpp, which is left to #6065's streaming work so the two don't conflict.

- **Render states (568):** `RwRenderStateSet(state, (void *)value)` becomes `RwRenderStateSetValue(state, value)`
  for a number (a blend or cull mode, `TRUE`/`FALSE`, an alpha reference, the stencil masks), and
  `RwRenderStateSet(state, raster)` or `nullptr` with no cast for a raster.
- **Typed helpers:** `AsPed`, `AsVehicle`, `AsObject`, `AsBike` and `AsAutomobile` after their type tests,
  `CPtrNode::GetEntity` for the sector lists, `CEntity::GetRwClump` and `GetRwAtomic` for entities' RW objects, and
  the `RegisterReference` / `CleanUpOldReference` templates for the ridden bike's reference.
- **Better types:** `GxtCharMakeUpperCase` reads its source as `const char *`; the font's glyph walks step their
  `char *` by the `const char *` glyph reader's advance; pad glyph texture names go to `SetTexture(const char *)`
  as they are; the shadow map's camera axes and the player's ped need no cast.
- **Named casts left:** about 40 `static_cast` (memory from `CMemoryMgr::Malloc`, callback data, downcasts with no
  test before them, as PC had them) and 28 `reinterpret_cast` (RW objects read as atomics or clumps, the font
  buffer's render states, the 2D effects' plugin block, raw pixel and palette bytes, the keyboard state as keys).
  PC's clump read as an atomic in `CRealTimeShadow::Update` stays visible as a `reinterpret_cast`, with a comment.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy over the changed units, check-system-calls, ctest, `save-roundtrip.py codec` and `codec --ps2` against
main's, and the headless pixel compare against main (shadows at High and Very High, day and night), through the
no-audio wrapper.
