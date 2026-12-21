# 2026-12-21: CMenuManager's placeholder names from gtasa-windows-matching (names1, group A of #5752)

## Done

- Ported group A of gtasa-windows-matching's placeholder renames (its `names/placeholders` branch, 1dc989de0; the table
  is its journal entry 2026-12-21-1159-names-placeholder-inventory) into sa_modern by identifier: CMenuManager's
  `m_fieldN` members, `IsField5cSet` and sMenuEntry's `m_Unknown10`/`m_Unknown11`, with upstream's
  `real name unknown: ... (was <old>)` comments.
- sa_modern's own users of them were renamed too: the PS2 menu style (Frontend_PS2.cpp, its tables included), the save
  list (#5738), UserSettings.h's comments, the Linux port's osw_linux.cpp and discord_presence.cpp, PadDevices.cpp and
  the scene hook (port/linux/tools/scene-hook.patch, which still applies).

## Decided

- sMenuEntry loses its two unused bytes as upstream did (`m_Unknown11`, `m_Unknown10[1]`): the compiler's alignment
  puts the same bytes there, so the table's layout is unchanged; every table (PC's and the PS2 style's) is written with
  seven values per entry.
- Nothing skipped: every name of the group exists here, and sa_modern hadn't renamed any of them differently.
- The generic names (`m_field0`, `m_field4`, `m_field24`) were renamed only on CMenuManager (FrontEndMenuManager. and
  the menu's own units), not on psGlobalType or CGamma, whose names are group B's.

## Next

- Groups B-G, then the empty functions and the padding (#5752).
