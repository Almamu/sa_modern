// Not PC's (#6241): what the game supplies to ReShade's runtime in place of
// ReShade's Windows files (dll_main.cpp, dll_log.cpp, dll_resources.cpp,
// platform_utils_windows.cpp, windows/user32_input.cpp, windows/xinput.cpp and
// runtime_gui_vr.cpp), which hook a process and aren't built here
// (docs/reshade.md): the globals ReShade's units name, its embedded resources
// (arrays of res/ and the licences: reshade_resources.cpp, which CMake writes
// on Linux and tools/reshadewin.py for the Windows exes), its log (into the
// ports' log, and ReShade.log for the overlay's Log page), its few shell calls
// (upstream's platform_utils_windows.cpp on Windows), the runtime's input
// members (the game feeds the input, PortReShadeKey and the rest; on Windows
// from its window's messages, PortReShadeWindowMessage) and the VR stubs, and
// the hook manager's two queries, which say nothing is hooked. Compiled with
// ReShade's units (its include paths, and on Linux the Win32 compat header).
#include "reshade_host_internal.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#if defined(_WIN32)
#include <Windows.h>
#else
#include <spawn.h>
#include <sys/wait.h>
#endif

#include "dll_log.hpp"
#include "dll_resources.hpp"
#include "effect_parser.hpp"
#include "platform_utils.hpp"
#include "runtime.hpp"
#if !defined(_WIN32)
#include <glad/wgl.h>
#endif
#include "addon_manager.hpp"
#include <imgui.h>
#include <imgui_internal.h>
#include <utf8/unchecked.h>

#include "../../../src/Game/Core/UserSettings.h"
#include "../platform/portlog.h"
#if defined(_WIN32)
#include "hook_manager.hpp"
// the user folder (osw.cpp's InitUserDirectories, PC's, #6219's)
char *InitUserDirectories();
#else
#include "../platform/platform.h"

extern char **environ;
#endif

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
uint64_t CReShadeHost::ms_nBoundDepth;
bool CReShadeHost::ms_bWasLoading;
bool CReShadeHost::ms_bEffectsDrawn;

// a file of a path, as the C library opens it (a wide name on Windows)
static FILE *OpenFile(const std::filesystem::path &path, const char *mode) {
#if defined(_WIN32)
  const std::wstring wide(mode, mode + std::strlen(mode));
  return _wfopen(path.c_str(), wide.c_str());
#else
  return std::fopen(path.c_str(), mode);
#endif
}

// the user folder, as the platform has it
static std::filesystem::path UserFolder() {
#if defined(_WIN32)
  return std::filesystem::u8path(InitUserDirectories());
#else
  return std::filesystem::u8path(PortUserDirectory());
#endif
}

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
  FILE *file = OpenFile(ini, "w");
  if (!file)
    return;
  // with slashes: the paths ReShade's overlay shows, as the Linux port's
  const std::string game = ms_GameFolder.generic_u8string();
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
      g_reshade_base_path = UserFolder() / "reshade";
      std::filesystem::create_directories(g_reshade_base_path / "cache", error);
      g_target_executable_path = g_reshade_dll_path = get_module_path(nullptr);
      GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                         reinterpret_cast<LPCWSTR>(&PortReShadeWanted),
                         &g_module_handle);
#if defined(_WIN32)
      // %GTASA_GAME_DIR% and %GTASA_USER_DIR% in ReShade's paths (its
      // expand_macro_string reads the environment with getenv_s): the game's
      // folders (the Linux port's compat header answers them itself,
      // ReShadeHostGetVariable)
      _wputenv_s(L"GTASA_GAME_DIR", CReShadeHost::ms_GameFolder.c_str());
      _wputenv_s(L"GTASA_USER_DIR", UserFolder().c_str());
#endif
      CReShadeHost::WriteDefaults();
      reshade::log::open_log_file(g_reshade_base_path / "ReShade.log", error);
      PortLogInfo("reshade: ReShade (embedded) %s: settings in %s\n", "6.9.1",
                  g_reshade_base_path.u8string().c_str());
    }
  }
  return CReShadeHost::ms_bWanted;
}

#if !defined(_WIN32)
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
#endif

// ---- the log (dll_log.cpp's) ----

