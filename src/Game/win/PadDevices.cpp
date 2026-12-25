// What the Windows exes and the Linux and macOS ports share around PC's pad
// devices (#4427, pad1), on SDL2's game controllers
// (port/linux/platform/pads.h): finding the pads again when one is plugged in
// or unplugged, and playing CPad's shake on the pad's motors. Neither is PC's:
// PC finds its pads once, in WinMain, and never plays the shake.
#include "../../../port/linux/platform/pads.h"
#include "../Control/gamelogic.h"
#include "../Core/FileMgr.h"
#include "../Core/Pad.h"
#include "../Core/controllerconfig.h"
#include "../FrontEnd/Frontend.h"
#include "../skeleton/skeleton.h"
#include "osw.h"
#include "win.h"

#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include <math.h>
#include <stdio.h>
#include <string.h>

#define PSDINPUT ((LPDIRECTINPUT8A)PSGLOBAL(pDirectInput))

// ---- hot-plug (#4641; the ports' first, the Windows exes' since pad1) ----

// What WinMain does after diPadInit, for the joypad's bindings: sa.ini's
// (#5664; gta_sa.set's before), as LoadSavedControls reads them. Only the
// JOY_STICK column is taken from the file (the keys and the mouse stay as they
// are now); a file with no joypad binding at all (saved while no pad was
// plugged in) leaves InitDefaultControlConfigJoyPad's defaults.
static void ReloadSavedPadBindings() {
  static CControllerConfig now[NUM_OF_CONTROLLER_ACTIONS][MAX_WAYS_OF_CONTROL];
  memcpy(now, ControlsManager.ConfigurationForAction, sizeof(now));

  bool loaded =
      ReadBindingsFromUserSettings(ControlsManager.ConfigurationForAction) > 0;

  int saved = 0;
  for (int action = 0; action < NUM_OF_CONTROLLER_ACTIONS; action++) {
    if (ControlsManager.ConfigurationForAction[action][JOY_STICK]
            .m_uiActionInitiator != NO_JOYBUTTONS)
      saved++;
  }
  if (!loaded || !saved) {
    memcpy(ControlsManager.ConfigurationForAction, now, sizeof(now));
  } else {
    for (int action = 0; action < NUM_OF_CONTROLLER_ACTIONS; action++) {
      for (int type = KEYBOARD; type < MAX_WAYS_OF_CONTROL; type++) {
        if (type != JOY_STICK)
          ControlsManager.ConfigurationForAction[action][type] =
              now[action][type];
      }
    }
  }
  PortLogInfo("pads: %s\n", saved && loaded
                                ? "the joypad bindings saved in sa.ini"
                                : "the default joypad bindings");
}

void ReenumeratePads() {
  if (!PSDINPUT)
    return;
  LPDIRECTINPUTDEVICE8A *slots[] = {
      (LPDIRECTINPUTDEVICE8A *)&PSGLOBAL(pJoy1Device),
      (LPDIRECTINPUTDEVICE8A *)&PSGLOBAL(pJoy2Device)};
  for (int i = 0; i < 2; i++) {
    if (*slots[i]) {
      (*slots[i])->Unacquire();
      (*slots[i])->Release();
      *slots[i] = nullptr;
    }
  }
  nPadsEnumerated = 0;
  diPadInit();
  ReloadSavedPadBindings();

  // nothing held over from a pad that's gone: its buttons as released, its POV
  // centred
  memset(&ControlsManager.m_OldJoyState, 0,
         sizeof(ControlsManager.m_OldJoyState));
  memset(&ControlsManager.m_NewJoyState, 0,
         sizeof(ControlsManager.m_NewJoyState));
  for (int i = 0; i < 4; i++)
    ControlsManager.m_OldJoyState.rgdwPOV[i] =
        ControlsManager.m_NewJoyState.rgdwPOV[i] = 0xffffffff;
  CPad::GetPad(0)->Clear(false, true);
  CPad::GetPad(1)->Clear(false, true);
  PortLogInfo("pads: %d attached\n", (PSGLOBAL(pJoy1Device) != nullptr) +
                                         (PSGLOBAL(pJoy2Device) != nullptr));
}

// ---- the second player's pad (#5954) ----

bool ReadRegistryNumber(
    const char *name,
    int32 *value); // osw.cpp's (osw_linux.cpp's): a REG_SZ or a REG_DWORD
LONG WriteRegistryString(const char *name,
                         const char *value); // osw.cpp's (osw_linux.cpp's)

