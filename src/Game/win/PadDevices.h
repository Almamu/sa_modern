// What the Windows exes and the Linux and macOS ports share around PC's pad
// devices (#4427, pad1; PadDevices.cpp). Not PC's. #6145: these were free
// functions declared in osw.h, and PadDevices.cpp's file-scope state
#pragma once

#include "../Core/dma.h"

struct CJoyState;
struct DIJOYSTATE2;

class CPadDevices {
public:
  // DirectInput's state of a pad into the game's copy of it (#6143):
  // CControllerConfigManager's m_OldJoyState and m_NewJoyState are CJoyState,
  // DIJOYSTATE2's layout
  static void CopyJoyState(CJoyState *pTo, const DIJOYSTATE2 *pFrom);
  // a pad plugged in or unplugged (SDL's hot-plug): the pads found again, the
  // saved joypad bindings put back
  static void ReenumeratePads();
  // CPad's shake on the pads' motors, once a frame (CPad::UpdatePads)
  static void ProcessPadShake();
  // The two players' pads (#5954): the pad (diPadEnum's 0 or 1) CPad 0 reads
  // for the first player, -1 for none (the keyboard and the mouse alone: the
  // second player has the only pad), and the second player's, -1 outside a
  // two-player game; and the second player's start and pad, read into CPad 1
  // once a frame
  static int32 PlayerOnePad();
  static int32 PlayerTwoPad();
  static void CapturePlayerTwoPad();

private:
  static void ReloadSavedPadBindings();
  static int ShakeDevice(int i);

  // the second player's pad (#5954)
  static constexpr int32 NO_PAD = -1;
  // a press older than this starts none
  static constexpr uint32 START_PRESS_KEPT_MS = 5000;
  static int32 ms_nClaimedPad;    // the second player's, while a game is on
  static int32 ms_nStartPressPad; // the pad that pressed his start last
  static uint32 ms_nStartPressTime;
  static bool ms_abStartButtonWasDown[2];
  static bool ms_bClaimedPadWasThere;
  static int32 StartButton();

  // the helpers that take DirectInput's types (PadDevices.cpp)
  struct DirectInput;
};
