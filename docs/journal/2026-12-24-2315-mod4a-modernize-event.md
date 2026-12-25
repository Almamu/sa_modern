# 2026-12-25: #5854 phase 4, modernize in Event and EventHandler

**Done.** clang-tidy's modernize-use-nullptr, -use-override and -use-using fixes (`--fix`, one unit at a time) in
src/Game/Event and src/Game/EventHandler: `NULL` is `nullptr`, overriding members say `override` in place of
`virtual` (the vtables don't change), typedefs are `using`. The fixes the run made in headers of other folders were
dropped; each folder's pull request takes its own.

Also: #5902's `final` on CAnimBlendStaticAssociation made clang warn that its virtual destructor is unnecessary
(-Wunnecessary-virtual-specifier), and the destructor has to stay for the vtable. The class isn't `final` any more;
AnimBlendAssocGroup.cpp's indexing of its array is under a NOLINTBEGIN/END with the reason.

**Next.** The same for Peds, the small folders and Task.
