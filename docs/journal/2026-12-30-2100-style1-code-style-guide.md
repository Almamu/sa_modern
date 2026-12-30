# 2026-12-30: style1, docs/code-style.md

**Done.** A code-style guide for `src/` and `port/` (the user's request: "a code-style guide that everyone must follow
regarding class naming, how and where to create variables, etc."), linked from CONTRIBUTING.md's Rules and its Code
style section. It covers what clang-format and clang-tidy can't: class and type names (`C`, the `_c` subsystems),
member and variable names, the game's integer and bool types, where state lives (no new loose globals, settings
through sa.ini, counters in their subsystem's class), methods, inlines in their own header, no system calls outside
the platform layer, casts (#6074's helpers and exceptions), fix and naming comments, times (docs/timers.md) and
includes.

Every rule describes a form the code already uses, with a file and line from `src/Game`. Where the code is mixed, the
counts were measured with grep over `src/Game` and the dominant form, or the subsystem's, was chosen:

- members: 2,336 of 3,955 `m_` names and 422 of 650 `ms_` names have a type letter; the `_c` subsystems' members
  don't (23 of 296);
- new static members take `ms_` (761 declarations, against 532 `m_s`/`m_` ones);
- locals and parameters: pointers take `p` (92% of the parameters, 90% of the locals); other locals are plain
  camelCase (about 4,000), against 3,250 with a type letter and 2,400 in PascalCase;
- integer types: both of dma.h's families are the original's (Android's dma.h has both); lower case is the larger
  (about 13,400 uses against 10,400) and is chosen for new files, an existing file keeps its own; Audio, Control and
  Text use the capitalised family;
- `bool` (7,110 lines) for new locals, parameters and returns, `bool8` (2,400 with `Bool8`) for layout bytes;
- file-scope helpers: the guide asks for private static members; `src/Game` has 454 file-scope `static` functions
  and 1,171 file-scope `static` variables, mostly PC's;
- 27 files of `src/Game` outside `win/` include `<windows.h>`: they stay, served by the ports' Win32 subset; new code
  goes through `skeleton/platform.h`.

**Decided.** The pull request is a draft: the user reviews the rules, and the choices above, before it lands.

**Checked.** Documentation only: no build. Line lengths kept at 120, as the other docs (the helper table's rows
aside).
