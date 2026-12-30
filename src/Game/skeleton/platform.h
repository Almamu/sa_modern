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
