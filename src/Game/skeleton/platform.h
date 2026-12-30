// Partial: declarations are added as decompiled units need them.
#pragma once

// RenderWare's skeleton declares its platform layer (defined in
// Game/win/osw.cpp) in a platform.h, as Android's does; that this game has one
// by that name is unconfirmed
#include <rwcore.h>

RwUInt32 psTimer();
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
