# 2026-12-31: cast3, src/Game/FrontEnd without C-style pointer casts (#6074)

**Done.** This is the FrontEnd folder (the menus, the HUD, the radar, the loading screens) of #6074. It had 89
C-style pointer casts, and now has none. Draft #6037 (the map's arrow) touches Radar.cpp elsewhere, so it merges
with no or a small conflict.

- **Render states (65):** `RwRenderStateSet(state, (void *)value)` becomes `RwRenderStateSetValue(state, value)`,
  and `RwRenderStateSet(state, nullptr)` for the raster.
- **No cast needed:** the menus' GXT keys go to `CText::Get(const char *)` as they are, and
  `CStats::FindCriminalRatingString` already returns `char *`. `CMessages::GxtStringCopy` reads its source as
  `const char *`, so `CHud::SetHelpMessage` passes its text with no cast.
- **Typed helper:** `AsPed` after the radar's `GetIsTypePed` test.
- **Named casts left:** 12 `reinterpret_cast` (the radar's `CVector2D` corners as the floats `CSprite2d` takes, the
  `GxtChar *` station and area names as text) and one `const_cast`: `CMessages::AddToPreviousBriefArray` keeps the
  help text's pointer as `char *`.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy over the changed units, check-system-calls, ctest, `save-roundtrip.py codec` and `codec --ps2` against
main's, and the headless pixel compare against main, through the no-audio wrapper.