bool reshade::log::open_log_file(const std::filesystem::path &path,
                                 std::error_code &ec) {
  const std::lock_guard<std::mutex> lock(CReShadeHost::ms_LogMutex);
  if (CReShadeHost::ms_pLogFile)
    std::fclose(CReShadeHost::ms_pLogFile);
  CReShadeHost::ms_pLogFile = OpenFile(path, "w");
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
#if defined(_WIN32)
    SYSTEMTIME local;
    GetLocalTime(&local);
    std::fprintf(CReShadeHost::ms_pLogFile,
                 "%02d:%02d:%02d:%03d [%5lu] | %s | %s\n", local.wHour,
                 local.wMinute, local.wSecond, local.wMilliseconds,
                 GetCurrentThreadId(), names[index], text);
#else
    timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    struct tm local;
    localtime_r(&now.tv_sec, &local);
    std::fprintf(CReShadeHost::ms_pLogFile,
                 "%02d:%02d:%02d:%03ld [%5d] | %s | %s\n", local.tm_hour,
                 local.tm_min, local.tm_sec, now.tv_nsec / 1000000,
                 static_cast<int>(gettid()), names[index], text);
#endif
    std::fflush(CReShadeHost::ms_pLogFile);
  }
}

// ---- the embedded resources (dll_resources.cpp's): the arrays of
// reshade_resources.cpp (CMake's; tools/reshadewin.py's on Windows) ----

// reshade_resources.cpp (written by reshade.cmake): a resource's bytes by its
// res/resource.h id, or null
const unsigned char *ReShadeResourceData(unsigned short id, size_t *size);

reshade::resources::data_resource
reshade::resources::load_data_resource(unsigned short id) {
  size_t size = 0;
  if (const unsigned char *data = ReShadeResourceData(id, &size))
    return {size, data};
  // MinHook's, OpenVR's and OpenXR's licences (and off Windows the Direct3D
  // shaders): nothing of them is in this build
  static const char none[] = "Not part of this build.";
  return {sizeof(none) - 1, none};
}

#if !defined(_WIN32)
// ---- the shell (platform_utils_windows.cpp's, which Windows builds) ----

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
#endif

// ---- the runtime's input members (windows/user32_input.cpp's) ----

