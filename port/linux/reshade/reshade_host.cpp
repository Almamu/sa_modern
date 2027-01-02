// Not PC's (#6241): what the game supplies to ReShade's runtime in place of
// ReShade's Windows files (dll_main.cpp, dll_log.cpp, dll_resources.cpp,
// platform_utils_windows.cpp, windows/user32_input.cpp, windows/xinput.cpp and
// runtime_gui_vr.cpp), which hook a process and aren't built here
// (docs/reshade.md): the globals ReShade's units name, its embedded resources
// (arrays CMake writes from res/ and the licences, reshade_resources.cpp), its
// log (into the ports' log, and ReShade.log for the overlay's Log page), its
// few shell calls, the runtime's input members (the game feeds the input,
// PortReShadeKey and the rest) and the VR and Direct3D stubs. Compiled with
// ReShade's units (its include paths and the Win32 compat header).
#include "reshade_host_internal.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include <spawn.h>
#include <sys/wait.h>

#include "dll_log.hpp"
#include "dll_resources.hpp"
#include "effect_parser.hpp"
#include "platform_utils.hpp"
#include "runtime.hpp"
#include <glad/wgl.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <utf8/unchecked.h>

#include "../../../src/Game/Core/UserSettings.h"
#include "../platform/platform.h"
#include "../platform/portlog.h"

extern char **environ;

// ---- the globals ReShade's units declare (dll_main.cpp's) ----

// the module ReShade is in: the game's own (add-ons find its API there)
HMODULE g_module_handle = nullptr;
// ReShade's "DLL", the program, and where its files are (the user folder's
// reshade/ folder: ReShade.ini, presets, the log, screenshots)
std::filesystem::path g_reshade_dll_path;
std::filesystem::path g_reshade_base_path;
std::filesystem::path g_target_executable_path;

std::filesystem::path get_module_path(HMODULE module) {
  wchar_t path[4096];
  return std::filesystem::path(path,
                               path + GetModuleFileNameW(module, path, 4096));
}

bool CReShadeHost::ms_bRead;
bool CReShadeHost::ms_bWanted;
std::filesystem::path CReShadeHost::ms_GameFolder;
FILE *CReShadeHost::ms_pLogFile;
std::mutex CReShadeHost::ms_LogMutex;
void *CReShadeHost::ms_pWindow;
int CReShadeHost::ms_nWindowWidth, CReShadeHost::ms_nWindowHeight;
bool CReShadeHost::ms_bCapsLock;
void *CReShadeHost::ms_pClipboardContext;
std::string CReShadeHost::ms_Clipboard;
reshade::runtime *CReShadeHost::ms_pRuntime;
bool CReShadeHost::ms_bOverlayOpen;

// ---- the setting and the folders ----

// the folders' default ReShade.ini, written when there's none: the effects and
// their textures in the game folder's reshade-shaders/, the add-ons in its
// addons/, the rest in the user folder's reshade/ (docs/reshade.md#folders),
// and the game's depth as it's given to the effects: not reversed
// (ReShade.fxh takes it reversed by default) and upside down (RQVKEffects.cpp)
void CReShadeHost::WriteDefaults() {
  const std::filesystem::path ini = g_reshade_base_path / "ReShade.ini";
  std::error_code error;
  if (std::filesystem::exists(ini, error))
    return;
  FILE *file = std::fopen(ini.c_str(), "w");
  if (!file)
    return;
  const std::string game = ms_GameFolder.u8string();
  std::fprintf(file,
               "; ReShade's own settings, as ReShade (embedded) in gtasa-pc "
               "keeps them (docs/reshade.md)\n"
               "[ADDON]\nAddonPath=%s/addons\n\n"
               "[GENERAL]\nEffectSearchPaths=%s/reshade-shaders/Shaders/**\n"
               "TextureSearchPaths=%s/reshade-shaders/Textures/**\n"
               "PresetPath=./ReShadePreset.ini\n"
               "IntermediateCachePath=./cache\n"
               "PreprocessorDefinitions=RESHADE_DEPTH_INPUT_IS_REVERSED=0,"
               "RESHADE_DEPTH_INPUT_IS_UPSIDE_DOWN=1\n\n"
               "[INPUT]\nKeyOverlay=0,0,0,0\n\n"
               "[SCREENSHOT]\nSavePath=./screenshots\n",
               game.c_str(), game.c_str(), game.c_str());
  std::fclose(file);
}

