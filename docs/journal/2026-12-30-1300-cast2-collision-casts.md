# 2026-12-30: cast2, src/Game/Collision without C-style pointer casts (#6074)

**Done.** This is the Collision folder of #6074. `src/Game/Collision` had 57 C-style pointer casts, and now has none.

- **No cast left:**
  - `CColStore`'s loading message passes `"LOADCOL"` to `MessageScreen`, which takes a `const char *`. The
    `(char *)` was never needed. The counter didn't see that one, a cast of a string literal; main has 19 more
    `(char *)"..."` in other folders.
  - `CBoundingBox` is `CColModel`'s base, so the accelerator cache writes a model's bounds through
    `static_cast<CBoundingBox &>(*pColModel)`, the upcast it is, not a pointer cast.
  - The typed REGREF (cast1's) for the camera's invisible entities.
- **Helpers:** `AsAutomobile` and `AsBike` after the vehicle-type tests of the camera's vehicle collision, and
  `AsTask<CTaskComplexEnterCar>`.
- **Named casts left:**
  - **24 `static_cast`:**
    - `CMemoryMgr::Malloc`;
    - the col store's `void *` callback data;
    - the sector lists' entities;
    - the camera's vehicle and ped from the entity it is testing, which PC doesn't test either;
    - the pool's `void *`.
  - **29 `reinterpret_cast`:**
    - the collision data's single allocation, cut into its arrays by byte offset;
    - the sections that sit in front of the triangle array;
    - the link pointer kept after the triangle planes;
    - the accelerator cache's `CFileMgr::Write`s;
    - the collision plugin's scratch buffer;
    - the line-box test's outcode, which reads the difference vectors' floats as bits.

**The script.** Collision is where cast2 found a bug in its own copy of cast1's rewriter.
`CCollisionData::CalculateTrianglePlanes` has a `// comment` inside a Malloc call's arguments. The bracket matcher
didn't skip comments, so it ran on through about a hundred lines. The rewrite then joined the operand's lines, and
the comment swallowed the code after it. Nothing of the kind reached a pull request: the four before this one built,
and formatted, cleanly. Now:

- the matcher skips `//` and `/* */` comments;
- an operand that holds a comment keeps its lines.

The fixed script is `~/.cache/gtasa-maintainer/cast2-scripts/castws.py`.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy over the folder (11 units), ctest, `save-roundtrip.py codec` and `codec --ps2` against main's, and the
headless pixel compare against main, through the no-audio wrapper.
