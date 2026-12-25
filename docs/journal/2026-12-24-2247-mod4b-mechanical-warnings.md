# 2026-12-24: fall-throughs, switches, sign compares and the like in Core, Control, Vehicles and Audio (mod4b, #5854 phase 4)

**Done.** These clang warnings are gone from `src/Game/{Core,Control,Vehicles,Audio}/` (x86-64 build with the
phase-4 warning set), all without a change in behaviour:

- `-Wimplicit-fallthrough`: `[[fallthrough]];` at each intended fall-through (a `// fall through` comment became the
  attribute); the `case X:;` labels with a stray empty statement lost the `;` instead.
- `-Wswitch`: `default: break;` where a switch on an enum leaves values out.
- `-Wsign-compare`: a cast of the signed side to the unsigned type, the conversion that was already happening
  (`(size_t)` against `sizeof` expressions, so it is exact on i386 and x86-64 alike). `CPools::CheckBuildingAtomics`'s
  loop is left for #5896, which removes it.
- `-Wlogical-op-parentheses`: explicit parentheses round each `&&` inside `||`, as C++ already groups them.
- `-Wint-to-void-pointer-cast`: `(void *)(intptr_t)` / `(void *)(uintptr_t)` for the render-state and callback
  arguments, by the value's signedness.
- `-Wreorder-ctor`: `CAEDataStream`'s and `CAEStreamingChannel`'s initialiser lists in declaration order (none reads
  another member).
- `-Wunknown-pragmas`: MSVC's `#pragma optimize` and `#pragma warning` under `#ifdef _MSC_VER`.

**PC quirk kept, issue #5898:** the bike's wheelie and stoppie records test `wheel A down || (wheel B down && no
crash)`, where Android has `(A || B) && no crash`: with the first wheel down a crash doesn't end the record. PC's
grouping is written out with parentheses and a comment pointing to the issue.

**Next.** The area's remaining warnings (the uninitialised reads, `'HL'` multi-character compares, out-of-range
compares, non-virtual deletes), then clang-tidy.
