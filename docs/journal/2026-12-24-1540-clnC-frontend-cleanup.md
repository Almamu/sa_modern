# 2026-12-24: #5854 phase 3, FrontEnd's FAKEMATCH forms rewritten (clnC)

**Done.** Every FAKEMATCH tag and "was FAKEMATCH" note in `src/Game/FrontEnd/` (22) is gone: PrintMap's probe call of
CModelInfo::GetModelInfo, its do-while loops for for loops and its redundant brackets (#2970), the 250-line matching
log ahead of it, the save screen's second `found_pack = true`, Frontend_PC.cpp's include read only for its IL
(#4979), and the notes on hud.cpp's and Radar.cpp's accepted forms.

**Decided.** The HUD's bracketed SCALE_HUD_X/Y products are left as they are (the brackets don't change the order
of evaluation, and the macros' own spelling is a header's).
