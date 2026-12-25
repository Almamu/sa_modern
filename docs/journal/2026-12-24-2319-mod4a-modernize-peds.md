# 2026-12-24: #5854 phase 4, modernize in src/Game/Peds

**Done.** clang-tidy's modernize-use-nullptr, -use-override and -use-using fixes (`--fix`, one unit at a time) in
src/Game/Peds: `NULL` is `nullptr`, overriding members say `override` in place of `virtual` (the vtables
don't change), typedefs are `using`. Fixes in other folders' headers were dropped. Population's array-size typedef check is a `static_assert`.

**Next.** The remaining folders, then -Wwritable-strings.
