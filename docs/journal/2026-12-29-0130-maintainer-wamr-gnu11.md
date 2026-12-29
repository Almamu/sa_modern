# 2026-12-29: #6011, gtasamf's WAMR builds with GCC 15

**Done** (maintainer): gtasamf (thirdparty/gtasamf) moves to 4eee2ae, which builds its vendored WAMR runtime as
gnu11 (Almamu/gtasa-multiplatform-modding#15). Reported in #6011 on Arch Linux: `invokeNative_general.c` failed with
"too many arguments to function 'native_code'".

**Learned**: WAMR is C99 and calls `void (*native_code)()` with arguments. C23, GCC 15's default C standard, reads
`()` as no parameters, so the calls are errors. Our CI and nix builds use Clang, whose default is still C17, which is
why it didn't show here. With GCC 15 on the file: 20 errors by default, none with `-std=gnu11`.
