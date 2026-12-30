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
