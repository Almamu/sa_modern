# 2026-12-30: cast2, CMatrix's last four casts (#6074)

**Done.** A correction to #6114, the Maths folder's pull request. That pull request said `src/Game/Maths` had 16
C-style pointer casts and was left with none. Four were still there:

```cpp
memcpy((void *)this, (const void *)&m, sizeof(RwMatrix));
```

That line appears twice, in `CMatrix::CopyOnlyMatrix` and `CMatrix::operator=`. They copy the matrix's 16 floats,
which are laid out as an `RwMatrix`, and keep its own RwMatrix pointer and owner flag. The casts to `void *` were
there because `memcpy` over `this` warns for a class with a destructor (`-Wclass-memaccess` and
`-Wnontrivial-memcall`).

Both now copy from the first float to the first float, `memcpy(&xx, &m.xx, sizeof(RwMatrix))`. That is the same
64 bytes at the same address, since `xx` is the class's first member and it has no vtable, and it needs no cast.

I missed the four in #6114 because I didn't count the folder again after the rewrite.

**Checked.** Listed in the pull request: the x86-64 and i386 ports with warnings as errors, `format --check`,
clang-tidy, ctest, `save-roundtrip.py codec` and `codec --ps2` against main's, and the headless pixel compare
against main, through the no-audio wrapper. Every matrix copy goes through this code.
