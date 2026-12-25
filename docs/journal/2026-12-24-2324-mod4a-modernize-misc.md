# 2026-12-24: #5854 phase 4, modernize in Animation, Weapons, Interiors, Objects, Effects, ModelInfo, Ragdoll and Buildings

**Done.** clang-tidy's modernize-use-nullptr, -use-override and -use-using fixes (`--fix`, one unit at a time) in
Animation, Weapons, Interiors, Objects, Effects, ModelInfo, Ragdoll and Buildings: `NULL` is `nullptr`, overriding members say `override` in place of `virtual` (the vtables
don't change), typedefs are `using`. Fixes in other folders' headers were dropped. The `typedef struct { ... } X;`s are `struct X { ... };` (the same name for linkage, so the same mangling), not the `using X = struct { ... };` tidy writes, whose struct would have no name for linkage; Object.cpp's `TweakFloat` keeps its `const`, which tidy's rewrite dropped.

**Next.** The remaining folders, then -Wwritable-strings.
