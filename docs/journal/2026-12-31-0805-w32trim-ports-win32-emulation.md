# 2026-12-31: the ports' Win32 emulation trimmed: the ps... files and threads on POSIX

**Done.** #6143 left port/linux/platform/win32.cpp (967 lines) and include/windows.h's Win32 subset serving only the
ports. An inventory of every function, type and macro, by grep and by the linker (`nm -u` over every object of the
x86-64 build against what win32.cpp's object defines), found:

- **Nothing used them:** `CoUninitialize`, `GetLocalTime`, `_strdate`, `QueryPerformanceFrequency`,
  `SetThreadPriority` and its priorities, `InterlockedIncrement`/`Decrement` (and windows.h's LP64 overloads),
  `lstrcpyA`/`lstrcatA`/`lstrlenA` and their aliases, the `CreateFile`/`DeleteFile`/`CreateSemaphore`/
  `OutputDebugString` aliases, `FILE_SHARE_WRITE`, `ULARGE_INTEGER`, and osw_linux.cpp's `ClientToScreen`,
  `SetCursorPos` and `ShowCursor`. Removed (first commit).
- **Only osw_linux.cpp's ps... definitions used them** (and win32_handles.cpp, the test): the files (`CreateFileA`,
  `ReadFile`, `SetFilePointer`, `GetFileSize`, `CloseHandle`, `DeleteFileA`, `MoveFileExA`, `GetFileAttributesA`,
  `FindFirstFileA`/`Next`/`Close`), the threads (`CreateThread`, `Resume`/`Suspend`/`TerminateThread`,
  `WaitForSingleObject`), the critical sections, `Sleep`, `GetTickCount` and `QueryPerformanceCounter`. Nothing used
  `WriteFile`, `CreateSemaphoreA`, `ReleaseSemaphore` or `GetLastError`/`SetLastError` but the test.
- **#6143's report was wrong about the rest:** dsound_openal.cpp, rwmbr_os.cpp, discord_presence.cpp and
  RenderQueue.cpp call threads, critical sections, `Sleep`, QPC, `CloseHandle` and `WaitForSingleObject` only in
  their `_WIN32` branches, the Windows exes' real Win32; on Linux and macOS they're pthreads and `clock_gettime`
  already. No object of the port refers to win32.cpp's forms.

The second commit writes the ps... definitions on POSIX, in two units of their own, and removes the rest:

- `platform/ps_files.cpp`: `psFileOpenRead`/`Read`/`Seek`/`GetSize`/`Close` on `open`/`read`/`lseek`/`fstat`, the
  open files listed so a failed open's nullptr or a closed file fails each call as before (#4758); `psFileDelete`,
  `psFileReplace` (`fsync`, then `rename`), `psPathGetType` (`stat`), `psFileFindFirst`/`Next`/`Close` (the
  mask without case, name order without case as NTFS lists a folder, "." and ".."), and `psFileCommit`/`MoveOver`.
  `ResolvePath` (the game's paths without case and with Windows' separators, its cache) and the compat header's
  `fopen`/`chdir`/`mkdir` (MSVC's text mode) moved here from win32.cpp, unchanged.
- `platform/ps_threads.cpp`: `psThreadCreate` (a detached pthread, held until resumed if made suspended),
  `psThreadSuspend`'s cooperative stop at the thread's next `psSleep`, timed waits, `psThreadTerminate`'s cancel, the
  handle and the thread each holding the object; `psMutex...` as recursive pthread mutexes; the hang watchdog's notes.
  win32.cpp's i386 stdcall/cdecl thread start (inline asm) went with it: a `PsThreadFunction` is called as what it is.
- osw_linux.cpp: `psTimer` and the rate trace on the monotonic clock directly, `MessageLoop`'s sleep through `psSleep`.
- win32.cpp keeps what PC's own code that the ports compile as it is calls: `CoInitialize` (the DirectSound device
  units), `MultiByteToWideChar` and `OutputDebugStringA` (osw.cpp's movie player in osw_linux.cpp), and
  `IID_IUnknown`. windows.h keeps the types the shared headers name and those declarations; `CRITICAL_SECTION`,
  `LARGE_INTEGER`, `FILETIME`, `WIN32_FIND_DATAA`, the handles' constants and the rest of the subset are gone.
- tests/win32_handles.cpp is tests/ps_handles.cpp, the same checks on the ps functions (bad files, the threads'
  stacks freed when they end, waits, closes) and new ones: a suspended thread stops at its next `psSleep` and goes on
  when resumed, a search's order and folders, a path found without case.
- port/linux/tools/scene-hook.patch used the port's `GetTickCount` and `Sleep` in Game.cpp: on the ports it now uses
  `psTimer` and `psSleep(0)` (the same clock), on Windows the same calls as before.

**Checked.** Linux x86-64 with warnings as errors, i386 and aarch64 (cross) build; format, clang-tidy (115 units, no
finding), check-system-calls and ctest pass (crash_notice fails on main too in this sandbox: its "Open folder"
check); `codec` and `codec --ps2` are main's. Headless play runs of the hooked x86-64 build (Vulkan, a headless sway,
bwrap with no input devices, audio off), main's and this branch's: the grove scene with the user tracks' automatic
scan (wave files in mixed cases, a subfolder, a symbolic link to a folder, a short track and a text file), a save in
slot 1, the scene's shot, F12's screenshot, the pause menu in and out (sa.ini written); then the save loaded from the
main menu. sa-ufiles.dat, sa-utrax.dat and sa.ini are byte for byte main's, the save differs from main's only in its
time and the streaming block (as two runs of main do), the load reports the same position, clock, day and money, and
the logs say the same. Four scenes' shots (grove, sf-downtown, lv-strip-night, freeway) differ from main's by 323 to
2,297 pixels of 921,600, as much as two runs of main differ from each other (270 to 2,947).

**Next.** Nothing on this: the ports' Win32 is now only what PC's DirectSound and movie code ask for.