bool PortReShadeWanted() {
  if (!CReShadeHost::ms_bRead) {
    CReShadeHost::ms_bRead = true;
    char value[16] = "";
    CReShadeHost::ms_bWanted =
        CUserSettings::GetNamed("ReShade", value, sizeof(value)) &&
        std::strtol(value, nullptr, 10) != 0;
    if (CReShadeHost::ms_bWanted) {
      std::error_code error;
      CReShadeHost::ms_GameFolder = std::filesystem::current_path(error);
      g_reshade_base_path =
          std::filesystem::u8path(PortUserDirectory()) / "reshade";
      std::filesystem::create_directories(g_reshade_base_path / "cache", error);
      g_target_executable_path = g_reshade_dll_path = get_module_path(nullptr);
      GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                         reinterpret_cast<LPCWSTR>(&PortReShadeWanted),
                         &g_module_handle);
      CReShadeHost::WriteDefaults();
      reshade::log::open_log_file(g_reshade_base_path / "ReShade.log", error);
      PortLogInfo("reshade: ReShade (embedded) %s: settings in %s\n", "6.9.1",
                  g_reshade_base_path.u8string().c_str());
    }
  }
  return CReShadeHost::ms_bWanted;
}

// getenv_s (reshade_win32_compat.h): %GTASA_GAME_DIR% and %GTASA_USER_DIR% in
// ReShade's paths are the game's folders, then the environment
int ReShadeHostGetVariable(const char *name, char *value, size_t size,
                           size_t *length) {
  std::string found;
  if (std::strcmp(name, "GTASA_GAME_DIR") == 0)
    found = CReShadeHost::ms_GameFolder.u8string();
  else if (std::strcmp(name, "GTASA_USER_DIR") == 0)
    found = PortUserDirectory();
  else if (const char *environment = std::getenv(name))
    found = environment;
  else {
    *length = 0;
    if (size)
      value[0] = '\0';
    return 0;
  }
  *length = found.size() + 1;
  if (*length > size)
    return ERANGE;
  std::memcpy(value, found.c_str(), *length);
  return 0;
}

// ---- the log (dll_log.cpp's) ----

bool reshade::log::open_log_file(const std::filesystem::path &path,
                                 std::error_code &ec) {
  const std::lock_guard<std::mutex> lock(CReShadeHost::ms_LogMutex);
  if (CReShadeHost::ms_pLogFile)
    std::fclose(CReShadeHost::ms_pLogFile);
  CReShadeHost::ms_pLogFile = std::fopen(path.c_str(), "w");
  if (!CReShadeHost::ms_pLogFile) {
    ec.assign(errno, std::generic_category());
    return false;
  }
  ec.clear();
  return true;
}

void reshade::log::message(level level, const char *format, ...) {
  char text[2048];
  va_list args;
  va_start(args, format);
  std::vsnprintf(text, sizeof(text), format, args);
  va_end(args);
  static const char *const names[] = {"ERROR", "WARN ", "INFO ", "DEBUG"};
  const int index = level < level::error   ? 0
                    : level > level::debug ? 3
                                           : static_cast<int>(level) - 1;
  // the ports' log: ReShade's errors and warnings (its other lines, many, are
  // in ReShade.log, which its overlay's Log page shows)
  if (level == level::error || level == level::warning)
    PortLog(level == level::error ? PORT_LOG_ERROR : PORT_LOG_WARN,
            "reshade: %s\n", text);
  const std::lock_guard<std::mutex> lock(CReShadeHost::ms_LogMutex);
  if (CReShadeHost::ms_pLogFile) {
    timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    struct tm local;
    localtime_r(&now.tv_sec, &local);
    std::fprintf(CReShadeHost::ms_pLogFile,
                 "%02d:%02d:%02d:%03ld [%5d] | %s | %s\n", local.tm_hour,
                 local.tm_min, local.tm_sec, now.tv_nsec / 1000000,
                 static_cast<int>(gettid()), names[index], text);
    std::fflush(CReShadeHost::ms_pLogFile);
  }
}