// sa.ini's [Controls] Player2Pad, read once: which pad the second player of
// the PlayStation 2's two-player games plays with. 2 (the default): the second
// pad found (pJoy2Device); 1: the first (pJoy1Device), which then leaves the
// first player to the keyboard and mouse while a two-player game is on; 0:
// none. A sa.ini without it gets "2" written, so the choice is there to find
int GetPlayer2Pad() {
  static int Chosen = -1;
  if (Chosen < 0) {
    int32 value = 2;
    if (!ReadRegistryNumber("Player2Pad", &value)) {
      WriteRegistryString("Player2Pad", "2");
      value = 2;
    }
    Chosen = value >= 0 && value <= 2 ? value : 2;
  }
  return Chosen;
}

// the DirectInput pad (0 or 1, diPadEnum's order) the second player has, or -1
static int PlayerTwoDevice() {
  int Chosen = GetPlayer2Pad();
  return Chosen == 0 ? -1 : Chosen - 1;
}

bool PlayerTwoTakesFirstPad() {
  return PlayerTwoDevice() == 0 && CGameLogic::IsCoopGameGoingOn();
}

// Not PC's, which read only the first pad (CapturePad(0)) and gave CPad 1 no
// input at all, so the PlayStation 2's two-player games couldn't be played:
// their pickup (CPickup::Update's PICKUP_2P) waits for a press on CPad 1, and
// the second player's ped (CPlayerPed::GetPadFromPlayer) reads it. Once a
// frame from CPad::UpdatePads, the second player's pad is read into CPad 1 as
// CapturePad reads the first into CPad 0: the sticks past the same dead zone,
// with the joypad's inversions, the POV hat as the left stick, and the buttons
// through the joypad's bindings (CControllerConfigManager::
// AffectPadTwoFromJoyButtons). Its own button states, not ControlsManager's
// m_OldJoyState and m_NewJoyState, which are the first pad's. When it's the
// first pad (Player2Pad 1) outside a two-player game, it drives both CPads,
// so that a press on it starts one. As the PlayStation 2 does (CPad::Update's
// bPadNotConnected), a second pad that goes away while a two-player game is
// on pauses the game: the menu opens
void CapturePlayerTwoPad() {
  static bool WasThere = false;
  int Device = PlayerTwoDevice();
  LPDIRECTINPUTDEVICE8A pad = nullptr;
  if (Device == 0)
    pad = (LPDIRECTINPUTDEVICE8A)PSGLOBAL(pJoy1Device);
  else if (Device == 1)
    pad = (LPDIRECTINPUTDEVICE8A)PSGLOBAL(pJoy2Device);

  DIJOYSTATE2 state;
  bool There = false;
  if (pad) {
    HRESULT hr = pad->Poll();
    if (FAILED(hr)) {
      hr = pad->Acquire();
      while (hr == DIERR_INPUTLOST)
        hr = pad->Acquire();
      if (SUCCEEDED(hr))
        hr = pad->Poll();
    }
    There = SUCCEEDED(hr) &&
            SUCCEEDED(pad->GetDeviceState(sizeof(DIJOYSTATE2), &state));
  }

  if (!There) {
    if (WasThere && CGameLogic::IsCoopGameGoingOn() &&
        !FrontEndMenuManager.m_bMenuActive) {
      PortLogInfo("pads: the second player's pad went away: the game pauses\n");
      FrontEndMenuManager.m_bWantsToOpenMenu = true;
    }
    WasThere = false;
    return;
  }
  WasThere = true;

  CControllerState &To = CPad::GetPad(1)->PCTempJoyState;
  float X1 = state.lX * 0.0005f, Y1 = state.lY * 0.0005f, X2 = 0.0f, Y2 = 0.0f;
  if (LOWORD(state.rgdwPOV[0]) != 0xffff) {
    float angle = state.rgdwPOV[0] * 0.01f * 0.017453292f;
    X1 = sinf(angle);
    Y1 = -cosf(angle);
  }
  if (AllValidWinJoys.JoyStickNum[Device].bZRotPresent &&
      AllValidWinJoys.JoyStickNum[Device].bZAxisPresent) {
    X2 = state.lZ * 0.0005f;
    Y2 = state.lRz * 0.0005f;
  }
  if (fabs(X1) > 0.3f) {
    if (FrontEndMenuManager.m_PrefsJoyLeftXInvert)
      X1 = -X1;
    (FrontEndMenuManager.m_PrefsJoyLeftAxisInvert ? To.LeftStickY
                                                  : To.LeftStickX) =
        (Int16)(X1 * PAD_STICK_RANGE);
  }
  if (fabs(Y1) > 0.3f) {
    if (FrontEndMenuManager.m_PrefsJoyLeftYInvert)
      Y1 = -Y1;
    (FrontEndMenuManager.m_PrefsJoyLeftAxisInvert ? To.LeftStickX
                                                  : To.LeftStickY) =
        (Int16)(Y1 * PAD_STICK_RANGE);
  }
  if (fabs(X2) > 0.3f) {
    if (FrontEndMenuManager.m_PrefsJoyRightXInvert)
      X2 = -X2;
    (FrontEndMenuManager.m_PrefsJoyRightAxisInvert ? To.RightStickY
                                                   : To.RightStickX) =
        (Int16)(X2 * PAD_STICK_RANGE);
  }
  if (fabs(Y2) > 0.3f) {
    if (FrontEndMenuManager.m_PrefsJoyRightYInvert)
      Y2 = -Y2;
    (FrontEndMenuManager.m_PrefsJoyRightAxisInvert ? To.RightStickX
                                                   : To.RightStickY) =
        (Int16)(Y2 * PAD_STICK_RANGE);
  }

  if (!FrontEndMenuManager.m_bMenuActive)
    ControlsManager.AffectPadTwoFromJoyButtons(state, To);
}

