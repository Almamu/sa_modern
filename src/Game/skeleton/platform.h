// Partial: declarations are added as decompiled units need them.
#pragma once

// RenderWare's skeleton declares its platform layer (defined in
// Game/win/osw.cpp) in a platform.h, as Android's does; that this game has one
// by that name is unconfirmed
#include <rwcore.h>

#include "platform_files.h" // psFileCommit, psFileMoveOver (#6143)

RwUInt32 psTimer();

// Ours (#6143): the high-resolution clock, as Windows' QueryPerformanceCounter
// counts it, and its ticks a second, 0 where there's no such clock (Windows'
// QueryPerformanceFrequency failing). osw.cpp's are those calls; the ports'
// (osw_linux.cpp's) count nanoseconds on the monotonic clock
RwInt64 psGetPerformanceCounter();
RwInt64 psGetPerformanceFrequency();

// Ours (#6143): the local date and time, in Windows' SYSTEMTIME's layout, the
// save's timestamp (CSimpleVariablesSaveStructure::m_SaveTime: 16 bytes of
// 16-bit words in PC's saves, SaveLayout.cpp). osw.cpp's is GetLocalTime; the
// ports' is the C library's local time
struct PsLocalTime {
  RwUInt16 wYear;
  RwUInt16 wMonth;     // 1 to 12
  RwUInt16 wDayOfWeek; // 0 Sunday to 6
  RwUInt16 wDay;
  RwUInt16 wHour;
  RwUInt16 wMinute;
  RwUInt16 wSecond;
  RwUInt16 wMilliseconds;
};
void psGetLocalTime(PsLocalTime *time);

RwImage *psGrabScreen(RwCamera *camera);
void psMouseSetVisibility(RwBool visible);
RwBool psSelectDevice();
RwBool psInstallFileSystem();
RwBool psNativeTextureSupport();
RwMemoryFunctions *psGetMemoryFunctions();
RwBool psInitialize();
void psTerminate();

// Ours (#6143): threads and locks, as PC made them with Win32 (CreateThread,
// critical sections). osw.cpp's are those calls; the ports'
// (port/linux/platform/ps_threads.cpp's) are pthreads that behave as they do. A
// thread runs function(data) and its return is the thread's exit code. Opaque:
// a PsThread is the thread's handle, a PsMutex a critical section (a lock its
// holder may take again)
struct PsThread;
struct PsMutex;
using PsThreadFunction = RwUInt32 (*)(void *data);
// psThreadWait's time for a wait until the thread ends (Win32's INFINITE)
#define PS_THREAD_WAIT_FOREVER 0xFFFFFFFFu
// the new thread, held until psThreadResume if suspended; nullptr if none could
// be made
PsThread *psThreadCreate(PsThreadFunction function, void *data,
                         RwBool suspended);
void psThreadResume(PsThread *thread);
// Windows stops the thread where it is; the ports stop it at its next psSleep
void psThreadSuspend(PsThread *thread);
// TRUE once the thread has ended, FALSE if milliseconds passed first; a
// nullptr thread (never made) has nothing to wait for
RwBool psThreadWait(PsThread *thread, RwUInt32 milliseconds);
// the thread stopped (the ports' at its next cancellation point, a file call)
RwBool psThreadTerminate(PsThread *thread);
// the handle let go; the thread runs on, and frees itself when it ends
void psThreadClose(PsThread *thread);
void psSleep(RwUInt32 milliseconds);
PsMutex *psMutexCreate();
void psMutexLock(PsMutex *mutex);
void psMutexUnlock(PsMutex *mutex);
// nullptr (never made) is let be
void psMutexDestroy(PsMutex *mutex);