void reshade::runtime::next_input_frame() {
  // the window's size, over which the mouse's position is scaled to the
  // overlay's; Caps Lock as the window system has it
#if defined(_WIN32)
  RECT client = {};
  if (CReShadeHost::ms_pWindow)
    GetClientRect(static_cast<HWND>(CReShadeHost::ms_pWindow), &client);
  CReShadeHost::ms_nWindowWidth = client.right;
  CReShadeHost::ms_nWindowHeight = client.bottom;
  CReShadeHost::ms_bCapsLock = (GetKeyState(VK_CAPITAL) & 1) != 0;
#endif
  _max_mouse_position[0] = static_cast<unsigned>(CReShadeHost::ms_nWindowWidth);
  _max_mouse_position[1] =
      static_cast<unsigned>(CReShadeHost::ms_nWindowHeight);
  _keys[0x14] = (_keys[0x14] & ~0x1) | (CReShadeHost::ms_bCapsLock ? 1 : 0);
  // whether the overlay's open, for its key (PortReShadeToggleOverlay)
  CReShadeHost::ms_bOverlayOpen = _show_overlay;
#if !defined(_WIN32)
  // the overlay's clipboard is the window system's (ImGui's own is the
  // process's only; on Windows ImGui's is the system's)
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
#endif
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

#if defined(_WIN32)
// the hook manager's (hook_manager.cpp's, not built): nothing is hooked, so
// the Direct3D 12 backend calls DXGI's and the resources' own functions
bool reshade::hooks::is_hooked(hook::address) { return false; }
reshade::hook::address reshade::hooks::call(hook::address,
                                            hook::address target) {
  return target;
}

// dll_main.cpp's: the Direct3D backends ask it for features Windows 7 hasn't
// got (the game needs Windows 10 for them anyway)
bool is_windows7() {
  OSVERSIONINFOEXW windows7 = {sizeof(windows7), 6, 1};
  ULONGLONG condition = 0;
  VER_SET_CONDITION(condition, VER_MAJORVERSION, VER_LESS_EQUAL);
  VER_SET_CONDITION(condition, VER_MINORVERSION, VER_LESS_EQUAL);
  return VerifyVersionInfoW(&windows7, VER_MAJORVERSION | VER_MINORVERSION,
                            condition) != FALSE;
}
#else
// Direct3D's shader code isn't built
void reshadefx::parser::set_codegen_dxbc(unsigned int, bool, int) {}

// the OpenGL backend's window size (glad/wgl.h): the surface's
BOOL GetClientRect(void *window, RECT *rect) {
  *rect = {0, 0, CReShadeHost::ms_nWindowWidth, CReShadeHost::ms_nWindowHeight};
  return TRUE;
}
#endif

// ---- what every backend shares: the effects' depth ----

// bufready_depth's uniforms (the effects that ask whether there's a depth
// buffer, as the Generic Depth add-on sets them)
void CReShadeHost::BindDepth(reshade::runtime *runtime, uint64_t depthView) {
  const bool loading = runtime->is_loading();
  if (depthView != ms_nBoundDepth || (ms_bWasLoading && !loading)) {
    runtime->update_texture_bindings("DEPTH",
                                     reshade::api::resource_view{depthView},
                                     reshade::api::resource_view{depthView});
    bool ready = depthView != 0;
    runtime->enumerate_uniform_variables(
        nullptr,
        [](reshade::api::effect_runtime *effects,
           reshade::api::effect_uniform_variable variable, void *user) {
          char source[32] = "";
          size_t size = sizeof(source);
          if (effects->get_annotation_string_from_uniform_variable(
                  variable, "source", source, &size) &&
              std::strcmp(source, "bufready_depth") == 0)
            effects->set_uniform_value_bool(variable,
                                            *static_cast<bool *>(user));
        },
        &ready);
    ms_nBoundDepth = depthView;
  }
  ms_bWasLoading = loading;
}

size_t CReShadeHost::AddonCount() {
  size_t count = 0;
  for (const reshade::addon_info &info : reshade::addon_loaded_info)
    if (info.handle && info.handle != g_module_handle)
      count++;
  return count;
}

bool PortReShadeEffectsWanted() {
  reshade::runtime *runtime = CReShadeHost::ms_pRuntime;
  if (!runtime || runtime->is_loading() || !runtime->get_effects_state())
    return false;
  bool any = false;
  runtime->enumerate_techniques(
      nullptr,
      [](reshade::api::effect_runtime *effects,
         reshade::api::effect_technique technique, void *user) {
        if (effects->get_technique_state(technique))
          *static_cast<bool *>(user) = true;
      },
      &any);
  return any;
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

// ---- the overlay's key ([Bindings] RESHADE_OVERLAY) ----

// Home, skeleton.h's rsHOME (a number here, as UserSettings.h's
// USER_SETTINGS_KEY_NONE is rsNULL's: skeleton.h needs RenderWare's headers)
#define RESHADE_OVERLAY_DEFAULT_KEY 1015

// the key's two ways, read from sa.ini once: Key: and Key2: (the keyboard's),
// Home by default
class CReShadeOverlayKey {
public:
  static bool ms_bRead;
  static unsigned ms_anKeys[2];

  static void Read();
};
bool CReShadeOverlayKey::ms_bRead;
unsigned CReShadeOverlayKey::ms_anKeys[2] = {RESHADE_OVERLAY_DEFAULT_KEY,
                                             USER_SETTINGS_KEY_NONE};

void CReShadeOverlayKey::Read() {
  ms_bRead = true;
  std::string text, error;
  unsigned initiator[USER_SETTINGS_NUM_WAYS] = {RESHADE_OVERLAY_DEFAULT_KEY,
                                                USER_SETTINGS_KEY_NONE, 0, 0};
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
  ms_anKeys[0] = initiator[0];
  ms_anKeys[1] = initiator[1];
}

bool PortReShadeIsOverlayKey(unsigned gameKey) {
  if (!CReShadeOverlayKey::ms_bRead)
    CReShadeOverlayKey::Read();
  return gameKey != USER_SETTINGS_KEY_NONE &&
         (gameKey == CReShadeOverlayKey::ms_anKeys[0] ||
          gameKey == CReShadeOverlayKey::ms_anKeys[1]);
}

#if defined(_WIN32)
// ---- the window's messages (Windows: osw.cpp's MainWndProc), in place of
// ReShade's windows/user32_input.cpp, which reads them from hooked
// GetMessage and PeekMessage ----

// the key downs kept from the game (their ups are too, and only theirs), and
// the bytes of a character WM_CHAR gives a byte at a time (the ANSI window's
// code page, UTF-8 with the game's manifest)
class CReShadeWindowInput {
public:
  static unsigned char ms_abHiddenDown[256];
  static char ms_acPending[4];
  static int ms_nPending;

  static void Character(unsigned char byte);
};
unsigned char CReShadeWindowInput::ms_abHiddenDown[256];
char CReShadeWindowInput::ms_acPending[4];
int CReShadeWindowInput::ms_nPending;

void CReShadeWindowInput::Character(unsigned char byte) {
  reshade::runtime *runtime = CReShadeHost::ms_pRuntime;
  if (ms_nPending >= 4)
    ms_nPending = 0;
  ms_acPending[ms_nPending++] = static_cast<char>(byte);
  wchar_t wide[4];
  const int count = MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS,
                                        ms_acPending, ms_nPending, wide, 4);
  if (count <= 0)
    return; // the rest of a character's bytes to come
  ms_nPending = 0;
  const std::unique_lock<std::recursive_mutex> lock = runtime->lock_input();
  for (int i = 0; i < count; i++)
    runtime->add_text_input(wide[i]);
}

bool PortReShadeWindowMessage(void *window, unsigned message, uintptr_t wParam,
                              intptr_t lParam, unsigned gameKey) {
  reshade::runtime *runtime = CReShadeHost::ms_pRuntime;
  if (!runtime || window != CReShadeHost::ms_pWindow)
    return false;
  switch (message) {
  case WM_KEYDOWN:
  case WM_SYSKEYDOWN:
  case WM_KEYUP:
  case WM_SYSKEYUP: {
    const bool down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
    const bool repeat = down && (lParam & (1 << 30)) != 0;
    if (down && !repeat && PortReShadeIsOverlayKey(gameKey)) {
      PortReShadeToggleOverlay();
      return true;
    }
    const uint32_t key = static_cast<uint32_t>(wParam) & 0xff;
    // the generic modifier and its side (VK_LSHIFT...), as user32_input.cpp
    // gives both: Shift by its scan code, Ctrl and Alt by the extended bit
    uint32_t side = 0;
    const unsigned scanCode = (static_cast<unsigned>(lParam) >> 16) & 0xff;
    const bool extended = (lParam & (1 << 24)) != 0;
    if (key == VK_SHIFT)
      side = MapVirtualKeyW(scanCode, MAPVK_VSC_TO_VK_EX);
    else if (key == VK_CONTROL)
      side = extended ? VK_RCONTROL : VK_LCONTROL;
    else if (key == VK_MENU)
      side = extended ? VK_RMENU : VK_LMENU;
    if (!repeat) {
      PortReShadeKey(key, down);
      if (side)
        PortReShadeKey(side, down);
    }
    // a key down kept from the game keeps its up from it; the rest go on
    if (down) {
      if (!repeat)
        CReShadeWindowInput::ms_abHiddenDown[key] = PortReShadeBlocksKeyboard();
      return PortReShadeBlocksKeyboard();
    }
    const bool hidden = CReShadeWindowInput::ms_abHiddenDown[key] != 0;
    CReShadeWindowInput::ms_abHiddenDown[key] = 0;
    return hidden;
  }
  case WM_CHAR:
  case WM_SYSCHAR:
    if (wParam >= 0x20 && wParam != 0x7f)
      CReShadeWindowInput::Character(static_cast<unsigned char>(wParam));
    return PortReShadeBlocksKeyboard();
  case WM_MOUSEMOVE:
    PortReShadeMouseMove(static_cast<short>(LOWORD(lParam)),
                         static_cast<short>(HIWORD(lParam)));
    return PortReShadeBlocksMouse();
  case WM_LBUTTONDOWN:
  case WM_LBUTTONUP:
  case WM_LBUTTONDBLCLK:
    PortReShadeMouseButton(0, message != WM_LBUTTONUP);
    return PortReShadeBlocksMouse();
  case WM_RBUTTONDOWN:
  case WM_RBUTTONUP:
  case WM_RBUTTONDBLCLK:
    PortReShadeMouseButton(1, message != WM_RBUTTONUP);
    return PortReShadeBlocksMouse();
  case WM_MBUTTONDOWN:
  case WM_MBUTTONUP:
  case WM_MBUTTONDBLCLK:
    PortReShadeMouseButton(2, message != WM_MBUTTONUP);
    return PortReShadeBlocksMouse();
  case WM_XBUTTONDOWN:
  case WM_XBUTTONUP:
  case WM_XBUTTONDBLCLK:
    PortReShadeMouseButton(GET_XBUTTON_WPARAM(wParam) == XBUTTON1 ? 3 : 4,
                           message != WM_XBUTTONUP);
    return PortReShadeBlocksMouse();
  case WM_MOUSEWHEEL:
    PortReShadeMouseWheel(GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA);
    return PortReShadeBlocksMouse();
  case WM_KILLFOCUS:
    PortReShadeReleaseKeys();
    return false;
  default:
    return false;
  }
}
#endif

bool PortReShadeBlocksMouse() {
  return CReShadeHost::ms_pRuntime &&
         CReShadeHost::ms_pRuntime->is_blocking_mouse_input();
}
