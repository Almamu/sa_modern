// Not PC's (#6241): the Win32 names ReShade's runtime and its add-ons use
// (thirdparty/reshade-6.9.1, docs/reshade.md), as our own implementations on
// POSIX, so that ReShade's source stays upstream's. Forced into every ReShade
// unit and every add-on built for the port (-include), and read through the
// stand-in <Windows.h> and its neighbours in include/.
//
// Only what ReShade's embedded build calls is here: files (_wfsopen), the
// clock (localtime_s, GetTickCount), the environment (getenv_s), modules
// (dlopen under LoadLibraryExW and the rest, for the add-on manager), reference
// counts and the names the headers spell with __declspec. An add-on's DllMain
// becomes an ELF constructor and destructor (the end of this file). What the
// game supplies instead of ReShade's Windows files is reshade_host.cpp's.
#pragma once

#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cwchar>

#include <dlfcn.h>
#include <pthread.h>
#include <sys/time.h>
#include <unistd.h>

// libstdc++ before GCC 14 (Ubuntu 24.04's 13) has no std::powf, which C++17
// names and ReShade's runtime.cpp calls
#if defined(__GLIBCXX__) && defined(_GLIBCXX_RELEASE) && _GLIBCXX_RELEASE < 14
namespace std {
using ::powf;
} // namespace std
#endif

// ---- the C library's extensions ----

#define SH_DENYNO 0x40
#define SH_DENYWR 0x20

// _wfsopen's path is a std::filesystem::path's c_str(), a char string on POSIX;
// the share mode is advisory there, so it's left out
inline FILE *_wfsopen(const char *path, const wchar_t *mode, int shareFlag) {
  char narrow[8] = {};
  for (int i = 0; i < 7 && mode[i]; i++)
    narrow[i] = static_cast<char>(mode[i]);
  return std::fopen(path, narrow);
}

inline int localtime_s(struct tm *result, const time_t *time) {
  return localtime_r(time, result) ? 0 : EINVAL;
}

// the host's folders (reshade_host.cpp) answer for their own names, then the
// environment: ReShade's paths expand %NAME% through this
int ReShadeHostGetVariable(const char *name, char *value, size_t size,
                           size_t *length);
inline int getenv_s(size_t *length, char *value, size_t size,
                    const char *name) {
  return ReShadeHostGetVariable(name, value, size, length);
}

// ---- base types ----

#define WINAPI
#define APIENTRY
#define CALLBACK
#define TRUE 1
#define FALSE 0

using BOOL = int;
using BYTE = uint8_t;
using WORD = uint16_t;
using DWORD = uint32_t;
using UINT = uint32_t;
using LPDWORD = uint32_t *;
using LONG = long;
using ULONG = unsigned long;
using LPVOID = void *;
using HANDLE = void *;
using HMODULE = void *;
using HINSTANCE = HMODULE;
using WCHAR = wchar_t;
using LPCWSTR = const wchar_t *;
using LPCSTR = const char *;

#define INVALID_HANDLE_VALUE                                                   \
  (reinterpret_cast<HANDLE>(static_cast<intptr_t>(-1)))
#define ARRAYSIZE(a) (sizeof(a) / sizeof((a)[0]))
#define LOWORD(l) (static_cast<WORD>(static_cast<uintptr_t>(l) & 0xffff))
#define HIWORD(l)                                                              \
  (static_cast<WORD>((static_cast<uintptr_t>(l) >> 16) & 0xffff))
#define LOBYTE(w) (static_cast<BYTE>(static_cast<uintptr_t>(w) & 0xff))

// __declspec(x) as RESHADE_DECLSPEC_x: an export is a default-visibility
// symbol, the rest are MSVC's hints
#define __declspec(x) RESHADE_DECLSPEC_##x
#define RESHADE_DECLSPEC_dllexport __attribute__((visibility("default")))
#define RESHADE_DECLSPEC_dllimport
#define RESHADE_DECLSPEC_novtable
#define RESHADE_DECLSPEC_uuid(s)

// ---- threads, time, errors ----

inline unsigned long InterlockedIncrement(volatile unsigned long *value) {
  return __atomic_add_fetch(value, 1, __ATOMIC_SEQ_CST);
}
inline unsigned long InterlockedDecrement(volatile unsigned long *value) {
  return __atomic_sub_fetch(value, 1, __ATOMIC_SEQ_CST);
}
inline DWORD GetLastError() { return static_cast<DWORD>(errno); }
#define ERROR_DLL_INIT_FAILED 1114
inline void Sleep(DWORD milliseconds) { usleep(milliseconds * 1000u); }
inline HANDLE GetCurrentProcess() { return INVALID_HANDLE_VALUE; }
// milliseconds of a monotonic clock, as GetTickCount's since the start
inline DWORD GetTickCount() {
  timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return static_cast<DWORD>(static_cast<uint64_t>(now.tv_sec) * 1000u +
                            static_cast<uint64_t>(now.tv_nsec) / 1000000u);
}

