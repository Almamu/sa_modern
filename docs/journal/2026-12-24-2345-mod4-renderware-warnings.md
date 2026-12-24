# 2026-12-24: #5854 phase 4, src/RenderWare's compiler warnings

**Done.** src/RenderWare builds with no warning under the gate's clang set (x86-64). The 90 files' `rcsid` strings
(and `_rwBuildDateTime`), kept only so the matching exe's .rdata held their bytes, and their notes, are gone. The
byte-order macros (`RwMemNative32` and the others, no-ops on PC's byte order) are void expressions, as every call is
a statement. Unused locals went (their calls kept), and cl's `auto_inline` pragmas, which clang doesn't know. A case
that falls into the next is `RW_FALLTHROUGH` (rwplcore.h: clang's and gcc's attribute; C has no `[[fallthrough]]`
before C23). Three functions called through a cast to another function type have wrappers of the right type:
RwTexDictionaryDestroy's RwTextureDestroy (the walk goes on while it returns non-NULL, as TRUE did), uvanim's
dictionary write (RtAnimAnimationStreamWrite returns RwBool; RtDictEntryStreamWriteCallBack's ignored `const` on its
return type went) and the file system's ftell (long to RenderWare's int, the truncation the cast's call did). The
texture lookup's test of an array's address (always true) is written as such.

**Next.** src/Game's areas (mod4a, mod4b and mod4), the clang-tidy findings, then the gate.