// ---- the embedded resources (dll_resources.cpp's): CMake's arrays ----

// reshade_resources.cpp (written by reshade.cmake): a resource's bytes by its
// res/resource.h id, or null
const unsigned char *ReShadeResourceData(unsigned short id, size_t *size);

reshade::resources::data_resource
reshade::resources::load_data_resource(unsigned short id) {
  size_t size = 0;
  if (const unsigned char *data = ReShadeResourceData(id, &size))
    return {size, data};
  // MinHook's, OpenVR's and OpenXR's licences and the Direct3D shaders:
  // nothing of them is in this build
  static const char none[] = "Not part of this build.";
  return {sizeof(none) - 1, none};
}

// ---- the shell (platform_utils_windows.cpp's) ----

bool reshade::utils::execute_command(const std::string &command_line,
                                     const std::filesystem::path &, bool) {
  pid_t child;
  const char *arguments[] = {"/bin/sh", "-c", command_line.c_str(), nullptr};
  return posix_spawn(&child, "/bin/sh", nullptr, nullptr,
                     const_cast<char **>(arguments), environ) == 0;
}

bool reshade::utils::open_explorer(const std::filesystem::path &path) {
  return execute_command("xdg-open '" + path.parent_path().u8string() + "'");
}

// the screenshot's sound: none (the game's audio is the game's)
void reshade::utils::play_sound_async(const std::filesystem::path &) {}

bool reshade::utils::is_keyboard_layout_german() { return false; }

// ---- the runtime's input members (windows/user32_input.cpp's) ----

void reshade::runtime::next_input_frame() {
  // the window's size, over which the mouse's position is scaled to the
  // overlay's; Caps Lock as the window system has it
  _max_mouse_position[0] = static_cast<unsigned>(CReShadeHost::ms_nWindowWidth);
  _max_mouse_position[1] =
      static_cast<unsigned>(CReShadeHost::ms_nWindowHeight);
  _keys[0x14] = (_keys[0x14] & ~0x1) | (CReShadeHost::ms_bCapsLock ? 1 : 0);
  // whether the overlay's open, for its key (PortReShadeToggleOverlay)
  CReShadeHost::ms_bOverlayOpen = _show_overlay;
  // the overlay's clipboard is the window system's (ImGui's own is the
  // process's only)
  if (_imgui_context && CReShadeHost::ms_pClipboardContext != _imgui_context) {
    CReShadeHost::ms_pClipboardContext = _imgui_context;
    ImGuiPlatformIO &platform = _imgui_context->PlatformIO;
    platform.Platform_GetClipboardTextFn = [](ImGuiContext *) -> const char * {
      CReShadeHost::ms_Clipboard = PortWindowGetClipboardText();
      return CReShadeHost::ms_Clipboard.c_str();
    };
    platform.Platform_SetClipboardTextFn = [](ImGuiContext *,
                                              const char *text) {
      PortWindowSetClipboardText(text);
    };
  }
}

void reshade::runtime::block_mouse_input(bool enable) { _block_mouse = enable; }
void reshade::runtime::block_keyboard_input(bool enable) {
  _block_keyboard = enable;
}
void reshade::runtime::block_mouse_cursor_warping(bool enable) {
  _block_cursor_warping = enable;
}
// a pad in the overlay: not yet (the game has the pads)
bool reshade::runtime::update_gamepad_input() { return false; }

// ---- what the build leaves out ----

bool reshade::runtime::init_gui_vr() { return false; }
void reshade::runtime::deinit_gui_vr() {}
void reshade::runtime::draw_gui_vr() {}

// Direct3D's shader code isn't built
void reshadefx::parser::set_codegen_dxbc(unsigned int, bool, int) {}