// ---- modules: an HMODULE is a dlopen() handle (glibc's struct link_map *)
// ----

inline void *GetProcAddress(HMODULE module, const char *name) {
  return dlsym(module, name);
}
inline BOOL FreeLibrary(HMODULE module) { return dlclose(module) == 0; }
#define LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR 0x100
#define LOAD_LIBRARY_SEARCH_DEFAULT_DIRS 0x1000
// an add-on's own symbols stay its own (RTLD_LOCAL); it finds ReShade's API in
// the game's exported ones (reshade.hpp's get_reshade_module_handle)
inline HMODULE LoadLibraryExW(const char *path, HANDLE file, DWORD flags) {
  return dlopen(path, RTLD_NOW | RTLD_LOCAL);
}
inline HMODULE LoadLibraryW(const char *path) {
  return dlopen(path, RTLD_NOW | RTLD_LOCAL);
}
#define GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS 0x4
#define GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT 0x2
// reshade_win32_compat.cpp's
BOOL GetModuleHandleExW(DWORD flags, LPCWSTR address, HMODULE *module);
HMODULE GetModuleHandleW(const wchar_t *name);
DWORD GetModuleFileNameW(HMODULE module, wchar_t *path, DWORD size);
// (the game's, exported: add-ons call it)
extern "C" __attribute__((visibility("default"))) BOOL K32EnumProcessModules(
    HANDLE process, HMODULE *modules, DWORD size, LPDWORD needed);

// an ELF file has no version resource: the add-on list shows none
struct VS_FIXEDFILEINFO {
  DWORD dwSignature, dwStrucVersion, dwFileVersionMS, dwFileVersionLS,
      dwProductVersionMS, dwProductVersionLS, dwFileFlagsMask, dwFileFlags,
      dwFileOS, dwFileType, dwFileSubtype, dwFileDateMS, dwFileDateLS;
};
inline DWORD GetFileVersionInfoSizeW(const char *path, DWORD *handle) {
  if (handle)
    *handle = 0;
  return 0;
}
inline BOOL GetFileVersionInfoW(const char *path, DWORD handle, DWORD size,
                                void *data) {
  return FALSE;
}
inline BOOL VerQueryValueA(const void *block, const char *name, LPVOID *value,
                           UINT *size) {
  return FALSE;
}
inline BOOL VerQueryValueW(const void *block, const wchar_t *name,
                           LPVOID *value, UINT *size) {
  return FALSE;
}

// ---- COM and the rest the headers name (only on Direct3D's paths) ----

struct IUnknown {
  virtual long QueryInterface(const void *id, void **object) = 0;
  virtual ULONG AddRef() = 0;
  virtual ULONG Release() = 0;
};

inline unsigned char BitScanReverse(DWORD *index, DWORD mask) {
  if (!mask)
    return 0;
  *index = 31u - static_cast<DWORD>(__builtin_clz(mask));
  return 1;
}

// the OpenGL backend's display enumeration (the GPU's vendor and device): none
struct DISPLAY_DEVICEA {
  DWORD cb;
  char DeviceName[32];
  char DeviceString[128];
  DWORD StateFlags;
  char DeviceID[128];
  char DeviceKey[128];
};
#define DISPLAY_DEVICE_PRIMARY_DEVICE 0x4
inline BOOL EnumDisplayDevicesA(const char *device, DWORD index,
                                DISPLAY_DEVICEA *displayDevice, DWORD flags) {
  return FALSE;
}

// ---- an add-on's DllMain: called by an ELF constructor and destructor ----

#define DLL_PROCESS_DETACH 0
#define DLL_PROCESS_ATTACH 1
#define DLL_THREAD_ATTACH 2
#define DLL_THREAD_DETACH 3
#if !defined(RESHADE_API_LIBRARY_EXPORT) && !defined(RESHADE_COMPAT_NO_DLLMAIN)
#include <link.h>
BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved);
// the add-on's own handle: its link_map, found from an address in it (static:
// each add-on's own copy)
static inline HMODULE ReShadeCompatSelfModule() {
  Dl_info info;
  void *map = nullptr;
  dladdr1(reinterpret_cast<void *>(&ReShadeCompatSelfModule), &info, &map,
          RTLD_DL_LINKMAP);
  return map;
}
__attribute__((constructor)) static void ReShadeCompatAttach() {
  DllMain(ReShadeCompatSelfModule(), DLL_PROCESS_ATTACH, nullptr);
}
__attribute__((destructor)) static void ReShadeCompatDetach() {
  DllMain(ReShadeCompatSelfModule(), DLL_PROCESS_DETACH, nullptr);
}
#endif
