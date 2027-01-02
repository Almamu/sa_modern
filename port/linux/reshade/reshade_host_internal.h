// Not PC's (#6241): the host's state, shared by its units (reshade_host.cpp,
// reshade_vulkan.cpp, and the Windows exes' reshade_d3d11.cpp and
// reshade_d3d12.cpp). Only ReShade's side reads this header: it names
// ReShade's runtime. Real names unknown: none of this is PC's.
#pragma once

#include <cstdio>
#include <filesystem>
#include <mutex>
#include <string>

#include "reshade_host.h"

#include <cstdint>

namespace reshade {
class runtime;
}

class CReShadeHost {
public:
  // sa.ini's [Display] ReShade, read once (PortReShadeWanted)
  static bool ms_bRead;
  static bool ms_bWanted;
  // the game folder (the data folder, the working directory), where the
  // effects and the add-ons are looked for by default
  static std::filesystem::path ms_GameFolder;
  // ReShade.log in the reshade folder, for the overlay's Log page
  static FILE *ms_pLogFile;
  static std::mutex ms_LogMutex;
  // the window, its size in its own coordinates and Caps Lock
  // (PortReShadeWindowState), for the overlay's mouse
  static void *ms_pWindow;
  static int ms_nWindowWidth, ms_nWindowHeight;
  static bool ms_bCapsLock;
  // the overlay's clipboard functions were set on this ImGui context
  static void *ms_pClipboardContext;
  static std::string ms_Clipboard;
  // the effect runtime, once a backend made it (the input goes to it)
  static reshade::runtime *ms_pRuntime;
  // the overlay was open at the runtime's last frame (next_input_frame)
  static bool ms_bOverlayOpen;
  // the depth view the effects were last given as DEPTH (a resource view's
  // handle), and whether the runtime was loading at the last frame (its
  // uniforms are new after)
  static uint64_t ms_nBoundDepth;
  static bool ms_bWasLoading;
  // effects were drawn this frame (where the scene ends): the present tells
  // the runtime they're done when they weren't
  static bool ms_bEffectsDrawn;

  // the default ReShade.ini, written when there's none
  static void WriteDefaults();
  // the runtime's DEPTH: that view (0 for none) bound and the effects'
  // bufready_depth uniforms set, when it's another or the effects reloaded
  static void BindDepth(reshade::runtime *runtime, uint64_t depthView);
  // the count of add-ons loaded (not the built-in ones), for the log
  static size_t AddonCount();
};
