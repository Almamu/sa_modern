// Not PC's (#6241): the window's input for ReShade (embedded)'s overlay
// (docs/reshade.md#the-overlay), in place of ReShade's Windows input hooks:
// each SDL event the window takes (window_sdl2.cpp's PortWindowPollEvent) is
// given to the runtime first, its keys as Windows' virtual-key codes (ReShade's
// and its add-ons'), and kept from the game while the overlay takes the
// keyboard or the mouse (the mouse's buttons and movement, read by
// PortWindowGetMouseState, are kept from it too). sa.ini's [Bindings]
// RESHADE_OVERLAY (keyboard keys only, Home by default; F10 is gtasamf's
// window) opens and closes the overlay: ReShade's own overlay key is left
// unset (reshade_host.cpp's ReShade.ini), so the two don't both toggle it.
#include "platform.h"

#include <SDL.h>

#include <string.h>

#include <string>

#include "../../../src/Game/Core/UserSettings.h"
#include "../reshade/reshade_host.h"
#include "portlog.h"
#include "skeleton/skeleton.h"

// the input's state: the overlay's keys, read from sa.ini once, and the key
// downs kept from the game (their ups are too, and only theirs)
class CReShadeInput {
public:
  static bool ms_bBindingRead;
  static unsigned ms_anOverlayKeys[2];
  static unsigned char ms_abHiddenDown[256];

  static void ReadBinding();
  static uint32_t VirtualKey(const SDL_Keysym &key);
  static bool IsOverlayKey(const SDL_Keysym &key);
};
bool CReShadeInput::ms_bBindingRead;
unsigned CReShadeInput::ms_anOverlayKeys[2] = {rsHOME, USER_SETTINGS_KEY_NONE};
unsigned char CReShadeInput::ms_abHiddenDown[256];

void CReShadeInput::ReadBinding() {
  ms_bBindingRead = true;
  std::string text, error;
  unsigned initiator[USER_SETTINGS_NUM_WAYS] = {rsHOME, USER_SETTINGS_KEY_NONE,
                                                0, 0};
  unsigned order[USER_SETTINGS_NUM_WAYS] = {1, 0, 0, 0};
  if (!CUserSettings::Get("Bindings", "RESHADE_OVERLAY", &text)) {
    // Home, written for the player to see and change
    CUserSettings::Set("Bindings", "RESHADE_OVERLAY",
                       CUserSettings::FormatBindings(initiator, order));
    return;
  }
  if (!CUserSettings::ParseBindings(text.c_str(), initiator, order, &error)) {
    PortLogWarn("sa.ini: [Bindings] RESHADE_OVERLAY=%s: %s; Home is used\n",
                text.c_str(), error.c_str());
    return;
  }
  // the keyboard's two ways only (Key: and Key2:)
  ms_anOverlayKeys[0] = initiator[0];
  ms_anOverlayKeys[1] = initiator[1];
}

// Windows' virtual-key code of a key: the letters and digits by their symbol
// (the layout's, as Windows' codes are), the rest by the key's place
uint32_t CReShadeInput::VirtualKey(const SDL_Keysym &key) {
  if (key.sym >= SDLK_a && key.sym <= SDLK_z)
    return 'A' + (key.sym - SDLK_a);
  if (key.sym >= SDLK_0 && key.sym <= SDLK_9)
    return '0' + (key.sym - SDLK_0);
  const SDL_Scancode code = key.scancode;
  if (code >= SDL_SCANCODE_F1 && code <= SDL_SCANCODE_F12)
    return 0x70 + (code - SDL_SCANCODE_F1);
  if (code >= SDL_SCANCODE_F13 && code <= SDL_SCANCODE_F24)
    return 0x7c + (code - SDL_SCANCODE_F13);
  if (code >= SDL_SCANCODE_KP_1 && code <= SDL_SCANCODE_KP_9)
    return 0x61 + (code - SDL_SCANCODE_KP_1);
  switch (code) {
  case SDL_SCANCODE_BACKSPACE:
    return 0x08;
  case SDL_SCANCODE_TAB:
    return 0x09;
  case SDL_SCANCODE_RETURN:
  case SDL_SCANCODE_KP_ENTER:
    return 0x0d;
  case SDL_SCANCODE_PAUSE:
    return 0x13;
  case SDL_SCANCODE_CAPSLOCK:
    return 0x14;
  case SDL_SCANCODE_ESCAPE:
    return 0x1b;
  case SDL_SCANCODE_SPACE:
    return 0x20;
  case SDL_SCANCODE_PAGEUP:
    return 0x21;
  case SDL_SCANCODE_PAGEDOWN:
    return 0x22;
  case SDL_SCANCODE_END:
    return 0x23;
  case SDL_SCANCODE_HOME:
    return 0x24;
  case SDL_SCANCODE_LEFT:
    return 0x25;
  case SDL_SCANCODE_UP:
    return 0x26;
  case SDL_SCANCODE_RIGHT:
    return 0x27;
  case SDL_SCANCODE_DOWN:
    return 0x28;
  case SDL_SCANCODE_PRINTSCREEN:
    return 0x2c;
  case SDL_SCANCODE_INSERT:
    return 0x2d;
  case SDL_SCANCODE_DELETE:
    return 0x2e;
  case SDL_SCANCODE_LGUI:
    return 0x5b;
  case SDL_SCANCODE_RGUI:
    return 0x5c;
  case SDL_SCANCODE_APPLICATION:
    return 0x5d;
  case SDL_SCANCODE_KP_0:
    return 0x60;
  case SDL_SCANCODE_KP_MULTIPLY:
    return 0x6a;
  case SDL_SCANCODE_KP_PLUS:
    return 0x6b;
  case SDL_SCANCODE_KP_MINUS:
    return 0x6d;
  case SDL_SCANCODE_KP_PERIOD:
    return 0x6e;
  case SDL_SCANCODE_KP_DIVIDE:
    return 0x6f;
  case SDL_SCANCODE_NUMLOCKCLEAR:
    return 0x90;
  case SDL_SCANCODE_SCROLLLOCK:
    return 0x91;
  case SDL_SCANCODE_LSHIFT:
    return 0xa0;
  case SDL_SCANCODE_RSHIFT:
    return 0xa1;
  case SDL_SCANCODE_LCTRL:
    return 0xa2;
  case SDL_SCANCODE_RCTRL:
    return 0xa3;
  case SDL_SCANCODE_LALT:
    return 0xa4;
  case SDL_SCANCODE_RALT:
    return 0xa5;
  case SDL_SCANCODE_SEMICOLON:
    return 0xba;
  case SDL_SCANCODE_EQUALS:
    return 0xbb;
  case SDL_SCANCODE_COMMA:
    return 0xbc;
  case SDL_SCANCODE_MINUS:
    return 0xbd;
  case SDL_SCANCODE_PERIOD:
    return 0xbe;
  case SDL_SCANCODE_SLASH:
    return 0xbf;
  case SDL_SCANCODE_GRAVE:
    return 0xc0;
  case SDL_SCANCODE_LEFTBRACKET:
    return 0xdb;
  case SDL_SCANCODE_BACKSLASH:
    return 0xdc;
  case SDL_SCANCODE_RIGHTBRACKET:
    return 0xdd;
  case SDL_SCANCODE_APOSTROPHE:
    return 0xde;
  case SDL_SCANCODE_NONUSBACKSLASH:
    return 0xe2;
  default:
    return 0;
  }
}

