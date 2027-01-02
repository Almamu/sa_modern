// Not PC's (#6241): the module functions of reshade_win32_compat.h, on glibc's
// dynamic linker. ReShade's add-on manager asks which module an address is in
// (GetModuleHandleExW), a module's file (GetModuleFileNameW), and an add-on
// looks for the module that exports ReShade's API (K32EnumProcessModules: the
// game, which exports it). A dlopen() handle is its struct link_map * on glibc.
#include "reshade_win32_compat.h"

#include <link.h>

#include <algorithm>
#include <string>
#include <vector>

#include <utf8/unchecked.h>

BOOL GetModuleHandleExW(DWORD flags, LPCWSTR address, HMODULE *module) {
  *module = nullptr;
  if (!(flags & GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS))
    return FALSE;
  Dl_info info;
  void *map = nullptr;
  if (!dladdr1(reinterpret_cast<const void *>(address), &info, &map,
               RTLD_DL_LINKMAP) ||
      !map)
    return FALSE;
  *module = map;
  return TRUE;
}

HMODULE GetModuleHandleW(const wchar_t *name) {
  if (!name)
    return dlopen(nullptr, RTLD_NOW | RTLD_NOLOAD);
  std::string narrow;
  for (const wchar_t *c = name; *c; c++)
    narrow += static_cast<char>(*c);
  // a module that's loaded, without a reference of its own
  HMODULE module = dlopen(narrow.c_str(), RTLD_NOW | RTLD_NOLOAD);
  if (module)
    dlclose(module);
  return module;
}

DWORD GetModuleFileNameW(HMODULE module, wchar_t *path, DWORD size) {
  std::string name;
  const link_map *map = static_cast<const link_map *>(module);
  if (!map || !map->l_name || !map->l_name[0]) {
    // the program itself
    char self[4096];
    const ssize_t length = readlink("/proc/self/exe", self, sizeof(self) - 1);
    if (length > 0)
      name.assign(self, static_cast<size_t>(length));
  } else {
    name = map->l_name;
  }
  std::wstring wide;
  utf8::unchecked::utf8to32(name.begin(), name.end(), std::back_inserter(wide));
  const DWORD length =
      static_cast<DWORD>(std::min<size_t>(wide.size(), size ? size - 1 : 0));
  std::copy_n(wide.begin(), length, path);
  if (size)
    path[length] = L'\0';
  return length;
}

extern "C" BOOL K32EnumProcessModules(HANDLE process, HMODULE *modules,
                                      DWORD size, LPDWORD needed) {
  std::vector<HMODULE> list;
  for (link_map *map =
           static_cast<link_map *>(dlopen(nullptr, RTLD_NOW | RTLD_NOLOAD));
       map; map = map->l_next)
    list.push_back(map);
  *needed = static_cast<DWORD>(list.size() * sizeof(HMODULE));
  for (size_t i = 0; i < list.size() && (i + 1) * sizeof(HMODULE) <= size; i++)
    modules[i] = list[i];
  return TRUE;
}
