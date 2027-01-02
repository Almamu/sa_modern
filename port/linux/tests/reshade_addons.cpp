// The add-on manager's test (#6241; ReShade's addon_manager.cpp as it is, with
// the port's Win32 names): a scratch game folder with ReShade's example add-on
// 01-fps_limit, built for Linux (reshade.cmake's reshade_fps_limit), in its
// addons/, and [Display] ReShade on. Checks that the default ReShade.ini is
// written in the user folder's reshade/ with the add-ons' folder in it, that
// the add-on is loaded from there, registered itself (its NAME export read, its
// present event and its settings overlay), and is gone after the unload.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <filesystem>
#include <string>

#include "../../../src/Game/Core/UserSettings.h"
#include "../reshade/reshade_host.h"
#include "addon_manager.hpp"

// ---- what the host takes from the rest of the port ----

static std::string userFolder;
const char *PortUserDirectory() { return userFolder.c_str(); }
bool CUserSettings::GetNamed(const char *name, char *value, unsigned size) {
  if (strcmp(name, "ReShade") != 0)
    return false;
  snprintf(value, size, "1");
  return true;
}
// the overlay's key's binding (none: Home)
bool CUserSettings::Get(const char *, const char *, std::string *) {
  return false;
}
void CUserSettings::Set(const char *, const char *, const std::string &) {}
std::string CUserSettings::FormatBindings(const unsigned *, const unsigned *) {
  return "";
}
bool CUserSettings::ParseBindings(const char *, unsigned *, unsigned *,
                                  std::string *) {
  return false;
}
std::string PortWindowGetClipboardText() { return ""; }
void PortWindowSetClipboardText(const char *) {}

static int failures;
static void Check(bool ok, const char *what) {
  printf("%s: %s\n", ok ? "ok" : "FAILED", what);
  if (!ok)
    failures++;
}

int main() {
  namespace fs = std::filesystem;
  char scratch[] = "/tmp/reshade-addons-XXXXXX";
  if (!mkdtemp(scratch))
    return 1;
  const fs::path root = scratch;
  userFolder = (root / "user").string();
  fs::create_directories(root / "user");
  fs::create_directories(root / "game" / "addons");
  fs::copy_file(RESHADE_TEST_ADDON,
                root / "game" / "addons" / "fps_limit.addon");
  fs::current_path(root / "game");

  Check(PortReShadeWanted(), "[Display] ReShade is on");
  FILE *ini = fopen((root / "user" / "reshade" / "ReShade.ini").c_str(), "r");
  std::string text;
  if (ini) {
    char line[512];
    while (fgets(line, sizeof(line), ini))
      text += line;
    fclose(ini);
  }
  Check(text.find("AddonPath=" + (root / "game" / "addons").string()) !=
            std::string::npos,
        "the default ReShade.ini names the game folder's addons/");

  reshade::load_addons();
  const reshade::addon_info *loaded = nullptr;
  for (const reshade::addon_info &info : reshade::addon_loaded_info)
    if (info.name == "FPS Limiter")
      loaded = &info;
  Check(loaded != nullptr, "the add-on loaded and read its NAME");
  Check(loaded && loaded->handle != nullptr, "its module handle");
  Check(loaded && !loaded->event_callbacks.empty(),
        "it registered its present event");
  Check(loaded && loaded->settings_overlay_callback != nullptr,
        "it registered its settings overlay");
  Check(reshade::has_addon_event<reshade::addon_event::present>(),
        "the present event has a callback");
  reshade::unload_addons();
  bool gone = true;
  for (const reshade::addon_info &info : reshade::addon_loaded_info)
    gone = gone && info.name != "FPS Limiter";
  Check(gone, "the add-on is unloaded");

  fs::current_path("/");
  std::error_code error;
  fs::remove_all(root, error);
  return failures ? 1 : 0;
}