// the key as the game names it (window_sdl2.cpp's TranslateKey) is one of the
// overlay's
bool CReShadeInput::IsOverlayKey(const SDL_Keysym &key) {
  if (!ms_bBindingRead)
    ReadBinding();
  const unsigned game = (unsigned)PortWindowTranslateKey(&key);
  return game != USER_SETTINGS_KEY_NONE &&
         (game == ms_anOverlayKeys[0] || game == ms_anOverlayKeys[1]);
}

bool PortReShadeInputEvent(const void *event) {
  if (!PortReShadeActive())
    return false;
  const SDL_Event &sdl = *static_cast<const SDL_Event *>(event);
  switch (sdl.type) {
  case SDL_KEYDOWN:
  case SDL_KEYUP: {
    const bool down = sdl.type == SDL_KEYDOWN;
    if (down && !sdl.key.repeat &&
        CReShadeInput::IsOverlayKey(sdl.key.keysym)) {
      PortReShadeToggleOverlay();
      return true;
    }
    const uint32_t key = CReShadeInput::VirtualKey(sdl.key.keysym);
    if (key) {
      PortReShadeKey(key, down);
      // the generic modifier too (VK_SHIFT, VK_CONTROL, VK_MENU), as Windows'
      // key messages give it
      if (key >= 0xa0 && key <= 0xa5)
        PortReShadeKey(0x10 + (key - 0xa0) / 2, down);
    }
    // a key down kept from the game keeps its up from it; the rest go on
    const unsigned index = key & 0xff;
    if (down) {
      CReShadeInput::ms_abHiddenDown[index] = PortReShadeBlocksKeyboard();
      return CReShadeInput::ms_abHiddenDown[index] != 0;
    }
    const bool hidden = CReShadeInput::ms_abHiddenDown[index] != 0;
    CReShadeInput::ms_abHiddenDown[index] = 0;
    return hidden;
  }
  case SDL_TEXTINPUT:
    PortReShadeText(sdl.text.text);
    return PortReShadeBlocksKeyboard();
  case SDL_MOUSEMOTION:
    PortReShadeMouseMove(sdl.motion.x, sdl.motion.y);
    return PortReShadeBlocksMouse();
  case SDL_MOUSEBUTTONDOWN:
  case SDL_MOUSEBUTTONUP: {
    // SDL's left, middle, right, X1, X2; ReShade's left, right, middle, X1, X2
    static const int buttons[] = {-1, 0, 2, 1, 3, 4};
    const unsigned button = sdl.button.button;
    if (button < sizeof(buttons) / sizeof(buttons[0]) && buttons[button] >= 0)
      PortReShadeMouseButton(buttons[button], sdl.type == SDL_MOUSEBUTTONDOWN);
    return PortReShadeBlocksMouse();
  }
  case SDL_MOUSEWHEEL:
    PortReShadeMouseWheel(sdl.wheel.direction == SDL_MOUSEWHEEL_FLIPPED
                              ? -sdl.wheel.y
                              : sdl.wheel.y);
    return PortReShadeBlocksMouse();
  case SDL_WINDOWEVENT:
    if (sdl.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
      PortReShadeReleaseKeys();
    return false;
  default:
    return false;
  }
}
