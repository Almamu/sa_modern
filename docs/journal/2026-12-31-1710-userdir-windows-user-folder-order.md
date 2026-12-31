# 2026-12-31: #6217, the Windows user folder: the registry's, the game's data, Documents, %LOCALAPPDATA%; the others copied in; caches in it

A follow-up of #4427's wdatA (2026-12-07), which is closed. userdir.

**Asked (the user, through the coordinator)**
- The order, at least for writing: "The registry takes preference, if not, the game's folder. If that is not writable
  or goes into the VirtualStore then the other two options."
- Reading: "reading should happen on all four so we can consolidate all the settings into the right folder."
- "shader cache should go to the same place."

**Done**
- `InitUserDirectories` (osw.cpp, PC's) now has `CUserFolder` (new `src/Game/win/UserFolder.cpp`, Windows only, listed
  in `port/linux/platform-units.cmake` and ide/vs2025's project) choose once, among: the registry's "Shell
  Folders\Personal" (PC's), the game's `data` (by its full name from `GetModuleFileNameA`'s folder, no longer the
  current folder's), the shell's `CSIDL_PERSONAL` and `CSIDL_LOCAL_APPDATA`. The first where the user folder can be made
  and `gta_sa.wtest` written is taken. The message box when none can be is as before; the folder it gives is the first
  documents one.
- **The VirtualStore.** Our exes can't be virtualised as they ship: the x64 exe never is, and `link /MANIFEST:EMBED`
  (tools/windows.py) and Visual Studio both embed the default UAC part, asInvoker, beside `gta_sa.manifest`'s code page
  and DPI parts. The check is there anyway, for a stripped manifest or compatibility settings: the token's
  `TokenVirtualizationEnabled` first (one call, off for us), and only when it's on, the write test's file looked for in
  `%LOCALAPPDATA%\VirtualStore\<path without its drive>` while it's still open. That's Windows' documented rule for where
  the write goes; a `FindFirstFile` listing of the real folder can't tell, since a virtualised process sees the
  VirtualStore merged into it.
- **Copying from the other three** (`CUserFolder::BringOver`), never moving, overwriting or deleting: `sa.ini` when the
  chosen folder has none (first found, in the order above), else with none anywhere the first `gta_sa.set` (for #5664's
  import); the saves (free name kept, same name and same bytes skipped, another save under a taken name to the lowest
  free number, #5738 has no limit); `replay.rep` if missing; `Gallery`, `Screenshots`, `User Tracks` (15 deep, as the
  scan) and `vector` by name, a clash with other bytes copied as `<name> (2).<ext>`. Sizes before bytes.
- **A record, beyond the brief's rules.** Skipping identical files alone isn't enough for "a later start mustn't keep
  re-copying": a save copied in and then saved over differs from its original again, and would come back at the next
  start as a new save; a photo copied in and deleted would reappear. So `imported.txt` in the chosen folder lists each
  original copied (or found there already) by size, last write and path, and those are skipped. An original that
  changes later (PC 1.0 still writing to the old folder) is brought again, as a new file.
- **The caches** (`PortCacheDirectory`, port/windows/renderer/window_win32.cpp): `InitUserDirectories()` + `\cache`
  (`$GTASA_USER_DIR\cache` still first), was `%LOCALAPPDATA%\gtasa-pc`, which is left there: Vulkan's SPIR-V and
  pipeline cache, Direct3D 12's `d3d12\pipelines.bin` and `pipelines.txt`, GL's program binaries are made again.
- `C_PcSave::SaveFileSlot` is public, for the saves' names.
- `port/linux/tools/scene-hook.patch`'s `$GTASA_SCENE_USERDIR` hunk moved onto the new `InitUserDirectories` (same
  variable, same effect: the run's own folder, nothing copied into it; the caches follow it to its `cache\`).
- Docs: README's "Windows: the user files", quickstart's and settings.md's tables, linux-port.md's packaging paragraph,
  its file table and its Windows paragraph, direct3d.md's pipeline cache, platform.h's comment.

**Checked**
- A MinGW (x64) probe of osw.cpp's `InitUserDirectories` and `CreateDirectoryIfMissing` as they are and `UserFolder.cpp`,
  with a stub log and message box, under Wine 11.0 in a private prefix (its own registry, Documents and LocalAppData;
  `data` made read-only with Unix permissions). The same cases with origin/main's function:

  | case | origin/main | this branch |
  |---|---|---|
  | A: no "Personal", game folder writable | the shell's Documents | `<game>\data` |
  | B: no "Personal", `data` read-only | the shell's Documents | the shell's Documents |
  | C: "Personal" present | the registry's Documents | the same |
  | D: Documents sf1, sf2; `data` sf1 (other), sf2 (same), sf3; sa.ini only in LocalAppData; a photo clash; a track | Documents, nothing else seen | Documents, plus sf3 (data's sf1), sf4 (data's sf3), sa.ini, `gallery2.jpg`, `gallery1 (2).jpg`, `User Tracks\album\track.mp3`; originals untouched |
  | E: D's second start | | nothing copied |
  | F: the copied sf3 saved over and sa.ini deleted, third start | | nothing copied |
  | G: no sa.ini anywhere, gta_sa.set in `data` | | gta_sa.set copied |
  | H: nothing writable | message box, Documents given | the same |

- **The VirtualStore, on the user's Windows 11 laptop.** A 32-bit cl build with `/MANIFEST:NO` of `UserFolder.cpp`
  and a probe calling `CUserFolder::Choose` over `[<exe folder>\data, C:\gtasa-test\userdir\docs]` (never the real
  Documents) ran as a limited-token scheduled task. From a folder in C:\gtasa-test: `TokenVirtualizationEnabled` 1,
  `data` taken. From a temporary `C:\Program Files (x86)\gtasa-userdir-probe`: `TokenVirtualizationEnabled` 1, the
  plain write test passed (the file went to `%LOCALAPPDATA%\VirtualStore\Program Files (x86)\gtasa-userdir-probe\data`),
  and the check refused `data` and took the next candidate. The folder, its VirtualStore copy and the task were deleted.
- The first probe run found `User Tracks\album` not copied (error 3): `BringOver` runs before `InitUserDirectories`
  makes the user folder's own `User Tracks`. `BringFolder` now makes its target first.
- `tools/format.py --check`, `tools/check-system-calls.py`, the Linux x86-64 port with `-DGTASA_PORT_WERROR=ON`.
  Windows x86 and x64: `gates`.

**Not done**
- No HUD notice: the pattern (`FES_MMS`, the missing-mods help message) needs a new text key in sa_data_files' five
  languages, a pull request there first. The log says what came from where (`user folder: brought over ...`), which
  `gta_sa.log` keeps with `[Game] LogFile=1`.
- A PC 1.0 player whose saves went into the VirtualStore (no "Personal", the game in Program Files) has them in
  `%LOCALAPPDATA%\VirtualStore\...\data`, which our asInvoker exes don't see and BringOver doesn't read.
- `gtasamf\` isn't copied: gtasamf ignores the user folder on Windows (its logs go beside the exe).
