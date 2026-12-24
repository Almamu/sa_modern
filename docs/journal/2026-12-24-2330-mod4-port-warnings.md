# 2026-12-24: #5854 phase 4, port/'s compiler warnings

**Done.** First of the static-analysis pull requests (#5854 phase 4): port/ builds with no warning under the gate's
set (clang 21.1.8, x86-64: -Wall -Wextra -Wimplicit-fallthrough, without -Wmissing-braces, -Wunused-parameter,
-Wmissing-field-initializers and, for now, -Wwritable-strings), the renderer's "-w" units included. Unused locals
and their "no location in the DWARF" notes are gone (calls with effects kept: the render queue's pops,
glCheckFramebufferStatus), the dead morph-target block kept only for the matching build's phi order went, static
prototypes left in headers moved to the unit that defines them, falls through are `[[fallthrough]];`, switches over
part of an enum have `default: break;`, sign comparisons and the RwBool render states cast to the type they were
converted to, and the COM stand-ins that `delete this` are `final`.

**Learned.** The survey (all of src/ and port/): about 1,900 warnings in the gate's set, 39.5k with the noise; MSVC
/W4 9.6k; clang-tidy 28.8k in a broad set (survey and the gate proposed in #5854's phase 4 report).

**Next.** src/'s warnings by area, the clang-tidy findings, then the gate.