// ---- the shake ----

// PC's CPad keeps the PlayStation 2's shake: StartShake (a car's crash, a gun's
// recoil, an explosion, the lightning, a script's) sets ShakeDur, in
// milliseconds, and ShakeFreq, its strength from 0 to 255, while PC's own
// switch, CMenuManager's m_PrefsUseVibration, is on (StartShake,
// StartShake_Distance and StartShake_Train test it). PC sets it true in
// CMenuManager's constructor and has no menu row for it and doesn't save it
// (the PlayStation 2's controller menu had the row), so it's always on. Nothing
// on PC reads the shake back: a DirectInput pad never shook. Here a new shake
// (a longer one than what's left, or another strength) starts the pad's motors
// for its duration, both at ShakeFreq's strength, and ShakeDur counts down in
// real time, as the PlayStation 2's did a frame at a time, so a StartShake that
// comes while one plays compares with what's left of it. The motors stop when
// it's over, and while the menu is open. CPad 0 shakes the first pad, CPad 1
// the second, as they're read (diPadEnum's order)
// the pad CPad i's shake plays on: CPad 1's is the second player's pad
// (#5954: the first, with Player2Pad 1 while a two-player game is on)
static int ShakeDevice(int i) {
  if (i == 1)
    return PlayerTwoDevice() < 0 ? 1 : PlayerTwoDevice();
  return PlayerTwoTakesFirstPad() ? -1 : 0;
}

void ProcessPadShake() {
  static RwUInt32 lastTime;
  static Int16 left[2]; // ShakeDur after the last count down: one above it is a
                        // new shake
  static UInt8 playing[2]; // the strength the motors were started at, or 0 when
                           // they're still
  RwUInt32 now = RsTimer();
  RwUInt32 elapsed = lastTime ? now - lastTime : 0;
  lastTime = now;
  // the menu open, or Controller Setup's Vibration row turned off while a shake
  // plays: the motors stop
  bool menu = FrontEndMenuManager.m_bMenuActive != 0 ||
              !FrontEndMenuManager.m_PrefsUseVibration;

  for (int i = 0; i < 2; i++) {
    CPad *pad = CPad::GetPad(i);
    if (pad->ShakeDur > 0 && pad->ShakeFreq && !menu) {
      if (pad->ShakeFreq != playing[i] || pad->ShakeDur > left[i]) {
        unsigned short strength = (unsigned short)(pad->ShakeFreq * 257);
        PortPadRumble(ShakeDevice(i), strength, strength,
                      (unsigned)pad->ShakeDur);
        playing[i] = pad->ShakeFreq;
      }
      Int32 remaining = (Int32)pad->ShakeDur - (Int32)elapsed;
      pad->ShakeDur = (Int16)(remaining > 0 ? remaining : 0);
      left[i] = pad->ShakeDur;
      if (pad->ShakeDur > 0)
        continue;
    }
    if (playing[i]) {
      PortPadRumble(ShakeDevice(i), 0, 0, 0);
      playing[i] = 0;
    }
    left[i] = 0;
  }
}