void psErrorMessage(const RwChar *message);
void psWarningMessage(const RwChar *message);
// Ours (#5711, #5712, #5713): a load error the game can't go on from (a missing
// or unreadable image or TXD). PC hung there; this says what failed, on stderr
// and in an error box, and ends the game. It doesn't return
void psFatalErrorMessage(const RwChar *message);
RwChar psPathGetSeparator();
void psCameraShowRaster(RwCamera *camera);
RwBool psCameraBeginUpdate(RwCamera *pCamera);
RwBool psAlwaysOnTop(RwBool alwaysOnTop);
void psPathnameDestroy(RwChar *buffer);
RwChar *psPathnameCreate(const RwChar *srcBuffer);

// Ours (#6143): files and folders, as PC reached them with Win32 and the CRT
// (CreateFileA, FindFirstFileA, MoveFileExA, _chdir...). osw.cpp's are those
// calls; the ports' (port/linux/platform/ps_files.cpp's and osw_linux.cpp's)
// are POSIX's and the compat header's, which find the game's paths
// (backslashes, any case) as Windows' file system would (ps_files.cpp's
// ResolvePath). Most of the game's
// files are CFileMgr's (Core/FileMgr.h); these are for what it doesn't do
struct PsFile;
struct PsFileFind;
// psFileSeek's whence (Win32's FILE_BEGIN, FILE_CURRENT, FILE_END, which are
// the C library's SEEK_SET, SEEK_CUR and SEEK_END)
#define PS_FILE_BEGIN 0
#define PS_FILE_CURRENT 1
#define PS_FILE_END 2
// psFileSeek's and psFileGetSize's failure (Win32's INVALID_SET_FILE_POINTER
// and INVALID_FILE_SIZE)
#define PS_FILE_INVALID 0xFFFFFFFFu
// PsFileFound's name's size (Win32's MAX_PATH)
#define PS_FILE_NAME_SIZE 260
// a file opened to read, others reading it too (CreateFileA's GENERIC_READ,
// FILE_SHARE_READ, OPEN_EXISTING); nullptr if it can't be
PsFile *psFileOpenRead(const RwChar *path);
// the bytes read (ReadFile's), 0 when it fails
RwUInt32 psFileRead(PsFile *file, void *buffer, RwUInt32 size);
// the new position (SetFilePointer's, 32 bits), or PS_FILE_INVALID
RwUInt32 psFileSeek(PsFile *file, RwInt32 distance, RwInt32 whence);
// the file's size (GetFileSize's, 32 bits), or PS_FILE_INVALID
RwUInt32 psFileGetSize(PsFile *file);
void psFileClose(PsFile *file);
RwBool psFileDelete(const RwChar *path);
// from put in to's place at once, to replaced if it's there, and on the disk
// before this returns (MoveFileExA's MOVEFILE_REPLACE_EXISTING and
// MOVEFILE_WRITE_THROUGH)
RwBool psFileReplace(const RwChar *from, const RwChar *to);
// what's at a path (GetFileAttributesA's FILE_ATTRIBUTE_DIRECTORY); a link
// (the ports' symbolic link) is what it goes to
enum ePsPathType { PS_PATH_NONE, PS_PATH_FILE, PS_PATH_FOLDER };
ePsPathType psPathGetType(const RwChar *path);
// a folder's names matching a mask ("...\User Tracks\*.*"), "." and ".."
// among them as Windows gives them, one by one (FindFirstFileA, FindNextFileA,
// FindClose). The first is put in found; nullptr if there's none
struct PsFileFound {
  RwChar name[PS_FILE_NAME_SIZE];
  RwBool folder;
};
PsFileFind *psFileFindFirst(const RwChar *pattern, PsFileFound *found);
RwBool psFileFindNext(PsFileFind *find, PsFileFound *found);
void psFileFindClose(PsFileFind *find);
// the process's current folder (the CRT's getcwd and chdir); the ports' is the
// game's path of it (platform/paths.cpp's gtasa_getcwd)
RwBool psFolderGetCurrent(RwChar *buffer, RwUInt32 size);
RwBool psFolderSetCurrent(const RwChar *path);
// a new folder (the CRT's _mkdir; the ports' with 0755); FALSE if it couldn't
// be made, as when it's there already
RwBool psFolderCreate(const RwChar *path);

