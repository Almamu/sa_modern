# 2026-12-25: #5854 phase 4, string literals in mod4's folders

**Done.** No string literal reaches a `char *` in mod4's src/Game folders (-Wwritable-strings): the sprite name
tables (sFilename, FrontEndFilenames) and CColAccel's cache name are const, and so are the parameters that only
read their text (CSprite2d::SetTexture, DrawWindow, DisplayHelperText, the radar's blip script names,
CMenuSystem::CreateNewMenu and InsertMenu) and CGridRef::GetAreaName's result. The other areas' literals are their
owners' (mod4a, mod4b); -Wno-writable-strings goes from the warning set once they're done.
