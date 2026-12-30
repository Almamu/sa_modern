# 2026-12-30: us6144, Core/UserSettings into CUserSettings

**Done.** Core/UserSettings' free functions and tables (`UserSettingsGetNamed`, `UserSettingsSetNamed`,
`UserSettingsGet`, `UserSettings()`, `UserSettingsKeys`, `MenuSettingsRead`, `GraphicsQualityRead`, `FormatBindings`,
`ReadSetFile`, `LegacySettingsRead` and the rest) are static members of a new class, `CUserSettings`
(Core/UserSettings.h), and every caller uses them there (#6144). The file-scope state (`loaded`, `changed`,
`saidUnwritable`) is `ms_bLoaded`, `ms_bChanged` and `ms_bSaidUnwritable`; the file's helpers (`SameText`, `ParseInt`,
`ReadInt`, the bindings' names, the file reads) are private static members, and the two types only they use
(`NamedKey`, `SetFileReader`) are private nested ones. `CIniDocument` is a friend, for the text helpers and the keys'
order. The constant tables (`LanguageNames`, `SpecialKeyNames`, ...) stay file-scope constants of the `.cpp`. The
guide's sentence naming UserSettings as an exception is gone, and its "New settings go through sa.ini" steps name
`CUserSettings::ms_aKeys`, `ms_aNamedKeys`, `GetNamed` and `SetNamed`.

**Decided.** The owner is a new `CUserSettings`, not `CMenuSettings`: `CMenuSettings` is a value record of the menu's
26 settings (gta_sa.set's), filled and written by Frontend_PC.cpp, while most of the unit is about the file as a
whole (its sections and keys, the document and its saving, the named settings of the builds and the ports, the
controls' text, the graphics' split and the import from gta_sa.set and the registry). `CMenuSettings`,
`CGraphicsQuality`, `CSetFile` and `CLegacySetting` stay plain value structs. The unit still includes no game header
and keeps the C++ library's types (the guide's exception for units tested alone), and `ctest -R user_settings` builds
it alone as before. Its file reads and writes (`fopen`, `rename`, `MoveFileExA`, `fsync`) are left as they were:
CFileMgr and the platform layer are game headers, which the unit can't include; a `ps...` function for an atomic file
write is #6143's to add.

**Checked.** A scratch round-trip harness built twice, against main's UserSettings.cpp and against this one, on the
same sa.ini inputs (none, so the import; a full file; one with a junk line, a value out of range, an unknown section,
an old StreamingMemoryMB and comments of its own; bindings with errors; a file with a NUL; an empty file): every value
read and every sa.ini written were byte-identical. A headless start (sway, bwrap, scratch HOME, XDG and
GTASA_USER_DIR, no input devices, audio off) with a settings menu change (Audio's Radio volume, three steps down) and
the menu's Quit Game, on main's build and on this one, from the same sa.ini: the two files written were the same but
for `RadioStation`, which main's build itself writes differently from one run to the next (9, then 5, in two runs of
the same steps; this build 12). x86-64 with warnings as errors, i386, format, tidy and ctest (crash_notice fails in
this sandbox on main's build too: its PATH has no `mv`); the Windows units through the mingw syntax check (x86-64 and
i686); `tools/save-roundtrip.py codec` and `codec --ps2` the same as main's.
