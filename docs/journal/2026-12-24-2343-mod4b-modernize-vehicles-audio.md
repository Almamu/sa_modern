# 2026-12-24: modernize-use-nullptr/override/using in Vehicles and Audio (mod4b, #5854 phase 4)

**Done.** clang-tidy's `modernize-use-nullptr`, `modernize-use-override` and `modernize-use-using` fixes in
`src/Game/Vehicles/` and `src/Game/Audio/`, exported per unit and applied once (mod4's modfix.sh), then: a repeated
`override override` (a header reached by two path spellings) back to one, and `using X = class T<...>` without the
`class` (MSVC's C2906). No vtable changes: `override` only marks what already overrides.

**Learned.** modernize-use-using drops a top-level `const`: `typedef const float TweakFloat;` (Core/Entity.h, in the
Core/Control PR) came out as `using TweakFloat = float;`, which Object.cpp's own `typedef const float` then clashed
with. Check the removed typedefs for qualifiers after a fix run.
