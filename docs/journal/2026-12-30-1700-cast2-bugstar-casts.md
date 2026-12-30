# 2026-12-30: cast2, src/Game/Bugstar without C-style pointer casts (#6074)

**Done.** This is the Bugstar folder (the bug reporter's client) of #6074. It had 6 C-style pointer casts, and now
has none.

- **Proper types:** `CBug::SetField` and `AppendData` take their data as `const void *`. They only copy it, so the
  three setters pass their `const char *` text with no cast.
- **Named casts left:** 3 `static_cast`, buffers held as `void *` and deleted as the `char` arrays they were
  allocated as. The received block's keeps PC's scalar `delete` of its array, which the code already notes as an
  original bug.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy over the folder, ctest, `save-roundtrip.py codec` and `codec --ps2` against main's, and the headless
pixel compare against main, through the no-audio wrapper.
