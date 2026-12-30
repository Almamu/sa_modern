// Partial: declarations are added as decompiled units need them.
#pragma once

// for gtaTranslateShiftKey's RsKeyCodes
#include "../skeleton/skeleton.h"

// PC only, not in Android's source: the name is the asm's label at 0x746070
bool isForegroundWindow();

// PC only, not in Android: the names are the asm's labels
class CGamma {
public:
  // real names unknown for the four: named from their use in CGamma::init and
  // CGamma::setGamma
  int32 m_bCanSetGamma;  // 0x0: whether the device can do it (was m_field0)
  float m_fInitialGamma; // 0x4: init sets it to 0.5, and nothing reads it (was
                         // m_field4)
  float m_fCurrentGamma; // 0x8: the last gamma set (was m_field8)
  float m_fRequestedGamma; // 0xc: the last gamma asked for (was m_fieldc)
  // nothing in it, but gamma's initialiser (855fc0) hands atexit a bare ret
  // (856c80), which only a destructor gives
  CGamma();
  ~CGamma();
  void init();
  void setGamma(float fGamma, bool bApply);
};
extern CGamma gamma;

// osw.cpp's globals that other units read (PsGlobal and AllValidWinJoys are in
// win.h, with their types)
extern bool8 bGammaSaved; // whether savedGamma holds the ramp in use before the
                          // game changed it
// libGTASA's int PC_Scratch[16384]; PC's is 16384 bytes (osw.cpp)
extern int32 PC_Scratch[4096];
extern "C" struct _D3DGAMMARAMP savedGamma; // a D3DGAMMARAMP (d3d9types.h)
extern uint32 gGameState;                   // GameState.h's values

// osw.cpp's (osw_linux.cpp's) settings by the registry's names, on sa.ini
// (#5664): a number setting, false and 0 if there's none (a REG_SZ or a
// REG_DWORD); a text setting, size - 1 characters at most and a 0, false if
// there's none (ReadRegistryValue's); and a value written (0, PC's
// ERROR_SUCCESS: PC's returned a LONG). Declared here for the game's units
// (#6143), which declared them themselves
bool ReadRegistryNumber(const char *name, int32 *value);
bool ReadRegistryText(const char *name, char *value, uint32 size);
int32 WriteRegistryString(const char *name, const char *value);

// osw.cpp's functions that other units call. PC only, not in Android's source:
// the names are the asm's labels. DirectInput's types aren't needed here: an
// HRESULT is a long
char *InitUserDirectories();
// it only jumps to RwEngineGetNumVideoModes
RwInt32 j__RwEngineGetNumVideoModes();
extern "C" char **GetVideoModeStringArray_();
extern "C" void CSettings__SetCurrentVideoMode(RwInt32 Mode);
RwUInt8 isCurrentModeFullscreen();
bool IsForeground();
// pumps the window's messages
void MessageLoop();
long DInput_InitMouseDevice(bool exclusive); // an HRESULT
int CapturePad(unsigned int padID);
long DInput8_GetMouseState(
    struct _DIMOUSESTATE2 *state); // an HRESULT; state is a DIMOUSESTATE2
void DIReleaseMouse();
char *getDvdGamePath();
extern "C" void gtaTranslateShiftKey(RsKeyCodes *ck, int down);

// The pads, around PC's DirectInput devices: osw.cpp's (osw_linux.cpp's on the
// ports) and PadDevices.cpp's, which the Windows exes and the ports share
// (#4427, pad1). nPadsEnumerated was diPadEnum's static (c92468); a hot-plug's
// enumeration starts it again from 0
extern RwInt32 nPadsEnumerated; // real name unknown: named from its use in
                                // diPadEnum (was unk_c92468)
void diPadInit();
// DirectInput's state of a pad into the game's copy of it (#6143,
// PadDevices.cpp): CControllerConfigManager's m_OldJoyState and m_NewJoyState
// are CJoyState, DIJOYSTATE2's layout
struct CJoyState;
struct DIJOYSTATE2;
void CopyJoyState(CJoyState *pTo, const DIJOYSTATE2 *pFrom);
// a pad plugged in or unplugged (SDL's hot-plug): the pads found again, the
// saved joypad bindings put back
void ReenumeratePads();
// CPad's shake on the pads' motors, once a frame (CPad::UpdatePads)
void ProcessPadShake();
// The two players' pads (#5954, PadDevices.cpp): the pad (diPadEnum's 0 or 1)
// CPad 0 reads for the first player, -1 for none (the keyboard and the mouse
// alone: the second player has the only pad), and the second player's, -1
// outside a two-player game; and the second player's start and pad, read into
// CPad 1 once a frame
int PlayerOnePad();
int PlayerTwoPad();
void CapturePlayerTwoPad();