// the OpenGL backend's window size (glad/wgl.h): the surface's
BOOL GetClientRect(void *window, RECT *rect) {
  *rect = {0, 0, CReShadeHost::ms_nWindowWidth, CReShadeHost::ms_nWindowHeight};
  return TRUE;
}

// ---- the input the platform layer feeds (reshade_host.h) ----

void PortReShadeWindowState(int width, int height, bool capsLock) {
  CReShadeHost::ms_nWindowWidth = width;
  CReShadeHost::ms_nWindowHeight = height;
  CReShadeHost::ms_bCapsLock = capsLock;
}

bool PortReShadeActive() { return CReShadeHost::ms_pRuntime != nullptr; }

void PortReShadeKey(uint32_t virtualKey, bool down) {
  reshade::runtime *runtime = CReShadeHost::ms_pRuntime;
  if (!runtime || virtualKey == 0 || virtualKey > 0xff)
    return;
  const std::unique_lock<std::recursive_mutex> lock = runtime->lock_input();
  if (down)
    runtime->set_key_down(virtualKey, GetTickCount());
  else
    runtime->set_key_up(virtualKey, GetTickCount());
}

void PortReShadeMouseMove(int x, int y) {
  reshade::runtime *runtime = CReShadeHost::ms_pRuntime;
  if (!runtime)
    return;
  const std::unique_lock<std::recursive_mutex> lock = runtime->lock_input();
  runtime->set_mouse_cursor_position(static_cast<uint32_t>(x < 0 ? 0 : x),
                                     static_cast<uint32_t>(y < 0 ? 0 : y));
}

void PortReShadeMouseButton(int button, bool down) {
  reshade::runtime *runtime = CReShadeHost::ms_pRuntime;
  if (!runtime || button < 0 || button > 4)
    return;
  const std::unique_lock<std::recursive_mutex> lock = runtime->lock_input();
  if (down)
    runtime->set_mouse_button_down(static_cast<uint32_t>(button));
  else
    runtime->set_mouse_button_up(static_cast<uint32_t>(button));
}

void PortReShadeMouseWheel(int notches) {
  reshade::runtime *runtime = CReShadeHost::ms_pRuntime;
  if (!runtime || notches == 0)
    return;
  const std::unique_lock<std::recursive_mutex> lock = runtime->lock_input();
  runtime->add_mouse_wheel_delta(static_cast<int16_t>(notches));
}

void PortReShadeText(const char *text) {
  reshade::runtime *runtime = CReShadeHost::ms_pRuntime;
  if (!runtime || !text)
    return;
  std::u32string wide;
  utf8::unchecked::utf8to32(text, text + std::strlen(text),
                            std::back_inserter(wide));
  const std::unique_lock<std::recursive_mutex> lock = runtime->lock_input();
  for (char32_t c : wide)
    runtime->add_text_input(static_cast<wchar_t>(c));
}

void PortReShadeReleaseKeys() {
  reshade::runtime *runtime = CReShadeHost::ms_pRuntime;
  if (!runtime)
    return;
  const std::unique_lock<std::recursive_mutex> lock = runtime->lock_input();
  const uint8_t *keys = runtime->get_key_states();
  for (uint32_t key = 8; key < 256; key++)
    if (keys[key] & 0x80)
      runtime->set_key_up(key, GetTickCount());
  for (uint32_t button = 0; button < 5; button++)
    if (runtime->is_mouse_button_down(button))
      runtime->set_mouse_button_up(button);
}

void PortReShadeToggleOverlay() {
  reshade::runtime *runtime = CReShadeHost::ms_pRuntime;
  if (!runtime)
    return;
  runtime->open_overlay(!CReShadeHost::ms_bOverlayOpen,
                        reshade::api::input_source::keyboard);
}

bool PortReShadeBlocksKeyboard() {
  return CReShadeHost::ms_pRuntime &&
         CReShadeHost::ms_pRuntime->is_blocking_keyboard_input();
}

bool PortReShadeBlocksMouse() {
  return CReShadeHost::ms_pRuntime &&
         CReShadeHost::ms_pRuntime->is_blocking_mouse_input();
}
