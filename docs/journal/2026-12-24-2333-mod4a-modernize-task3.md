# 2026-12-24: #5854 phase 4, modernize in Task (3/3: TaskGangs to cover)

**Done.** clang-tidy's modernize-use-nullptr, -use-override and -use-using fixes (`--fix`, one unit at a time) in
Task (3/3: TaskGangs to cover): `NULL` is `nullptr`, overriding members say `override` in place of `virtual` (the vtables
don't change), typedefs are `using`. Fixes in other folders' headers were dropped.

**Next.** The remaining folders, then -Wwritable-strings.
