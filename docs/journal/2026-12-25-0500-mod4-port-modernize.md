# 2026-12-25: #5854 phase 4, port/'s modernize pass

**Done.** clang-tidy's modernize-use-nullptr, modernize-use-override and modernize-use-using applied to port/ (the
units the Linux build compiles and their headers there), exported per unit and applied once with
clang-apply-replacements.

**Learned.** A header reached by two spellings of its path (`../../../rq/es2/RQES2.h` and its normalised form) gets
a unit's fixes twice: six `override override` came out and were taken back. And a Vulkan non-dispatchable handle
is a 64-bit integer on i386 (a pointer on 64-bit), so `NULL` there is `VK_NULL_HANDLE`, not `nullptr`: the i386
build is the one that tells (render_check_vulkan.cpp).
