// Partial: declarations are added as decompiled units need them.
#pragma once

// RenderWare's skeleton declares its platform layer (defined in
// Game/win/osw.cpp) in a platform.h, as Android's does; that this game has one
// by that name is unconfirmed
#include <rwcore.h>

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
// critical sections). osw.cpp's are those calls; the ports' (osw_linux.cpp's)
// are win32.cpp's pthread forms of them. A thread runs function(data) and its
// return is the thread's exit code. Opaque: a PsThread is the thread's handle,
// a PsMutex a critical section (a lock its holder may take again)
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
// PC only: the names are the asm's labels
void psWindowSetText(const RwChar *text);
void psMouseSetPos(RwV2d *pos);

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
