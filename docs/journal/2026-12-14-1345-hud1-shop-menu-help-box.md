# 2026-12-14: a script menu's help box stays with the menu at any HUD Scale and Aspect (hud1, #5554 follow-up)

The user, on main b20e13829 (#5687 merged): "on a scaled hud the menu options in a clothes shop do not look right".

**Cause.** #5687 draws the scripts' menus (`CMenuSystem`: their boxes, titles, rows, columns, highlight and prices) in
the plain 4:3 box at PC's size, all alike, but the help box at HUD Scale from the top left, and with HUD Aspect
Widescreen at the screen's own left edge. The shops lay their menus out against the help box: clothes.sc's
`CREATE_MENU CLOTCHO 29.0 95.0 93.0 2` (the cost box, under the help box) and `29.0 145.0 186.0 1` (the list), the
barber's, the tattoo parlour's, Ammu-Nation's, the mod shops', the wardrobe's and the gyms' the same at x 29 to 31. So at
150% the help box covered the cost box and the list's top, at 50-70% it left a gap, and with Widescreen it stepped to
the left of the menus.

**Fix** (`CHud::Draw`): while a script menu is up (`CMenuSystem::NumMenusInUse()`), the help box is drawn as the menus
are, in the plain 4:3 box at PC's size; otherwise as before, at HUD Scale and Aspect. The menus stay unscaled rather
than all scaling together: a list of 12 rows from y 145 at 150% would run off the screen's bottom, and unscaled they're
PC's layout exactly. The shops hide the radar themselves (DISPLAY_RADAR FALSE), so nothing else meets them.

**Checked** (x86-64 Linux port, headless, isolated; a test hook, not committed, puts up clothes.sc's two menus at
CREATE_MENU's places with a help box): before (main) and after at HUD Scale 50, 100 and 150%, HUD Aspect 4:3 and
Widescreen, 1280x720 and 1024x768, English and Spanish. After, the help box, the cost box and the list sit as at 100% at
every scale and aspect; at 100% / 4:3 the frame is main's.