// PC only: the names are the asm's labels
void psWindowSetText(const RwChar *text);
void psMouseSetPos(RwV2d *pos);

// Ours (#6143): whether the game's window is the one the user is in, for input
// read in the background (the pad cheats: the Windows exes' SDL reads the pads
// whatever the focus). osw.cpp's asks GetForegroundWindow; the ports' are
// always TRUE, as their SDL pads are the focused window's
RwBool psWindowIsForeground();
// Ours (#6143): where a shell shortcut (a .lnk) goes, a new[] copy of its
// path, or nullptr. osw.cpp's is the Windows shell's IShellLink; the ports have
// no shortcuts (a symbolic link stands for one, and is followed as a file or
// folder), so theirs is always nullptr
RwChar *psShellLinkGetTarget(const RwChar *shortcut);

// Ours (#6143): what the game's units read from the DirectInput devices
// themselves on PC (CPad's mouse, the controls' defaults, the menus' Start).
// osw.cpp's are those calls; the ports' (osw_linux.cpp's) the same on their
// DirectInput stand-in (platform/dinput_port.cpp). The mouse's movement, wheel
// and buttons since the last read (DIMOUSESTATE2's layout and names, 0x80 a
// button down), FALSE where the read failed
struct PsMouseState {
  RwInt32 lX, lY, lZ;
  RwUInt8 rgbButtons[8];
};
RwBool psMouseGetState(PsMouseState *state);
// the mouse's buttons and axes (its DIDEVCAPS' dwButtons and dwAxes); FALSE
// and 0 with no mouse device
RwBool psMouseGetCaps(RwUInt32 *buttons, RwUInt32 *axes);
// the first pad's buttons and whether it's a game pad (DIDEVCAPS' dwButtons,
// DI8DEVTYPE_GAMEPAD); FALSE with no pad, or when its capabilities couldn't be
// read (the buttons then as DirectInput left them, as PC took them)
RwBool psPadGetCaps(RwUInt32 *buttons, RwBool *gamepad);

// Ours (#6066): what the machine has, for the streaming memory budget
// (Renderer/StreamingBudget.h) and the performance overlay, in bytes; 0 where
// it isn't known. The address space is the process's own, filled only on a
// 32-bit build; processResident is the game's own memory in use (its resident
// set, Windows' working set). Windows' is
// osw.cpp's (GlobalMemoryStatusEx); the ports' are platform/memory_linux.cpp's
// (/proc) and platform/memory_macos.cpp's (the Mach host's statistics). FALSE
// if nothing could be read
struct PsMemoryInfo {
  RwInt64 totalPhysical;
  RwInt64 availablePhysical;
  RwInt64 totalAddress;
  RwInt64 availableAddress;
  RwInt64 processResident;
};
RwBool psGetMemoryInfo(PsMemoryInfo *info);

// Ours (#6143): an environment variable's value, or nullptr if it isn't set.
// For tests and traces only (docs/code-style.md: a player's setting is
// sa.ini's). The CRT's getenv on every platform: osw.cpp's and osw_linux.cpp's
const RwChar *psGetEnvironment(const RwChar *name);
// Ours (#6143): a line for a debugger's output: Windows' OutputDebugString
// (osw.cpp's), the ports' log (osw_linux.cpp's)
void psDebugOutput(const RwChar *text);
// Ours (restart1): the game started again, once it has ended (the platform's
// main calls it last, when the menu's restart question was answered Yes:
// CMenuManager::ms_bRestartAfterQuit): the same executable, command line and
// starting folder, and the start takes the saved choices without the start-up
// window. Windows starts a new process, which waits for this one to end
// (osw.cpp's); Linux and macOS replace this one with it (osw_linux.cpp's).
// FALSE if it couldn't be started
RwBool psRelaunch();
