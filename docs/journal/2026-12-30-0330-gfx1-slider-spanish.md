# 2026-12-30: the Draw Distance slider clear of the Spanish row name (gfx1, #6026)

**Done.** The View Distance page's Draw Distance slider starts at x 448, where it started at 432, and is 152 long with
24 segments (it was 168 with 27): 1.52 times PC's, where it was 1.68. Its steps are unchanged (0.05 past 1.8).

**Found** in the check after #6081 added Streaming Memory to the page, which still fits in both menu styles and every
language. Spanish's "DISTANCIA DE DIBUJADO" ended at about x 429, so the slider's first short segments read as an
ellipsis on the end of the name, in both styles.

**Checked.** Linux x86-64, Vulkan, 1920x1080, headless with audio off: the page in both styles in all five languages
(a scratch hook opens it, never committed).
