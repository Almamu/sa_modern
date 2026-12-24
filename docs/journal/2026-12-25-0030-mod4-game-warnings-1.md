# 2026-12-25: #5854 phase 4, compiler warnings in Renderer, FrontEnd, Collision and the small folders

**Done.** mod4's share of src/Game (skeleton, Renderer, FrontEnd, Collision, SaveLoad, Text, RwStuff, Pipes,
Maths, Clothes, win, jpeg, Templates) builds with no warning under the gate's clang set (x86-64; i386 builds, the
save round trip passes). Unused locals and statics went with their "libGTASA's DWARF" notes (calls with effects
kept: the random numbers birds.cpp and watercannon.cpp draw, RwTextureSetAddressingV, the cache writes), the dead
key tables of skeleton.cpp (RsKeyFromScanCode, called by nothing, whose bytes cut each key code to its low byte) and
SETTINGS_FILE_VERSION, sign comparisons and int-to-pointer casts got the casts of the conversions they made, `&`
and `&&` mixed with `|` and `||` got parentheses (same precedence), constructors' initialisers are in member order
(all constants), Frontend.cpp's block-scope function declarations moved to file scope, falls through are
`[[fallthrough]];`, and copy constructors are declared where a user-written assignment made the implicit ones
deprecated.

Behaviour changes (no visible effect):
- CStreaming::FinishLoadingLargeFile's result starts false: for a file that's neither a model nor a texture
  dictionary PC read it uninitialised (only those two are loaded in two parts, so the path isn't taken).
- CreateTxdImageForVideoCard no longer makes its two allocations, which nothing used or freed (a leak of about 60 KB).
- COctTree's destructor is virtual: the tree deletes its children through COctTree pointers and COctTreeBase derives
  from it (the children are all plain COctTrees, so the same destructor runs).

**Next.** clang-tidy's findings in the same folders, then the mechanical modernize pass.
