// sa.ini (#5664): UserSettings.h says what it is. Nothing here is the game's
#include "UserSettings.h"

#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../skeleton/platform_files.h" // psFileCommit, psFileMoveOver

// the Linux and macOS ports' compat header names its own fopen (a game path's
// case-insensitive lookup): this file works on real paths, as the port's
// settings.cpp did
#ifdef fopen
#undef fopen
#endif

char *InitUserDirectories(); // osw.cpp's (osw_linux.cpp's): the user folder

bool CUserSettings::SameText(const std::string &a, const char *b) {
  size_t length = strlen(b);
  if (a.size() != length)
    return false;
  for (size_t i = 0; i < length; i++) {
    if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i]))
      return false;
  }
  return true;
}

std::string CUserSettings::Trim(const std::string &text) {
  size_t first = text.find_first_not_of(" \t\r\n");
  if (first == std::string::npos)
    return "";
  size_t last = text.find_last_not_of(" \t\r\n");
  return text.substr(first, last - first + 1);
}

// the key's place in ms_aKeys, or NUM_KEYS (after every
// key) for one the game doesn't write
int CUserSettings::KeyIndex(const std::string &section,
                            const std::string &key) {
  for (int i = 0; i < NUM_KEYS; i++) {
    if (SameText(section, ms_aKeys[i].section) &&
        SameText(key, ms_aKeys[i].key))
      return i;
  }
  return NUM_KEYS;
}

const CUserSettings::KeyInfo *CUserSettings::FindSchemaKey(const char *section,
                                                           const char *key) {
  int i = KeyIndex(section, key);
  return i < NUM_KEYS ? &ms_aKeys[i] : nullptr;
}

// ---- the text file ----

void CIniDocument::Parse(const std::string &text) {
  lines.clear();
  unread.clear();
  std::string section;
  size_t start = 0;
  int number = 0;
  // a UTF-8 byte order mark, as Notepad may save one
  if (text.size() >= 3 && (unsigned char)text[0] == 0xef &&
      (unsigned char)text[1] == 0xbb && (unsigned char)text[2] == 0xbf)
    start = 3;
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos)
      end = text.size();
    Line line;
    line.text = text.substr(start, end - start);
    if (!line.text.empty() && line.text[line.text.size() - 1] == '\r')
      line.text.erase(line.text.size() - 1);
    line.header = false;
    number++;
    std::string trimmed = CUserSettings::Trim(line.text);
    if (!trimmed.empty() && trimmed[0] == '[' &&
        trimmed.find(']') != std::string::npos) {
      section = CUserSettings::Trim(trimmed.substr(1, trimmed.find(']') - 1));
      line.header = true;
    } else if (!trimmed.empty() && trimmed[0] != ';' && trimmed[0] != '#') {
      size_t equals = trimmed.find('=');
      if (equals != std::string::npos && equals > 0) {
        line.key = CUserSettings::Trim(trimmed.substr(0, equals));
        line.value = CUserSettings::Trim(trimmed.substr(equals + 1));
      } else {
        unread.push_back(number);
      }
    }
    line.section = section;
    lines.push_back(line);
    start = end + 1;
  }
}

std::string CIniDocument::Write() const {
#ifdef _WIN32
  const char *newline = "\r\n"; // Notepad's
#else
  const char *newline = "\n";
#endif
  std::string text;
  for (size_t i = 0; i < lines.size(); i++) {
    text += lines[i].text;
    text += newline;
  }
  return text;
}

int CIniDocument::FindKey(const char *section, const char *key) const {
  for (size_t i = 0; i < lines.size(); i++) {
    if (!lines[i].key.empty() &&
        CUserSettings::SameText(lines[i].section, section) &&
        CUserSettings::SameText(lines[i].key, key))
      return (int)i;
  }
  return -1;
}

int CIniDocument::FindSection(const char *section) const {
  for (size_t i = 0; i < lines.size(); i++) {
    if (lines[i].header && CUserSettings::SameText(lines[i].section, section))
      return (int)i;
  }
  return -1;
}

bool CIniDocument::Get(const char *section, const char *key,
                       std::string *value) const {
  int i = FindKey(section, key);
  if (i < 0)
    return false;
  *value = lines[i].value;
  return true;
}

bool CIniDocument::Has(const char *section, const char *key) const {
  return FindKey(section, key) >= 0;
}

void CIniDocument::Set(const char *section, const char *key,
                       const std::string &value) {
  int i = FindKey(section, key);
  if (i >= 0) {
    if (lines[i].value == value)
      return;
    lines[i].value = value;
    lines[i].text = lines[i].key + "=" + value;
    return;
  }

  int header = FindSection(section);
  if (header < 0) {
    // a section the file doesn't have: at the end, after a blank line
    if (!lines.empty() &&
        !CUserSettings::Trim(lines[lines.size() - 1].text).empty()) {
      Line blank;
      blank.header = false;
      blank.section = lines[lines.size() - 1].section;
      lines.push_back(blank);
    }
    Line line;
    line.text = std::string("[") + section + "]";
    line.section = section;
    line.header = true;
    lines.push_back(line);
    header = (int)lines.size() - 1;
  }

  // after the last key of the section that comes before it in
  // CUserSettings::ms_aKeys (a key the game doesn't write comes after them
  // all), else right after the header
  int mine = CUserSettings::KeyIndex(section, key);
  size_t at = header + 1;
  for (size_t j = header + 1; j < lines.size() && !lines[j].header; j++) {
    if (!lines[j].key.empty() &&
        CUserSettings::KeyIndex(lines[j].section, lines[j].key) <= mine)
      at = j + 1;
  }

  std::vector<Line> added;
  const CUserSettings::KeyInfo *schema =
      CUserSettings::FindSchemaKey(section, key);
  if (schema && schema->comment) {
    Line comment;
    comment.text = std::string("; ") + schema->comment;
    comment.section = lines[header].section;
    comment.header = false;
    added.push_back(comment);
  }
  Line line;
  line.text = std::string(key) + "=" + value;
  line.section = lines[header].section;
  line.key = key;
  line.value = value;
  line.header = false;
  added.push_back(line);
  lines.insert(lines.begin() + at, added.begin(), added.end());
}

void CIniDocument::Remove(const char *section, const char *key) {
  int i = FindKey(section, key);
  if (i < 0)
    return;
  lines.erase(lines.begin() + i);
  // its comment, if it's the one the game puts there
  const CUserSettings::KeyInfo *schema =
      CUserSettings::FindSchemaKey(section, key);
  if (i > 0 && schema && schema->comment &&
      lines[i - 1].text == std::string("; ") + schema->comment)
    lines.erase(lines.begin() + i - 1);
}

// ---- the keys ----

const char *const CUserSettings::ms_apSections[] = {
    "Display", "Audio",           "Controls", "Bindings",
    "Player2", "Player2Bindings", "Game",     "Port"};
const int CUserSettings::NUM_SECTIONS =
    sizeof(ms_apSections) / sizeof(ms_apSections[0]);

// each section's description, above its header in a new file
static const char *const SectionDescriptions[] = {
    // Display
    nullptr,
    // Audio
    nullptr,
    // Controls
    nullptr,
    // Bindings
    "; Each action's controls, in the order the menu lists them, separated by "
    "commas: Key:<key> and Key2:<key> (the\n"
    "; two keyboard keys an action can have), Mouse:<button> and Pad:<button>; "
    "nothing after the = for none.\n"
    "; Keys: A to Z, 0 to 9, the other characters as they are (Space and Comma "
    "by name), Esc, F1 to F12, Ins, Del,\n"
    "; Home, End, PgUp, PgDn, Up, Down, Left, Right, Num0 to Num9, Num/, Num*, "
    "Num-, Num+, Num., NumEnter, NumLock,\n"
    "; ScrollLock, Pause, Backspace, Tab, CapsLock, Enter, LShift, RShift, "
    "Shift, LCtrl, RCtrl, LAlt, RAlt, LWin,\n"
    "; RWin, Menu, or #<code> for any other. Mouse: Left, Middle, Right, "
    "WheelUp, WheelDown, X1, X2.\n"
    "; Pad (a game controller, as an Xbox pad names its buttons): B, A, X, Y, "
    "LT, RT, LB, RB, Back, LS, RS, Start,\n"
    "; DpadUp, DpadRight, DpadDown, DpadLeft, or 1 to 16 (another joypad's "
    "button numbers, PC's JOY1 to JOY16).",
    // Player2
    "; The second player's pad in the two-player games (#5954): the pad that "
    "starts a game at its 2 PLAYER pickup.",
    // Player2Bindings
    "; The second player's pad's controls: Pad:<button> only, as in "
    "[Bindings]; nothing after the = for none.",
    // Game
    nullptr,
    // Port
    "; What the game keeps for itself between starts (not settings).",
};

void CIniDocument::AddSkeleton() {
  static const char *const top =
      "; GTA: San Andreas's settings (sa_modern): the menu's settings, the "
      "controls and the builds' own settings.\n"
      "; The game reads this file when it starts and writes it again when a "
      "setting changes, so edit it while the\n"
      "; game isn't running. A value the game can't read is replaced by its "
      "default, with a line on its output.\n"
      "; docs/settings.md lists every key. Made from gta_sa.set and the "
      "registry (settings.ini on Linux and macOS)\n"
      "; when there was no sa.ini; those are no longer read.";
  std::string text = top;
  for (int i = 0; i < CUserSettings::NUM_SECTIONS; i++) {
    text += "\n\n";
    if (SectionDescriptions[i]) {
      text += SectionDescriptions[i];
      text += "\n";
    }
    text += std::string("[") + CUserSettings::ms_apSections[i] + "]";
  }
  text += "\n";
  Parse(text);
}

const CUserSettings::KeyInfo CUserSettings::ms_aKeys[] = {
    {"Display", "Renderer",
     "The renderer: d3d9, opengl or vulkan on Windows; gles2 or vulkan on "
     "Linux; metal on macOS"},
    {"Display", "Display",
     "The display (adapter) the game opens on: 0 the first, 1 the second..."},
    {"Display", "Resolution",
     "The screen's size and colour depth: <width>x<height>x<depth>, one the "
     "display has"},
    {"Display", "WindowMode",
     "fullscreen (the default), borderless (the whole monitor at the desktop's "
     "mode, the Resolution scaled to it) or"
     " windowed (a window that can be sized, first of the Resolution's size)"},
    {"Display", "SkipDeviceWindow",
     "1 starts without the device selection window (its \"Don't ask again\"), "
     "0 shows it at every start"},
    {"Display", "FrameLimit",
     "Frames a second at most: 25, 30, 60, 90, 120, 140, 300, or 0 for no "
     "limit"},
    {"Display", "VerticalSync",
     "1 waits for the display's refresh (no tearing), 0 doesn't (the least "
     "latency)"},
    {"Display", "FramePacing",
     "1 starts a frame once the last one is shown (Vulkan), 0 doesn't"},
    {"Display", "Brightness", "0 to 384"},
    {"Display", "DrawDistance",
     "Graphics' Draw Distance, 0.925 to 4.0 (PC's most was 1.8): how far each "
     "thing is drawn, as a scale on its own"
     " range, so how far detailed models reach. With DrawDistanceToFog on it "
     "still counts: each thing is drawn to"
     " whichever is further, its own range times this or where the fog hides "
     "it"},
    {"Display", "DrawDistanceToFog",
     "View Distance's Draw Into Fog: 1 also draws the map out into the "
     "fog, each thing as far as it can still"
     " be seen through it, so nothing pops in in clear air; it costs frame "
     "time (more is drawn). 0 is PC's: each"
     " thing to its own range times DrawDistance (the default)"},
    {"Display", "DrawBeyondFarClip",
     "1 (the default) draws what crosses the far clip whole, in the fog's "
     "colour past it, instead of cutting it off"
     " there with a straight edge; 0 is PC's"},
    {"Display", "FogFadeInMs",
     "Milliseconds the map's things (buildings, trees, rocks, props) fade in "
     "over when they come into range or load"
     " late, 0 to 5000 (500 the default); 0 is PC's: they appear at once"},
    {"Display", "FogFadePercent",
     "With DrawDistanceToFog, how much of its draw range a thing fades out "
     "over at the fog's edge, 0 to 50 percent"
     " (10 the default); 0 is PC's 20 m"},
    {"Display", "FogDrawPixels",
     "With DrawDistanceToFog, how many pixels a thing still shows through the "
     "fog where it starts to be drawn, 0 to"
     " 16 (3 the default; 4 was the first; 0 draws everything to the far "
     "clip): lower draws things deeper in the fog,"
     " and costs more"},
    {"Display", "GrassDistance",
     "1 to 3 times how far the grass goes: 1 is further out with "
     "DrawDistance above 1.8 (PC's most),"
     " fading out at its edge and thinning with distance, at most 500 m; it "
     "costs frame time. 0 is PC's: grass to"
     " 60-80 m whatever DrawDistance is (the default)"},
    {"Display", "FixAlphaEdges",
     "1 (the default) draws the soft edges of see-through textures (plants, "
     "bushes, grilles) after what's behind them,"
     " so they don't hide it or show a blue outline; 0 is PC's"},
    {"Display", "VisualFXQuality",
     "PC's Visual FX Quality, 0 low, 1 medium, 2 high, 3 very high: read once "
     "into the settings below when they aren't there, and kept for the builds "
     "from before"},
    {"Display", "ShadowQuality",
     "Display > Graphics' Shadow Quality: 0 disabled, 1 very low (blobs: PC's "
     "FX low), 2 low (vehicles' stencil shadows: FX medium), 3 medium-low "
     "(the player's real-time shadow: FX high), 4 medium (every ped's: FX very "
     "high, the default), 5 high (the shadow map, cascaded, softer far "
     "out), 6 very high (sharp out to the fog, with a fine near part); high "
     "and very high are medium on Direct3D"},
    {"Display", "ParticleQuality",
     "Display > Graphics' Particle Quality: 0 very low (PC's FX low), 1 low "
     "(FX "
     "medium), 2 medium (FX high and very high, the default), 3 high (the "
     "wheels' dust and sand on every frame)"},
    {"Display", "VegetationQuality",
     "Display > Graphics' Vegetation: 0 off (no grass: PC's FX low), 1 low "
     "(half its range: FX medium), 2 medium (FX high and very high, the "
     "default)"},
    {"Display", "ReflectionQuality",
     "Display > Graphics' Reflections: 0 very low (512x256 mirrors: PC's FX "
     "low), 1 low (1024x512: FX medium), 2 medium (and the cars' LODs' "
     "specular: FX high and very high, the default), 3 high (2048x1024 "
     "mirrors)"},
    {"Display", "CloudQuality",
     "Display > Graphics' Cloud Quality: 0 very low (half the volumetric "
     "clouds: PC's FX low), 1 low (66%: FX medium), 2 medium (all: FX high and "
     "very high, the default)"},
    {"Display", "Anisotropy",
     "Display > Graphics' Texture Filtering: 0 the graphics card's most (PC's "
     "at FX high and very high, the default), 1 none (FX low and medium), 2, "
     "4, 8 or 16"},
    {"Display", "Antialiasing",
     "1 none, 2 to 4 (PC's levels), 8 or 16 samples, as far as the graphics "
     "card has them"},
    {"Display", "FXAA", "1 for FXAA (with any Antialiasing), 0 for none"},
    {"Display", "SmoothGradients",
     "1 smooths the colour bands in gradients (the default), 0 is PC's 8-bit "
     "frame"},
    {"Display", "ReShade",
     "ReShade (embedded, #6241, docs/reshade.md): 1 runs ReShade's effects, "
     "its overlay ([Bindings] RESHADE_OVERLAY) and its add-ons on the Vulkan "
     "renderer (Linux x86-64, Windows) and Direct3D 11 and 12 (Windows), 0 "
     "(the default) loads nothing of it; read at the start"},
    {"Display", "PS2Visuals",
     "Display > Graphics' PS2 Visuals: 1 takes the PlayStation 2's look (its "
     "post effects and timecycp.dat's colours"
     " so far), 0 (the default) is PC's"},
    {"Display", "VectorArt",
     "Display > Graphics' Vector Map and Icons: 1 (the default) draws the "
     "radar "
     "map and the icons from vector/'s SVG files, 0 is PC's textures"},
    {"Display", "RenderScale",
     "The 3D scene's resolution over the screen's, 0.5 to 4 (1 the default): "
     "above 1 supersampled, below 1 upscaled;"
     " the HUD and the menus stay at the screen's"},
    {"Display", "CarSpawnDistance",
     "How far out the traffic and the parked cars appear and go, 1 (PC's, the "
     "default) to 3 times PC's, with as many"
     " more cars to fill it (to 70): costs frame time"},
    {"Display", "PedSpawnDistance",
     "How far out the people in the streets appear and go, 1 (PC's, the "
     "default) to 3 times PC's, with as many more"
     " peds to fill it (to 110): costs frame time"},
    {"Display", "MenuStyle",
     "1 the PlayStation 2's menu (tabs, the default), 0 PC's menu"},
    {"Display", "MipMapping", "0 or 1"},
    {"Display", "Subtitles", "0 or 1"},
    {"Display", "HUD", "0 or 1"},
    {"Display", "RadarMode", "0 the map and blips, 1 the blips only, 2 off"},
    {"Display", "MapLegend", "0 or 1"},
    {"Display", "Widescreen",
     "PC's Widescreen row: kept, not used (the game is always widescreen)"},
    {"Display", "HudAspect",
     "0 the HUD in a 4:3 box in the middle (the default), 1 at the screen's "
     "edges (Widescreen)"},
    {"Display", "HudScale",
     "The HUD's size in percent, 50 to 150 (100 the default); not the menus"},
    {"Display", "SubtitleSize",
     "The subtitles' size in percent, 50 to 200 (100 the default)"},
    {"Display", "SubtitleColour",
     "0 white (the default), 1 yellow, 2 cyan, 3 green, 4 orange, 5 pink"},
    {"Display", "SubtitleBackground",
     "0 none (the default), 1 black, 2 grey, 3 dark blue"},
    {"Display", "SubtitleOpacity",
     "The subtitles' background's opacity in percent: 25, 50, 75 (the default) "
     "or 100"},
    {"Display", "PerfOverlay",
     "Display > Other's Performance Overlay (#6075): off (the default), "
     "simple (the frame's times) or detailed (and the streaming, memory, "
     "renderer and the pools and lists); [Bindings] PERF_OVERLAY's key "
     "cycles it"},
    {"Audio", "SfxVolume", "0 to 64"},
    {"Audio", "RadioVolume", "0 to 64"},
    {"Audio", "RadioStation",
     "0 police, 1 Playback FM, 2 K-Rose, 3 K-DST, 4 Bounce FM, 5 SF-UR, 6 "
     "Radio Los Santos, 7 Radio X, 8 CSR 103.9,"
     " 9 K-Jah West, 10 Master Sounds 98.3, 11 WCTR, 12 User Track Player, 13 "
     "off"},
    {"Audio", "RadioAutoTune", "0 or 1"},
    {"Audio", "RadioEQ", "0 or 1"},
    {"Audio", "UserTrackAutoScan", "0 or 1"},
    {"Audio", "UserTrackPlayMode", "0 radio, 1 random, 2 sequential"},
    {"Audio", "LastUserTrack",
     "The user track the User Track Player played last"},
    {"Controls", "ControlMethod", "0 the mouse and keyboard, 1 a joypad"},
    {"Controls", "MouseSensitivity", "Above 0, up to 0.005"},
    {"Controls", "InvertMouse", "The menu's Invert Mouse row: 1 on, 0 off"},
    {"Controls", "SteerWithMouse", "0 or 1"},
    {"Controls", "FlyWithMouse", "0 or 1"},
    {"Controls", "MouseSmoothing",
     "Milliseconds the mouse's movement is spread over (no menu row): 0 (none) "
     "to 50"},
    {"Controls", "InvertPadLeftX", "0 or 1"},
    {"Controls", "InvertPadLeftY", "0 or 1"},
    {"Controls", "InvertPadRightX", "0 or 1"},
    {"Controls", "InvertPadRightY", "0 or 1"},
    {"Controls", "InvertPadLeftAxis", "0 or 1"},
    {"Controls", "InvertPadRightAxis", "0 or 1"},
    {"Controls", "Vibration", "1 the pad shakes, 0 it doesn't"},
    {"Controls", "StickSensitivity",
     "Joypad Settings' Stick Sensitivity: the right stick's camera and aim, 50 "
     "to 200 (percent; 100 the default, PC's)"},
    {"Controls", "PadBindingsSaved",
     "1: [Bindings]' Pad: entries are the ones set, kept even with none at "
     "all; 0 (a file from before): with no Pad: entry at all, the pad gets "
     "its default controls"},
#define BINDING(name) {"Bindings", #name, NULL}
    BINDING(PED_FIREWEAPON),
    BINDING(PED_FIREWEAPON_ALT),
    BINDING(PED_CYCLE_WEAPON_RIGHT),
    BINDING(PED_CYCLE_WEAPON_LEFT),
    BINDING(GO_FORWARD),
    BINDING(GO_BACK),
    BINDING(GO_LEFT),
    BINDING(GO_RIGHT),
    BINDING(PED_SNIPER_ZOOM_IN),
    BINDING(PED_SNIPER_ZOOM_OUT),
    BINDING(VEHICLE_ENTER_EXIT),
    BINDING(CAMERA_CHANGE_VIEW_ALL_SITUATIONS),
    BINDING(PED_JUMPING),
    BINDING(PED_SPRINT),
    BINDING(PED_LOOKBEHIND),
    BINDING(PED_DUCK),
    BINDING(PED_ANSWER_PHONE),
    BINDING(PED_WALK),
    BINDING(VEHICLE_FIREWEAPON),
    BINDING(VEHICLE_FIREWEAPON_ALT),
    BINDING(VEHICLE_STEER_LEFT),
    BINDING(VEHICLE_STEER_RIGHT),
    BINDING(VEHICLE_STEER_UP),
    BINDING(VEHICLE_STEER_DOWN),
    BINDING(VEHICLE_ACCELERATE),
    BINDING(VEHICLE_BRAKE),
    BINDING(VEHICLE_RADIO_STATION_UP),
    BINDING(VEHICLE_RADIO_STATION_DOWN),
    BINDING(VEHICLE_RADIO_TRACK_SKIP),
    BINDING(VEHICLE_HORN),
    BINDING(TOGGLE_SUBMISSIONS),
    BINDING(VEHICLE_HANDBRAKE),
    BINDING(PED_1RST_PERSON_LOOK_LEFT),
    BINDING(PED_1RST_PERSON_LOOK_RIGHT),
    BINDING(VEHICLE_LOOKLEFT),
    BINDING(VEHICLE_LOOKRIGHT),
    BINDING(VEHICLE_LOOKBEHIND),
    BINDING(VEHICLE_MOUSELOOK),
    BINDING(VEHICLE_TURRETLEFT),
    BINDING(VEHICLE_TURRETRIGHT),
    BINDING(VEHICLE_TURRETUP),
    BINDING(VEHICLE_TURRETDOWN),
    BINDING(PED_CYCLE_TARGET_LEFT),
    BINDING(PED_CYCLE_TARGET_RIGHT),
    BINDING(PED_CENTER_CAMERA_BEHIND_PLAYER),
    BINDING(PED_LOCK_TARGET),
    BINDING(NETWORK_TALK),
    BINDING(CONVERSATION_YES),
    BINDING(CONVERSATION_NO),
    BINDING(GROUP_CONTROL_FWD),
    BINDING(GROUP_CONTROL_BWD),
    BINDING(PED_1RST_PERSON_LOOK_UP),
    BINDING(PED_1RST_PERSON_LOOK_DOWN),
    BINDING(NUM_OF_1STPERSON_ACTIONS),
    BINDING(TOGGLE_DPAD),
    BINDING(SWITCH_DEBUG_CAM_ON),
    BINDING(TAKE_SCREEN_SHOT),
    BINDING(SHOW_MOUSE_POINTER_TOGGLE),
    BINDING(SWITCH_CAM_DEBUG_MENU),
    // not an action (#6075): the key that cycles the performance overlay
    // (CPerfOverlay), keyboard keys only
    {"Bindings", "PERF_OVERLAY",
     "The performance overlay's key (Off, Simple, Detailed): Key: and Key2: "
     "only, F9 by default"},
    // not an action (#6241): the key that opens and closes ReShade
    // (embedded)'s overlay (port/linux/platform/reshade_input.cpp)
    {"Bindings", "RESHADE_OVERLAY",
     "ReShade (embedded)'s overlay's key, with [Display] ReShade on: Key: and "
     "Key2: only, Home by default"},
    // the second player's pad (#5954): Controller Setup with Player 2
    // chosen. The keyboard and the mouse are always the first player's
    {"Player2", "InvertPadLeftX", "0 or 1"},
    {"Player2", "InvertPadLeftY", "0 or 1"},
    {"Player2", "InvertPadRightX", "0 or 1"},
    {"Player2", "InvertPadRightY", "0 or 1"},
    {"Player2", "InvertPadLeftAxis", "0 or 1"},
    {"Player2", "InvertPadRightAxis", "0 or 1"},
    {"Player2", "Vibration", "1 the pad shakes, 0 it doesn't"},
    {"Player2", "StickSensitivity",
     "The right stick's camera and aim, 50 to 200 (percent; 100 the default)"},
#define PLAYER2_BINDING(name) {"Player2Bindings", #name, NULL}
    PLAYER2_BINDING(PED_FIREWEAPON),
    PLAYER2_BINDING(PED_FIREWEAPON_ALT),
    PLAYER2_BINDING(PED_CYCLE_WEAPON_RIGHT),
    PLAYER2_BINDING(PED_CYCLE_WEAPON_LEFT),
    PLAYER2_BINDING(GO_FORWARD),
    PLAYER2_BINDING(GO_BACK),
    PLAYER2_BINDING(GO_LEFT),
    PLAYER2_BINDING(GO_RIGHT),
    PLAYER2_BINDING(PED_SNIPER_ZOOM_IN),
    PLAYER2_BINDING(PED_SNIPER_ZOOM_OUT),
    PLAYER2_BINDING(VEHICLE_ENTER_EXIT),
    PLAYER2_BINDING(CAMERA_CHANGE_VIEW_ALL_SITUATIONS),
    PLAYER2_BINDING(PED_JUMPING),
    PLAYER2_BINDING(PED_SPRINT),
    PLAYER2_BINDING(PED_LOOKBEHIND),
    PLAYER2_BINDING(PED_DUCK),
    PLAYER2_BINDING(PED_ANSWER_PHONE),
    PLAYER2_BINDING(PED_WALK),
    PLAYER2_BINDING(VEHICLE_FIREWEAPON),
    PLAYER2_BINDING(VEHICLE_FIREWEAPON_ALT),
    PLAYER2_BINDING(VEHICLE_STEER_LEFT),
    PLAYER2_BINDING(VEHICLE_STEER_RIGHT),
    PLAYER2_BINDING(VEHICLE_STEER_UP),
    PLAYER2_BINDING(VEHICLE_STEER_DOWN),
    PLAYER2_BINDING(VEHICLE_ACCELERATE),
    PLAYER2_BINDING(VEHICLE_BRAKE),
    PLAYER2_BINDING(VEHICLE_RADIO_STATION_UP),
    PLAYER2_BINDING(VEHICLE_RADIO_STATION_DOWN),
    PLAYER2_BINDING(VEHICLE_RADIO_TRACK_SKIP),
    PLAYER2_BINDING(VEHICLE_HORN),
    PLAYER2_BINDING(TOGGLE_SUBMISSIONS),
    PLAYER2_BINDING(VEHICLE_HANDBRAKE),
    PLAYER2_BINDING(PED_1RST_PERSON_LOOK_LEFT),
    PLAYER2_BINDING(PED_1RST_PERSON_LOOK_RIGHT),
    PLAYER2_BINDING(VEHICLE_LOOKLEFT),
    PLAYER2_BINDING(VEHICLE_LOOKRIGHT),
    PLAYER2_BINDING(VEHICLE_LOOKBEHIND),
    PLAYER2_BINDING(VEHICLE_MOUSELOOK),
    PLAYER2_BINDING(VEHICLE_TURRETLEFT),
    PLAYER2_BINDING(VEHICLE_TURRETRIGHT),
    PLAYER2_BINDING(VEHICLE_TURRETUP),
    PLAYER2_BINDING(VEHICLE_TURRETDOWN),
    PLAYER2_BINDING(PED_CYCLE_TARGET_LEFT),
    PLAYER2_BINDING(PED_CYCLE_TARGET_RIGHT),
    PLAYER2_BINDING(PED_CENTER_CAMERA_BEHIND_PLAYER),
    PLAYER2_BINDING(PED_LOCK_TARGET),
    PLAYER2_BINDING(NETWORK_TALK),
    PLAYER2_BINDING(CONVERSATION_YES),
    PLAYER2_BINDING(CONVERSATION_NO),
    PLAYER2_BINDING(GROUP_CONTROL_FWD),
    PLAYER2_BINDING(GROUP_CONTROL_BWD),
    PLAYER2_BINDING(PED_1RST_PERSON_LOOK_UP),
    PLAYER2_BINDING(PED_1RST_PERSON_LOOK_DOWN),
    PLAYER2_BINDING(NUM_OF_1STPERSON_ACTIONS),
    PLAYER2_BINDING(TOGGLE_DPAD),
    PLAYER2_BINDING(SWITCH_DEBUG_CAM_ON),
    PLAYER2_BINDING(TAKE_SCREEN_SHOT),
    PLAYER2_BINDING(SHOW_MOUSE_POINTER_TOGGLE),
    PLAYER2_BINDING(SWITCH_CAM_DEBUG_MENU),
#undef PLAYER2_BINDING
#undef BINDING
    {"Game", "Language", "English, French, German, Italian or Spanish"},
    {"Game", "SkipIntro",
     "1 skips the logos and the intro movie at the start, 0 shows them"},
    {"Game", "SavePhotosToGallery",
     "0 or 1: the camera's photos saved in the Gallery folder"},
    {"Game", "DiscordPresence",
     "1 shows what you're doing in Discord, 0 doesn't"},
    {"Game", "LogFile",
     "1 writes the game's log (what it says on its output) to gta_sa.log next "
     "to this file, made new at each start; 0"
     " (the default) doesn't"},
    {"Game", "StreamingBudgetMs",
     "Milliseconds a frame may spend loading the world's models as they stream "
     "in, 0 to 50 (3 the default); 0 is PC's"
     " one batch a frame"},
    {"Game", "SkyStreaming",
     "1 (the default) streams in what's ahead when flying high, 0 is PC's: "
     "nothing on screen is asked for above 50 m"},
    {"Game", "StreamingMemory",
     "Megabytes of the world's models kept loaded before the least used go: "
     "auto (the default) sizes it from the"
     " machine's memory and grows it as needed; or 50 (PC's) to 4096 (512 on "
     "32-bit builds)"},
    {"Game", "StreamingVehicleModels",
     "Vehicle models kept loaded before the least used go: auto (the "
     "default) follows StreamingMemory, one per"
     " 5 MB; or 22 (PC's) to 212 (every one)"},
    {"Game", "TrafficVariety",
     "Display > Other's Traffic Variety: 1 keeps more of the zone's car models "
     "loaded, changes them more often and"
     " picks those with fewer copies on the road; 0 (the default) is PC's"},
    {"Game", "KeepTrafficWhenTurning",
     "Display > Other's Keep Traffic When Turning: 1 keeps the cars and peds "
     "seen in the last 20 s when the camera turns"
     " away; 0 (the default) is PC's, which removes them 3 or 4 s after"},
    {"Game", "StreamingLookAheadMs",
     "Milliseconds ahead of a moving camera to stream in what will be in view, "
     "0 to 5000 (2000 the default); 0 is"
     " PC's"},
    {"Game", "StreamingKeepCurrentIpls",
     "1 (the default) keeps the map's sections around a fast vehicle loaded as "
     "well as those ahead, 0 is PC's: only"
     " those ahead, so above about 120 m/s one is dropped and loaded again "
     "with LOADCOL"},
    {"Game", "StreamingBigBuildingsInView",
     "1 (the default) streams in every big building and LOD on screen, 0 is "
     "PC's: only those ahead or close by"},
    {"Game", "ShowMissingAssets",
     "1 (the default) shows a checker for a texture and a MISSING box for a "
     "model the game couldn't load, 0 is PC's:"
     " nothing is drawn"},
    {"Game", "StreamingPrefetch",
     "Linux and macOS: how many of the files the streaming will read next are "
     "asked of the OS ahead, 0 to 64 (8 the"
     " default); 0 is PC's: nothing is read before it's needed"},
    {"Game", "StreamingBufferKB",
     "Kilobytes of the buffer the world's models are read into, 0 (the "
     "default: PC's, as big as the largest file) to"
     " 65536; never less than the largest file"},
    {"Game", "PoolPeds",
     "Peds the game can hold at once, read at the start: 140 (PC's) to 256 "
     "(the replay's most), 255 the default; the routes, task allocators and "
     "attractors follow it"},
    {"Game", "PoolVehicles",
     "Vehicles the game can hold at once, read at the start: 110 (PC's) to "
     "255 (the replay's most and the default)"},
    {"Game", "PoolObjects",
     "Objects the game can hold at once, read at the start: 350 (PC's) to "
     "4000, 1000 the default"},
    {"Game", "PoolEntryInfoNodes",
     "The world sectors' entries of the peds, vehicles and objects, read at "
     "the start: 500 (PC's) to 20000, 4000 the default"},
    {"Game", "PoolQuadTreeNodes",
     "The nodes of the map's quad trees, read at the start: 400 (PC's) to "
     "4000, 600 the default"},
    {"Port", "RendererNote", nullptr},
    {"Port", "RendererStarting", nullptr},
    {"Port", "CrashReportShown", nullptr},
    {"Port", "ImportedVideoMode", nullptr},
    {"Port", "WindowRect", nullptr},
};
const int CUserSettings::NUM_KEYS = sizeof(ms_aKeys) / sizeof(ms_aKeys[0]);

// the [Bindings] keys: the action names, from ms_aKeys
const char *const CUserSettings::ms_apActionNames[USER_SETTINGS_NUM_ACTIONS] = {
    "PED_FIREWEAPON",
    "PED_FIREWEAPON_ALT",
    "PED_CYCLE_WEAPON_RIGHT",
    "PED_CYCLE_WEAPON_LEFT",
    "GO_FORWARD",
    "GO_BACK",
    "GO_LEFT",
    "GO_RIGHT",
    "PED_SNIPER_ZOOM_IN",
    "PED_SNIPER_ZOOM_OUT",
    "VEHICLE_ENTER_EXIT",
    "CAMERA_CHANGE_VIEW_ALL_SITUATIONS",
    "PED_JUMPING",
    "PED_SPRINT",
    "PED_LOOKBEHIND",
    "PED_DUCK",
    "PED_ANSWER_PHONE",
    "PED_WALK",
    "VEHICLE_FIREWEAPON",
    "VEHICLE_FIREWEAPON_ALT",
    "VEHICLE_STEER_LEFT",
    "VEHICLE_STEER_RIGHT",
    "VEHICLE_STEER_UP",
    "VEHICLE_STEER_DOWN",
    "VEHICLE_ACCELERATE",
    "VEHICLE_BRAKE",
    "VEHICLE_RADIO_STATION_UP",
    "VEHICLE_RADIO_STATION_DOWN",
    "VEHICLE_RADIO_TRACK_SKIP",
    "VEHICLE_HORN",
    "TOGGLE_SUBMISSIONS",
    "VEHICLE_HANDBRAKE",
    "PED_1RST_PERSON_LOOK_LEFT",
    "PED_1RST_PERSON_LOOK_RIGHT",
    "VEHICLE_LOOKLEFT",
    "VEHICLE_LOOKRIGHT",
    "VEHICLE_LOOKBEHIND",
    "VEHICLE_MOUSELOOK",
    "VEHICLE_TURRETLEFT",
    "VEHICLE_TURRETRIGHT",
    "VEHICLE_TURRETUP",
    "VEHICLE_TURRETDOWN",
    "PED_CYCLE_TARGET_LEFT",
    "PED_CYCLE_TARGET_RIGHT",
    "PED_CENTER_CAMERA_BEHIND_PLAYER",
    "PED_LOCK_TARGET",
    "NETWORK_TALK",
    "CONVERSATION_YES",
    "CONVERSATION_NO",
    "GROUP_CONTROL_FWD",
    "GROUP_CONTROL_BWD",
    "PED_1RST_PERSON_LOOK_UP",
    "PED_1RST_PERSON_LOOK_DOWN",
    "NUM_OF_1STPERSON_ACTIONS",
    "TOGGLE_DPAD",
    "SWITCH_DEBUG_CAM_ON",
    "TAKE_SCREEN_SHOT",
    "SHOW_MOUSE_POINTER_TOGGLE",
    "SWITCH_CAM_DEBUG_MENU",
};

const int CUserSettings::ms_anFrameLimits[] = {25,  30,  60,  90,
                                               120, 140, 300, 0};
const int CUserSettings::NUM_FRAME_LIMITS =
    sizeof(ms_anFrameLimits) / sizeof(ms_anFrameLimits[0]);

bool CUserSettings::IsFrameLimit(int limit) {
  for (int i = 0; i < NUM_FRAME_LIMITS; i++) {
    if (ms_anFrameLimits[i] == limit)
      return true;
  }
  return false;
}

// ---- values as text ----

const char *const LanguageNames[USER_SETTINGS_NUM_LANGUAGES] = {
    "English", "French", "German", "Italian", "Spanish"};

std::string CUserSettings::IntText(long value) {
  char text[32];
  sprintf(text, "%ld", value);
  return text;
}

// the shortest text that reads back as the same float
std::string CUserSettings::FloatText(float value) {
  char text[64];
  for (int digits = 6; digits <= 9; digits++) {
    sprintf(text, "%.*g", digits, (double)value);
    if ((float)strtod(text, nullptr) == value)
      break;
  }
  return text;
}

bool CUserSettings::ParseInt(const std::string &text, long *value) {
  if (text.empty())
    return false;
  char *end;
  errno = 0;
  long number = strtol(text.c_str(), &end, 10);
  if (*end != '\0' || errno != 0)
    return false;
  *value = number;
  return true;
}

bool CUserSettings::ParseFloat(const std::string &text, float *value) {
  if (text.empty())
    return false;
  char *end;
  double number = strtod(text.c_str(), &end);
  // a number, not NaN or an infinity
  if (*end != '\0' || !isfinite(number))
    return false;
  *value = (float)number;
  return true;
}

void CUserSettings::SayUnread(const char *section, const char *key,
                              const std::string &value, const char *what) {
  PortLogWarn("sa.ini: [%s] %s=%s isn't %s; the default is used\n", section,
              key, value.c_str(), what);
}

// A key of the menu's: an integer from lowest to highest, a bool (0 or 1), a
// float in a range, or a name
bool CUserSettings::ReadInt(const CIniDocument &document, const char *section,
                            const char *key, long lowest, long highest,
                            int *value, bool *present) {
  std::string text;
  if (!document.Get(section, key, &text))
    return false;
  *present = true;
  long number;
  if (!ParseInt(text, &number) || number < lowest || number > highest) {
    char what[64];
    sprintf(what, "a number from %ld to %ld", lowest, highest);
    SayUnread(section, key, text, what);
    return false;
  }
  *value = (int)number;
  return true;
}

void CUserSettings::ReadBool(const CIniDocument &document, const char *section,
                             const char *key, bool *value, bool *present) {
  int number;
  if (ReadInt(document, section, key, 0, 1, &number, present))
    *value = number != 0;
}

void CUserSettings::ReadFloat(const CIniDocument &document, const char *section,
                              const char *key, float lowest, float highest,
                              float *value, bool *present) {
  std::string text;
  if (!document.Get(section, key, &text))
    return;
  *present = true;
  float number;
  // a little room for the text's rounding at the ends
  if (!ParseFloat(text, &number) || !(number >= lowest - 0.0001f) ||
      !(number <= highest + 0.0001f)) {
    char what[64];
    sprintf(what, "a number from %g to %g", (double)lowest, (double)highest);
    SayUnread(section, key, text, what);
    return;
  }
  *value = number;
}

const char *const JoyInvertKeys[6] = {
    "InvertPadLeftX",  "InvertPadLeftY",    "InvertPadRightX",
    "InvertPadRightY", "InvertPadLeftAxis", "InvertPadRightAxis"};

void CUserSettings::WriteMenuSettings(const CMenuSettings &settings,
                                      CIniDocument &document) {
  document.Set("Display", "Brightness", IntText(settings.brightness));
  document.Set("Display", "DrawDistance", FloatText(settings.lod));
  document.Set("Display", "VisualFXQuality", IntText(settings.fxQuality));
  document.Set("Display", "Antialiasing", IntText(settings.antiAliasing));
  document.Set("Display", "MipMapping", IntText(settings.mipMap));
  document.Set("Display", "Subtitles", IntText(settings.subtitles));
  document.Set("Display", "HUD", IntText(settings.hud));
  document.Set("Display", "RadarMode", IntText(settings.radarMode));
  document.Set("Display", "MapLegend", IntText(settings.legend));
  document.Set("Display", "Widescreen", IntText(settings.wideScreen));
  document.Set("Audio", "SfxVolume", IntText(settings.sfxVolume));
  document.Set("Audio", "RadioVolume", IntText(settings.musicVolume));
  document.Set("Audio", "RadioStation", IntText(settings.radioStation));
  document.Set("Audio", "RadioAutoTune", IntText(settings.autoRetune));
  document.Set("Audio", "RadioEQ", IntText(settings.bass));
  document.Set("Audio", "UserTrackAutoScan", IntText(settings.autoMediaScan));
  document.Set("Audio", "UserTrackPlayMode", IntText(settings.playMode));
  document.Set("Audio", "LastUserTrack", IntText((long)settings.lastUserTrack));
  document.Set("Controls", "ControlMethod", IntText(settings.controlMethod));
  document.Set("Controls", "MouseSensitivity", FloatText(settings.mouseAccel));
  document.Set("Controls", "InvertMouse", IntText(!settings.upAndDownInverted));
  document.Set("Controls", "SteerWithMouse", IntText(settings.mouseSteering));
  document.Set("Controls", "FlyWithMouse", IntText(settings.mouseFlying));
  for (int i = 0; i < 6; i++)
    document.Set("Controls", JoyInvertKeys[i], IntText(settings.joyInvert[i]));
  document.Set("Game", "Language",
               settings.language >= 0 &&
                       settings.language < USER_SETTINGS_NUM_LANGUAGES
                   ? std::string(LanguageNames[settings.language])
                   : IntText(settings.language));
  document.Set("Game", "SavePhotosToGallery", IntText(settings.savePhotos));
}

bool CUserSettings::ReadMenuSettings(const CIniDocument &document,
                                     CMenuSettings *settings) {
  bool present = false;
  int number;

  if (ReadInt(document, "Display", "Brightness", 0,
              USER_SETTINGS_BRIGHTNESS_MAX, &number, &present))
    settings->brightness = number;
  ReadFloat(document, "Display", "DrawDistance", USER_SETTINGS_LOD_MIN,
            USER_SETTINGS_LOD_MAX, &settings->lod, &present);
  if (ReadInt(document, "Display", "VisualFXQuality", 0,
              USER_SETTINGS_NUM_FX_QUALITIES - 1, &number, &present))
    settings->fxQuality = number;
  if (ReadInt(document, "Display", "Antialiasing", 1, 16, &number, &present))
    settings->antiAliasing = number;
  ReadBool(document, "Display", "MipMapping", &settings->mipMap, &present);
  ReadBool(document, "Display", "Subtitles", &settings->subtitles, &present);
  ReadBool(document, "Display", "HUD", &settings->hud, &present);
  if (ReadInt(document, "Display", "RadarMode", 0, 2, &number, &present))
    settings->radarMode = number;
  ReadBool(document, "Display", "MapLegend", &settings->legend, &present);
  ReadBool(document, "Display", "Widescreen", &settings->wideScreen, &present);
  if (ReadInt(document, "Audio", "SfxVolume", 0, USER_SETTINGS_VOLUME_MAX,
              &number, &present))
    settings->sfxVolume = number;
  if (ReadInt(document, "Audio", "RadioVolume", 0, USER_SETTINGS_VOLUME_MAX,
              &number, &present))
    settings->musicVolume = number;
  if (ReadInt(document, "Audio", "RadioStation", 0,
              USER_SETTINGS_NUM_RADIO_STATIONS - 1, &number, &present))
    settings->radioStation = number;
  ReadBool(document, "Audio", "RadioAutoTune", &settings->autoRetune, &present);
  ReadBool(document, "Audio", "RadioEQ", &settings->bass, &present);
  ReadBool(document, "Audio", "UserTrackAutoScan", &settings->autoMediaScan,
           &present);
  if (ReadInt(document, "Audio", "UserTrackPlayMode", 0, 2, &number, &present))
    settings->playMode = number;
  {
    std::string text;
    if (document.Get("Audio", "LastUserTrack", &text)) {
      present = true;
      char *end;
      unsigned long track = strtoul(text.c_str(), &end, 10);
      if (text.empty() || *end != '\0' || track > 0xffffffffUL)
        SayUnread("Audio", "LastUserTrack", text, "a number");
      else
        settings->lastUserTrack = (unsigned)track;
    }
  }
  if (ReadInt(document, "Controls", "ControlMethod", 0, 1, &number, &present))
    settings->controlMethod = number;
  {
    // above 0: the camera divides by nothing, but a 0 leaves the mouse dead
    float accel = settings->mouseAccel;
    ReadFloat(document, "Controls", "MouseSensitivity", 0.0f,
              USER_SETTINGS_MOUSE_ACCEL_MAX, &accel, &present);
    if (accel > 0.0f)
      settings->mouseAccel = accel;
    else
      SayUnread("Controls", "MouseSensitivity", "0", "above 0");
  }
  bool invertMouse = !settings->upAndDownInverted;
  ReadBool(document, "Controls", "InvertMouse", &invertMouse, &present);
  settings->upAndDownInverted = !invertMouse;
  ReadBool(document, "Controls", "SteerWithMouse", &settings->mouseSteering,
           &present);
  ReadBool(document, "Controls", "FlyWithMouse", &settings->mouseFlying,
           &present);
  for (int i = 0; i < 6; i++)
    ReadBool(document, "Controls", JoyInvertKeys[i], &settings->joyInvert[i],
             &present);
  {
    std::string text;
    if (document.Get("Game", "Language", &text)) {
      present = true;
      long language;
      bool found = false;
      for (int i = 0; i < USER_SETTINGS_NUM_LANGUAGES; i++) {
        if (SameText(text, LanguageNames[i])) {
          settings->language = i;
          found = true;
        }
      }
      if (!found && ParseInt(text, &language) && language >= 0 &&
          language < USER_SETTINGS_NUM_LANGUAGES) {
        settings->language = (int)language;
        found = true;
      }
      if (!found)
        SayUnread("Game", "Language", text,
                  "English, French, German, Italian or Spanish");
    }
  }
  ReadBool(document, "Game", "SavePhotosToGallery", &settings->savePhotos,
           &present);
  return present;
}

// ---- #6026: Visual FX Quality's split ----

// each FX level's settings (the user's levels, 2026-12-29): PC's FX Very High
// is Medium, and its lower levels the levels below, where they differ
void CUserSettings::GraphicsQualityFromFx(int fxQuality,
                                          CGraphicsQuality *quality) {
  static const CGraphicsQuality Levels[USER_SETTINGS_NUM_FX_QUALITIES] = {
      // shadow, particle, vegetation, reflection, cloud, anisotropy
      {1, 0, 0, 0, 0, 1}, // Low
      {2, 1, 1, 1, 1, 1}, // Medium
      {3, 2, 2, 2, 2, 0}, // High (PC's default)
      {4, 2, 2, 2, 2, 0}, // Very High
  };
  if (fxQuality < 0 || fxQuality >= USER_SETTINGS_NUM_FX_QUALITIES)
    fxQuality = USER_SETTINGS_NUM_FX_QUALITIES - 1;
  *quality = Levels[fxQuality];
}

int CUserSettings::GraphicsQualityToFx(const CGraphicsQuality &quality) {
  if (quality.particle <= 0)
    return 0;
  if (quality.particle == 1)
    return 1;
  return quality.shadow >= USER_SETTINGS_SHADOW_QUALITY_MEDIUM ? 3 : 2;
}

int CUserSettings::ReadGraphicsQuality(const CIniDocument &document,
                                       CGraphicsQuality *quality) {
  bool present = false;
  int number;
  GraphicsQualityFromFx(USER_SETTINGS_NUM_FX_QUALITIES - 1, quality); // Medium
  if (document.Has("Display", "ParticleQuality")) {
    if (ReadInt(document, "Display", "ShadowQuality", 0,
                USER_SETTINGS_NUM_SHADOW_QUALITIES - 1, &number, &present))
      quality->shadow = number;
    if (ReadInt(document, "Display", "ParticleQuality", 0,
                USER_SETTINGS_NUM_PARTICLE_QUALITIES - 1, &number, &present))
      quality->particle = number;
    if (ReadInt(document, "Display", "VegetationQuality", 0,
                USER_SETTINGS_NUM_VEGETATION_QUALITIES - 1, &number, &present))
      quality->vegetation = number;
    if (ReadInt(document, "Display", "ReflectionQuality", 0,
                USER_SETTINGS_NUM_REFLECTION_QUALITIES - 1, &number, &present))
      quality->reflection = number;
    if (ReadInt(document, "Display", "CloudQuality", 0,
                USER_SETTINGS_NUM_CLOUD_QUALITIES - 1, &number, &present))
      quality->cloud = number;
    if (ReadInt(document, "Display", "Anisotropy", 0, 16, &number, &present)) {
      if (number == 0 || number == 1 || number == 2 || number == 4 ||
          number == 8 || number == 16)
        quality->anisotropy = number;
      else
        SayUnread("Display", "Anisotropy", IntText(number),
                  "0, 1, 2, 4, 8 or 16");
    }
    return GRAPHICS_QUALITY_READ;
  }
  // a sa.ini from before: Visual FX Quality's, and the old ShadowQuality (0
  // disabled, 1 blobs, 2 as Visual FX decides, #6039's 3 and 4 the shadow
  // map, High and Very High here)
  int result = GRAPHICS_QUALITY_NEW;
  if (ReadInt(document, "Display", "VisualFXQuality", 0,
              USER_SETTINGS_NUM_FX_QUALITIES - 1, &number, &present)) {
    GraphicsQualityFromFx(number, quality);
    result = GRAPHICS_QUALITY_FROM_FX;
  }
  std::string text;
  long old;
  if (document.Get("Display", "ShadowQuality", &text) && ParseInt(text, &old)) {
    if (old == 0 || old == 1)
      quality->shadow = (int)old; // Disabled, or the blobs (Very Low)
    else if (old == 3 || old == 4)
      quality->shadow = (int)old + 2; // the map: High, Very High
    else if (old == 5 || old == 6)
      quality->shadow = (int)old; // smap7: already this scale's High, Very
                                  // High (they were dropped, so Medium)
  }
  return result;
}

void CUserSettings::WriteGraphicsQuality(const CGraphicsQuality &quality,
                                         CIniDocument &document) {
  document.Set("Display", "ShadowQuality", IntText(quality.shadow));
  document.Set("Display", "ParticleQuality", IntText(quality.particle));
  document.Set("Display", "VegetationQuality", IntText(quality.vegetation));
  document.Set("Display", "ReflectionQuality", IntText(quality.reflection));
  document.Set("Display", "CloudQuality", IntText(quality.cloud));
  document.Set("Display", "Anisotropy", IntText(quality.anisotropy));
}

// ---- the controls ----

enum {
  WAY_KEYBOARD,
  WAY_KEYBOARD2,
  WAY_MOUSE,
  WAY_PAD,
};

const char *const WayPrefixes[USER_SETTINGS_NUM_WAYS] = {"Key", "Key2", "Mouse",
                                                         "Pad"};

// RsKeyCodes from rsESC, in order
const char *const
    SpecialKeyNames[USER_SETTINGS_KEY_NONE - USER_SETTINGS_KEY_FIRST] = {
        "Esc",       "F1",    "F2",       "F3",       "F4",         "F5",
        "F6",        "F7",    "F8",       "F9",       "F10",        "F11",
        "F12",       "Ins",   "Del",      "Home",     "End",        "PgUp",
        "PgDn",      "Up",    "Down",     "Left",     "Right",      "Num/",
        "Num*",      "Num+",  "Num-",     "Num.",     "Num1",       "Num2",
        "Num3",      "Num4",  "Num5",     "NumLock",  "Num6",       "Num7",
        "Num8",      "Num9",  "Num0",     "NumEnter", "ScrollLock", "Pause",
        "Backspace", "Tab",   "CapsLock", "Enter",    "LShift",     "RShift",
        "Shift",     "LCtrl", "RCtrl",    "LAlt",     "RAlt",       "LWin",
        "RWin",      "Menu",
};

const char *const MouseNames[USER_SETTINGS_MOUSE_HIGHEST] = {
    "Left", "Middle", "Right", "WheelUp", "WheelDown", "X1", "X2"};

// JOYBUTTON_ONE on: a game controller's buttons as SDL's pads give them
// (port/linux/platform/pads_sdl2.cpp's controllerButtons, the Windows exes'
// too), named as an Xbox pad names them
const char *const PadNames[USER_SETTINGS_JOY_HIGHEST] = {
    "B",    "A",  "X",  "Y",     "LT",     "RT",        "LB",       "RB",
    "Back", "LS", "RS", "Start", "DpadUp", "DpadRight", "DpadDown", "DpadLeft"};

bool CUserSettings::IsBound(int way, unsigned initiator) {
  switch (way) {
  case WAY_KEYBOARD:
  case WAY_KEYBOARD2:
    return initiator != USER_SETTINGS_KEY_NONE;
  default:
    return initiator != 0;
  }
}

unsigned CUserSettings::Unbound(int way) {
  return way == WAY_KEYBOARD || way == WAY_KEYBOARD2 ? USER_SETTINGS_KEY_NONE
                                                     : 0;
}

std::string CUserSettings::KeyName(unsigned key) {
  char text[16];
  if (key == ' ')
    return "Space";
  if (key == ',')
    return "Comma";
  // a character as it is, but for the lower case letters, which a hand-written
  // letter isn't taken as (ParseKey takes one as the game's capital)
  if (key > ' ' && key < 127 && !(key >= 'a' && key <= 'z')) {
    text[0] = (char)key;
    text[1] = '\0';
    return text;
  }
  if (key >= USER_SETTINGS_KEY_FIRST && key < USER_SETTINGS_KEY_NONE)
    return SpecialKeyNames[key - USER_SETTINGS_KEY_FIRST];
  sprintf(text, "#%u", key);
  return text;
}

std::string CUserSettings::BindingName(int way, unsigned initiator) {
  char text[16];
  switch (way) {
  case WAY_KEYBOARD:
  case WAY_KEYBOARD2:
    return KeyName(initiator);
  case WAY_MOUSE:
    if (initiator >= 1 && initiator <= USER_SETTINGS_MOUSE_HIGHEST)
      return MouseNames[initiator - 1];
    break;
  case WAY_PAD:
    if (initiator >= 1 && initiator <= USER_SETTINGS_JOY_HIGHEST)
      return PadNames[initiator - 1];
    break;
  }
  sprintf(text, "#%u", initiator);
  return text;
}

bool CUserSettings::ParseKey(const std::string &name, unsigned *key) {
  if (name.size() == 1 && (unsigned char)name[0] > ' ' &&
      (unsigned char)name[0] < 127) {
    // a letter as the game keeps it, in capitals
    *key = (unsigned)toupper((unsigned char)name[0]);
    return true;
  }
  if (SameText(name, "Space")) {
    *key = ' ';
    return true;
  }
  if (SameText(name, "Comma")) {
    *key = ',';
    return true;
  }
  for (int i = 0; i < USER_SETTINGS_KEY_NONE - USER_SETTINGS_KEY_FIRST; i++) {
    if (SameText(name, SpecialKeyNames[i])) {
      *key = USER_SETTINGS_KEY_FIRST + i;
      return true;
    }
  }
  if (name.size() > 1 && name[0] == '#') {
    long code;
    if (ParseInt(name.substr(1), &code) && code >= 0 &&
        code < USER_SETTINGS_KEY_NONE) {
      *key = (unsigned)code;
      return true;
    }
  }
  return false;
}

bool CUserSettings::ParseButton(const std::string &name,
                                const char *const *names, unsigned highest,
                                unsigned *button) {
  for (unsigned i = 0; i < highest; i++) {
    if (SameText(name, names[i])) {
      *button = i + 1;
      return true;
    }
  }
  long number;
  std::string digits =
      name.size() > 1 && name[0] == '#' ? name.substr(1) : name;
  if (ParseInt(digits, &number) && number >= 1 && number <= (long)highest) {
    *button = (unsigned)number;
    return true;
  }
  return false;
}

std::string
CUserSettings::FormatBindings(const unsigned initiator[USER_SETTINGS_NUM_WAYS],
                              const unsigned order[USER_SETTINGS_NUM_WAYS]) {
  // the bindings by their order (one with none, which the game never makes,
  // after them)
  std::string text;
  for (unsigned place = 1; place <= USER_SETTINGS_ORDER_HIGHEST + 1; place++) {
    for (int way = 0; way < USER_SETTINGS_NUM_WAYS; way++) {
      unsigned its =
          order[way] >= 1 && order[way] <= USER_SETTINGS_ORDER_HIGHEST
              ? order[way]
              : USER_SETTINGS_ORDER_HIGHEST + 1;
      if (its != place || !IsBound(way, initiator[way]))
        continue;
      if (!text.empty())
        text += ", ";
      text += WayPrefixes[way];
      text += ":";
      text += BindingName(way, initiator[way]);
    }
  }
  return text;
}

bool CUserSettings::ParseBindings(const char *text,
                                  unsigned initiator[USER_SETTINGS_NUM_WAYS],
                                  unsigned order[USER_SETTINGS_NUM_WAYS],
                                  std::string *error) {
  unsigned newInitiator[USER_SETTINGS_NUM_WAYS];
  unsigned newOrder[USER_SETTINGS_NUM_WAYS];
  for (int way = 0; way < USER_SETTINGS_NUM_WAYS; way++) {
    newInitiator[way] = Unbound(way);
    newOrder[way] = 0;
  }

  std::string line = text;
  unsigned place = 0;
  size_t start = 0;
  while (start <= line.size()) {
    size_t end = line.find(',', start);
    if (end == std::string::npos)
      end = line.size();
    std::string part = Trim(line.substr(start, end - start));
    start = end + 1;
    if (part.empty()) {
      if (end == line.size())
        break;
      continue;
    }

    // "<way>:<name>"; a name alone is a keyboard key (the first key, else the
    // second)
    int way = -1;
    std::string name = part;
    size_t colon = part.find(':');
    if (colon != std::string::npos && colon > 0 && colon + 1 < part.size()) {
      std::string prefix = Trim(part.substr(0, colon));
      for (int i = 0; i < USER_SETTINGS_NUM_WAYS; i++) {
        if (SameText(prefix, WayPrefixes[i]))
          way = i;
      }
      if (way < 0) {
        *error = "\"" + prefix + "\" isn't Key, Key2, Mouse or Pad";
        return false;
      }
      name = Trim(part.substr(colon + 1));
    } else {
      way = IsBound(WAY_KEYBOARD, newInitiator[WAY_KEYBOARD]) ? WAY_KEYBOARD2
                                                              : WAY_KEYBOARD;
    }

    unsigned value;
    bool known =
        way == WAY_MOUSE
            ? ParseButton(name, MouseNames, USER_SETTINGS_MOUSE_HIGHEST, &value)
        : way == WAY_PAD
            ? ParseButton(name, PadNames, USER_SETTINGS_JOY_HIGHEST, &value)
            : ParseKey(name, &value);
    if (!known) {
      *error = "\"" + name + "\" isn't a " +
               (way == WAY_MOUSE ? "mouse button"
                : way == WAY_PAD ? "pad button"
                                 : "key");
      return false;
    }
    if (IsBound(way, newInitiator[way])) {
      *error = std::string(WayPrefixes[way]) +
               " is there twice (an action has one of each)";
      return false;
    }
    newInitiator[way] = value;
    newOrder[way] = ++place;
  }

  for (int way = 0; way < USER_SETTINGS_NUM_WAYS; way++) {
    initiator[way] = newInitiator[way];
    order[way] = newOrder[way];
  }
  return true;
}

// ---- gta_sa.set ----

// a reader of the file's fields in order, as CFileMgr::Read reads them; past
// the end, `whole` is false
struct CUserSettings::SetFileReader {
  const unsigned char *data;
  size_t size, at;
  bool whole;

  void Read(void *value, size_t length) {
    if (at + length > size) {
      whole = false;
      memset(value, 0, length);
      at = size;
      return;
    }
    memcpy(value, data + at, length);
    at += length;
  }
  int Int32() {
    int value; // the file's int32s are little-endian, as every platform the
               // game builds for has them
    Read(&value, 4);
    return value;
  }
  unsigned UInt32() {
    unsigned value;
    Read(&value, 4);
    return value;
  }
  float Float() {
    float value;
    Read(&value, 4);
    return value;
  }
  unsigned Byte() {
    unsigned char value;
    Read(&value, 1);
    return value;
  }
  int SignedByte() {
    signed char value;
    Read(&value, 1);
    return value;
  }
};

// Frontend.h's SETTINGS_CHECK1 to 3, and SETTINGS_FILE_VERSION
const unsigned SET_FILE_CHECK1 = 0x54, SET_FILE_CHECK2 = 0x1d,
               SET_FILE_CHECK3 = 0x5f;
const int SET_FILE_VERSION = 6;
// PCSave.cpp's TopLineEmptyFile
const char SET_FILE_EMPTY[] = "THIS FILE IS NOT VALID YET";

bool CUserSettings::IsFiniteNumber(float value) { return isfinite(value); }

void CUserSettings::ReadSetFile(const unsigned char *data, size_t size,
                                CSetFile *file) {
  memset(file, 0, sizeof(*file));
  file->exists = true;
  if (size >= sizeof(SET_FILE_EMPTY) - 1 &&
      memcmp(data, SET_FILE_EMPTY, sizeof(SET_FILE_EMPTY) - 1) == 0)
    return;

  SetFileReader reader;
  reader.data = data;
  reader.size = size;
  reader.at = 0;
  reader.whole = true;
  int version = reader.Int32();
  if (version < SET_FILE_VERSION || !reader.whole)
    return; // ControlsManager.LoadSettings takes nothing from it (and the menu
            // its defaults)

  // ControlsManager.LoadSettings: every record's action number first, then the
  // bindings
  for (int way = 0; way < USER_SETTINGS_NUM_WAYS; way++) {
    for (int action = 0; action < USER_SETTINGS_NUM_ACTIONS; action++) {
      if (reader.Int32() != action || !reader.whole)
        return;
      file->initiator[action][way] = reader.UInt32();
      file->order[action][way] = reader.UInt32();
    }
  }
  // #4427's fix in LoadSettings: a key, button or order its way of control
  // can't have is left unbound
  for (int way = 0; way < USER_SETTINGS_NUM_WAYS; way++) {
    const unsigned highest = way == WAY_MOUSE ? USER_SETTINGS_MOUSE_HIGHEST
                             : way == WAY_PAD ? USER_SETTINGS_JOY_HIGHEST
                                              : USER_SETTINGS_KEY_NONE;
    for (int action = 0; action < USER_SETTINGS_NUM_ACTIONS; action++) {
      if (file->initiator[action][way] > highest ||
          file->order[action][way] > USER_SETTINGS_ORDER_HIGHEST) {
        file->initiator[action][way] = Unbound(way);
        file->order[action][way] = 0;
      }
    }
  }
  file->controlsValid = true;

  CMenuSettings &menu = file->menu;
  unsigned bytes[16];
  menu.mouseAccel = reader.Float();
  bytes[0] = reader.Byte(); // upAndDownInverted
  bytes[1] = reader.Byte(); // mouseSteering
  bytes[2] = reader.Byte(); // mouseFlying
  menu.sfxVolume = reader.SignedByte();
  menu.musicVolume = reader.SignedByte();
  menu.radioStation = reader.SignedByte();
  menu.autoRetune = reader.Byte() != 0;
  menu.bass = reader.Byte() != 0;
  menu.brightness = reader.Int32();
  bytes[3] = reader.Byte(); // mipMap
  bytes[4] = reader.Byte(); // autoMediaScan
  menu.antiAliasing = reader.Int32();
  menu.fxQuality = reader.Int32();
  unsigned check1 = reader.Byte();
  menu.lod = reader.Float();
  menu.subtitles = reader.Byte() != 0;
  menu.wideScreen = reader.Byte() != 0;
  file->frameLimiter = reader.Byte() != 0;
  file->resolution = reader.Int32();
  menu.controlMethod = reader.SignedByte();
  menu.language = reader.SignedByte();
  menu.hud = reader.Byte() != 0;
  menu.radarMode = reader.Int32();
  menu.playMode = reader.SignedByte();
  bytes[5] = reader.Byte(); // savePhotos
  unsigned check2 = reader.Byte();
  for (int i = 0; i < 6; i++)
    bytes[6 + i] = reader.Byte(); // the joypad's inversions
  menu.legend = reader.Byte() != 0;
  menu.lastUserTrack = reader.UInt32();
  file->subSystem = reader.Int32();
  unsigned check3 = reader.Byte();

  menu.upAndDownInverted = bytes[0] != 0;
  menu.mouseSteering = bytes[1] != 0;
  menu.mouseFlying = bytes[2] != 0;
  menu.mipMap = bytes[3] != 0;
  menu.autoMediaScan = bytes[4] != 0;
  menu.savePhotos = bytes[5] != 0;
  for (int i = 0; i < 6; i++)
    menu.joyInvert[i] = bytes[6 + i] != 0;

  // LoadSettings's checks (the check bytes, and #4427's: values PC can write)
  bool savedBools = true;
  for (int i = 0; i < 12; i++)
    savedBools = savedBools && bytes[i] <= 1;
  file->menuValid =
      reader.whole && check1 == SET_FILE_CHECK1 && check2 == SET_FILE_CHECK2 &&
      check3 == SET_FILE_CHECK3 && menu.radioStation >= 0 &&
      menu.radioStation < USER_SETTINGS_NUM_RADIO_STATIONS &&
      menu.fxQuality >= 0 && menu.fxQuality < USER_SETTINGS_NUM_FX_QUALITIES &&
      IsFiniteNumber(menu.mouseAccel) && IsFiniteNumber(menu.lod) && savedBools;
}

// ---- the import ----

struct CUserSettings::NamedKey {
  const char *name; // the registry's (settings.ini's) name
  const char *section;
  const char *key;
  bool inverted; // a 0/1 kept as its opposite
  // what the setting takes: a string, a bool (0 or 1) or a number from lowest
  // to highest
  enum {
    TEXT,
    BOOL,
    NUMBER,
  } kind;
  long lowest, highest;
  // the value in sa.ini (VerticalSync's, not AllowTearing's) the game takes
  // when there's none, as its reader's default (Frontend_PC.cpp, Pad.cpp...);
  // NULL where there's no default to write (the selection window's choices)
  const char *byDefault;
};

const CUserSettings::NamedKey CUserSettings::ms_aNamedKeys[] = {
    {"Renderer", "Display", "Renderer", false, NamedKey::TEXT, 0, 0, nullptr},
    {"Adapter", "Display", "Display", false, NamedKey::NUMBER, 0, 63,
     nullptr}, // the Windows exes'
    {"Display", "Display", "Display", false, NamedKey::NUMBER, 0, 63,
     nullptr}, // the ports'
    {"VideoMode", "Display", "Resolution", false, NamedKey::TEXT, 0, 0,
     nullptr},
    {"WindowMode", "Display", "WindowMode", false, NamedKey::TEXT, 0, 0,
     "fullscreen"}, // #5808
    {"SkipDeviceWindow", "Display", "SkipDeviceWindow", false, NamedKey::BOOL,
     0, 1, "0"},
    {"FrameLimit", "Display", "FrameLimit", false, NamedKey::NUMBER, 0, 1000,
     nullptr},
    {"AllowTearing", "Display", "VerticalSync", true, NamedKey::BOOL, 0, 1,
     "1"},
    {"FramePacing", "Display", "FramePacing", false, NamedKey::BOOL, 0, 1, "0"},
    {"FXAA", "Display", "FXAA", false, NamedKey::BOOL, 0, 1, "0"},
    {"SmoothGradients", "Display", "SmoothGradients", false, NamedKey::BOOL, 0,
     1, "1"}, // on at the Medium preset too (#6026)
    {"ReShade", "Display", "ReShade", false, NamedKey::BOOL, 0, 1,
     "0"}, // #6241: ReShade (embedded), off by default
    {"PS2Visuals", "Display", "PS2Visuals", false, NamedKey::BOOL, 0, 1,
     "0"}, // #5791
    {"VectorArt", "Display", "VectorArt", false, NamedKey::BOOL, 0, 1,
     "1"}, // #5977
    {"ShadowQuality", "Display", "ShadowQuality", false, NamedKey::NUMBER, 0, 6,
     nullptr}, // #6025; #6026: ReadGraphicsQuality's, with the others
    {"RenderScale", "Display", "RenderScale", false, NamedKey::TEXT, 0, 0,
     "1.00"}, // #5816
    {"CarSpawnDistance", "Display", "CarSpawnDistance", false, NamedKey::TEXT,
     0, 0, "1.00"}, // #5824
    {"PedSpawnDistance", "Display", "PedSpawnDistance", false, NamedKey::TEXT,
     0, 0, "1.00"}, // #5824
    {"DrawDistanceToFog", "Display", "DrawDistanceToFog", false, NamedKey::BOOL,
     0, 1, "0"}, // #5729; #6026: the Medium preset's (PC's), "1" before
    // #5782: Renderer.cpp's FOG_FADE_IN_MS_DEFAULT, FOG_FADE_PERCENT_DEFAULT
    // and FOG_DRAW_PIXELS_DEFAULT
    {"FogFadeInMs", "Display", "FogFadeInMs", false, NamedKey::NUMBER, 0, 5000,
     "500"},
    {"DrawBeyondFarClip", "Display", "DrawBeyondFarClip", false, NamedKey::BOOL,
     0, 1, "1"}, // #5781
    {"FogFadePercent", "Display", "FogFadePercent", false, NamedKey::NUMBER, 0,
     50, "10"},
    {"FogDrawPixels", "Display", "FogDrawPixels", false, NamedKey::NUMBER, 0,
     16, "3"},
    {"FixAlphaEdges", "Display", "FixAlphaEdges", false, NamedKey::BOOL, 0, 1,
     "1"}, // #5749
    {"GrassDistance", "Display", "GrassDistance", false, NamedKey::TEXT, 0, 0,
     "0"}, // #5777: CPlantMgr::GetRangeScale; #6026: the Medium preset's (PC's)
    {"MenuStyle", "Display", "MenuStyle", false, NamedKey::BOOL, 0, 1,
     "1"}, // #5680
    {"HudAspect", "Display", "HudAspect", false, NamedKey::BOOL, 0, 1,
     "0"}, // Display's HUD page
    {"HudScale", "Display", "HudScale", false, NamedKey::NUMBER, 50, 150,
     "100"},
    {"PerfOverlay", "Display", "PerfOverlay", false, NamedKey::TEXT, 0, 0,
     "off"}, // #6075
    {"SubtitleSize", "Display", "SubtitleSize", false, NamedKey::NUMBER, 50,
     200, "100"},
    {"SubtitleColour", "Display", "SubtitleColour", false, NamedKey::NUMBER, 0,
     5, "0"},
    {"SubtitleBackground", "Display", "SubtitleBackground", false,
     NamedKey::NUMBER, 0, 3, "0"},
    {"SubtitleOpacity", "Display", "SubtitleOpacity", false, NamedKey::NUMBER,
     25, 100, "75"},
    {"MouseSmoothing", "Controls", "MouseSmoothing", false, NamedKey::NUMBER, 0,
     50, "0"},
    {"Vibration", "Controls", "Vibration", false, NamedKey::BOOL, 0, 1, "1"},
    // #5954: each player's right stick, and the second player's pad
    {"StickSensitivity", "Controls", "StickSensitivity", false,
     NamedKey::NUMBER, 50, 200, "100"},
    {"Player2InvertPadLeftX", "Player2", "InvertPadLeftX", false,
     NamedKey::BOOL, 0, 1, "0"},
    {"Player2InvertPadLeftY", "Player2", "InvertPadLeftY", false,
     NamedKey::BOOL, 0, 1, "0"},
    {"Player2InvertPadRightX", "Player2", "InvertPadRightX", false,
     NamedKey::BOOL, 0, 1, "0"},
    {"Player2InvertPadRightY", "Player2", "InvertPadRightY", false,
     NamedKey::BOOL, 0, 1, "0"},
    {"Player2InvertPadLeftAxis", "Player2", "InvertPadLeftAxis", false,
     NamedKey::BOOL, 0, 1, "0"},
    {"Player2InvertPadRightAxis", "Player2", "InvertPadRightAxis", false,
     NamedKey::BOOL, 0, 1, "0"},
    {"Player2Vibration", "Player2", "Vibration", false, NamedKey::BOOL, 0, 1,
     "1"},
    {"Player2StickSensitivity", "Player2", "StickSensitivity", false,
     NamedKey::NUMBER, 50, 200, "100"},
    {"SkipIntro", "Game", "SkipIntro", false, NamedKey::BOOL, 0, 1,
     "1"}, // on by default since #5683
    {"DiscordPresence", "Game", "DiscordPresence", false, NamedKey::BOOL, 0, 1,
     "1"},
    {"LogFile", "Game", "LogFile", false, NamedKey::BOOL, 0, 1,
     "0"}, // #5733: the ports' log's gta_sa.log
    {"StreamingBudgetMs", "Game", "StreamingBudgetMs", false, NamedKey::NUMBER,
     0, 50, "3"}, // #5706
    {"SkyStreaming", "Game", "SkyStreaming", false, NamedKey::BOOL, 0, 1,
     "1"}, // #5704
    // #5708, #6066: `auto` or megabytes, checked by
    // CStreamingBudget::ParseChoice (StreamingBudget.h's ranges). It replaced
    // StreamingMemoryMB (Upgrade)
    {"StreamingMemory", "Game", "StreamingMemory", false, NamedKey::TEXT, 0, 0,
     "auto"},
    // #5778, #6066: `auto` (from the budget) or 22 (PC's,
    // STREAMING_DEFAULT_VEHICLES_LOADED) to 212 (every vehicle model,
    // NUM_VEHICLE_MODEL_INFOS), checked by CStreamingBudget::ParseVehicles
    {"StreamingVehicleModels", "Game", "StreamingVehicleModels", false,
     NamedKey::TEXT, 0, 0, "auto"},
    {"TrafficVariety", "Game", "TrafficVariety", false, NamedKey::BOOL, 0, 1,
     "0"}, // #5807
    {"KeepTrafficWhenTurning", "Game", "KeepTrafficWhenTurning", false,
     NamedKey::BOOL, 0, 1, "0"}, // #5851
    // #5721: Renderer.cpp's STREAMING_LOOK_AHEAD_MS
    {"StreamingLookAheadMs", "Game", "StreamingLookAheadMs", false,
     NamedKey::NUMBER, 0, 5000, "2000"},
    {"StreamingBigBuildingsInView", "Game", "StreamingBigBuildingsInView",
     false, NamedKey::BOOL, 0, 1, "1"}, // #5721
    {"StreamingKeepCurrentIpls", "Game", "StreamingKeepCurrentIpls", false,
     NamedKey::BOOL, 0, 1, "1"}, // #5710
    {"StreamingPrefetch", "Game", "StreamingPrefetch", false, NamedKey::NUMBER,
     0, 64, "8"}, // #5705 (the ports)
    // #5712: streaming.cpp's STREAMING_BUFFER_MOST_KB; 0 is PC's size, from the
    // largest file
    {"ShowMissingAssets", "Game", "ShowMissingAssets", false, NamedKey::BOOL, 0,
     1, "1"}, // #5711, #5712
    {"StreamingBufferKB", "Game", "StreamingBufferKB", false, NamedKey::NUMBER,
     0, 65536, "0"},
    // #6062: the pools' sizes, from PC's to their most (Pools.h's _SAVED,
    // _DEFAULT and _MOST, QuadTree.h's NUM_QUADTREE_NODES*)
    {"PoolPeds", "Game", "PoolPeds", false, NamedKey::NUMBER, 140, 256, "255"},
    {"PoolVehicles", "Game", "PoolVehicles", false, NamedKey::NUMBER, 110, 255,
     "255"},
    {"PoolObjects", "Game", "PoolObjects", false, NamedKey::NUMBER, 350, 4000,
     "1000"},
    {"PoolEntryInfoNodes", "Game", "PoolEntryInfoNodes", false,
     NamedKey::NUMBER, 500, 20000, "4000"},
    {"PoolQuadTreeNodes", "Game", "PoolQuadTreeNodes", false, NamedKey::NUMBER,
     400, 4000, "600"},
    {"RendererNote", "Port", "RendererNote", false, NamedKey::TEXT, 0, 0,
     nullptr},
    {"RendererStarting", "Port", "RendererStarting", false, NamedKey::TEXT, 0,
     0, nullptr},
    {"CrashReportShown", "Port", "CrashReportShown", false, NamedKey::TEXT, 0,
     0, nullptr},
    {"WindowRect", "Port", "WindowRect", false, NamedKey::TEXT, 0, 0,
     nullptr}, // #5808: the window's place
};

const CUserSettings::NamedKey *CUserSettings::FindNamed(const char *name) {
  for (size_t i = 0; i < sizeof(ms_aNamedKeys) / sizeof(ms_aNamedKeys[0]);
       i++) {
    if (strcmp(ms_aNamedKeys[i].name, name) == 0)
      return &ms_aNamedKeys[i];
  }
  return nullptr;
}

// a 0/1 value's opposite, as the registry's AllowTearing is VerticalSync's: "1"
// for "0", "0" for anything else (both ways, a value that isn't 1 is the
// default: AllowTearing's "anything else is vertical sync on")
std::string CUserSettings::Inverted(const std::string &value) {
  return value == "1" ? "0" : value == "0" ? "1" : value;
}

void CUserSettings::GetNamedKey(const char *name, const char **section,
                                const char **key, bool *inverted) {
  const NamedKey *named = FindNamed(name);
  *section = named ? named->section : "Port";
  *key = named ? named->key : name;
  *inverted = named ? named->inverted : false;
}

void CUserSettings::Import(const std::vector<CLegacySetting> &legacy,
                           const CSetFile &setFile, CIniDocument *document) {
  document->AddSkeleton();

  std::string legacyFrameLimit;
  for (size_t i = 0; i < legacy.size(); i++) {
    const char *section, *key;
    bool inverted;
    GetNamedKey(legacy[i].name.c_str(), &section, &key, &inverted);
    if (legacy[i].name == "FrameLimit")
      legacyFrameLimit = legacy[i].value;
    // AllowTearing: "1" allows tearing (VerticalSync 0); anything else was
    // vertical sync on
    document->Set(section, key,
                  inverted ? std::string(legacy[i].value == "1" ? "0" : "1")
                           : legacy[i].value);
  }

  if (setFile.controlsValid) {
    for (int action = 0; action < USER_SETTINGS_NUM_ACTIONS; action++)
      document->Set(
          "Bindings", ms_apActionNames[action],
          FormatBindings(setFile.initiator[action], setFile.order[action]));
  }

  if (setFile.menuValid) {
    WriteMenuSettings(setFile.menu, *document);
    // the frame limit as GetFrameLimit gave it: gta_sa.set's Frame Limiter on
    // is 30, off the registry's limit
    long limit = 0;
    if (setFile.frameLimiter)
      limit = 30;
    else if (ParseInt(legacyFrameLimit, &limit) &&
             (!IsFrameLimit((int)limit) || limit == 30))
      limit = 0;
    document->Set("Display", "FrameLimit", IntText(limit));
    // the menu's resolution, a number in the mode list: its size is known once
    // the list is (the first start's psSelectDevice), unless settings.ini kept
    // it (the ports' VideoMode)
    if (setFile.resolution > 0 && !document->Has("Display", "Resolution"))
      document->Set("Port", "ImportedVideoMode", IntText(setFile.resolution));
  } else {
    // PC's defaults (the Frame Limiter on), as the game has them with no
    // gta_sa.set or a damaged one, whatever limit the registry kept
    document->Remove("Display", "FrameLimit");
    // a damaged one's: LoadSettings's defaults take the radio station Playback
    // FM, where a first start's is random
    if (setFile.exists)
      document->Set("Audio", "RadioStation", "1");
  }
}

// ---- sa.ini itself ----

bool CUserSettings::ms_bLoaded;
bool CUserSettings::ms_bChanged;
bool CUserSettings::ms_bSaidUnwritable;
// as functions' statics, so that a use from another unit's static
// initialisation finds them made
std::string &CUserSettings::GetFolderForTests() {
  static std::string folder;
  return folder;
}

CIniDocument &CUserSettings::GetStoredDocument() {
  static CIniDocument document;
  return document;
}

std::string CUserSettings::GetFolderPath(const char *name) {
  std::string folder = GetFolderForTests().empty()
                           ? std::string(InitUserDirectories())
                           : GetFolderForTests();
#ifdef _WIN32
  return folder + "\\" + name;
#else
  return folder + "/" + name;
#endif
}

bool CUserSettings::ReadWholeFile(const std::string &path, std::string *text,
                                  bool *missing) {
  *missing = false;
  FILE *file = fopen(path.c_str(), "rb");
  if (!file) {
    *missing = errno == ENOENT;
    return false;
  }
  char buffer[4096];
  size_t length;
  text->clear();
  // a short read is the end (or an error): stop there
  do {
    length = fread(buffer, 1, sizeof(buffer), file);
    text->append(buffer, length);
  } while (length == sizeof(buffer));
  fclose(file);
  return true;
}

void CUserSettings::LoadDocument() {
  std::string path = GetPath();
  std::string text;
  bool missing;
  if (ReadWholeFile(path, &text, &missing)) {
    if (text.find('\0') != std::string::npos) {
      // not a text file (a disk's damage, another program's file): kept aside
      // as sa.ini.bad, and the defaults
      std::string aside = path + ".bad";
      remove(aside.c_str());
      bool kept = rename(path.c_str(), aside.c_str()) == 0;
      PortLogWarn("sa.ini: the user folder's sa.ini isn't a text file; %s, and "
                  "the defaults are used\n",
                  kept ? "it's kept as sa.ini.bad" : "it's left as it is");
      GetStoredDocument().AddSkeleton();
      ms_bChanged = true;
      return;
    }
    GetStoredDocument().Parse(text);
    const std::vector<int> &unread = GetStoredDocument().UnreadLines();
    for (size_t i = 0; i < unread.size(); i++)
      PortLogWarn("sa.ini: line %d isn't a setting (key=value), a section or a "
                  "comment; it's kept as it is\n",
                  unread[i]);
    return;
  }
  if (!missing) {
    // there, but not readable: the defaults, and nothing imported over it
    PortLogWarn("sa.ini: the user folder's sa.ini can't be read (%s); the "
                "defaults are used\n",
                strerror(errno));
    GetStoredDocument().AddSkeleton();
    return;
  }

  // the first start with sa.ini: what gta_sa.set and the registry
  // (settings.ini) kept
  std::vector<CLegacySetting> legacy;
  ReadLegacySettings(&legacy);
  CSetFile setFile;
  std::string setText;
  memset(&setFile, 0, sizeof(setFile));
  if (ReadWholeFile(GetFolderPath("gta_sa.set"), &setText, &missing))
    ReadSetFile((const unsigned char *)setText.data(), setText.size(),
                &setFile);
  Import(legacy, setFile, &GetStoredDocument());
  ms_bChanged = true;
  PortLogInfo(
      "sa.ini: none in the user folder; made from %s and %u values of the %s\n",
      !setFile.exists     ? "no gta_sa.set"
      : setFile.menuValid ? "gta_sa.set"
      : setFile.controlsValid
          ? "gta_sa.set's controls (its settings were damaged)"
          : "no readable gta_sa.set",
      (unsigned)legacy.size(),
#ifdef _WIN32
      "registry"
#else
      "old settings.ini"
#endif
  );
}

// #6066: the keys a sa.ini from before keeps that are read differently now,
// once. [Game] StreamingMemoryMB (#5708: 50 to 1024 megabytes, 512 by default,
// which every sa.ini since got written) becomes StreamingMemory: 512, the old
// default, or a value it can't read is `auto`; a smaller one is 512 and a
// bigger one the nearest of the menu's 1024, 2048 and 4096. In the same file
// StreamingVehicleModels' 100, the old default, becomes `auto` (it follows the
// budget); another count is kept. True if it changed the document
bool CUserSettings::Upgrade(CIniDocument &document) {
  std::string text;
  if (!document.Get("Game", "StreamingMemoryMB", &text))
    return false;
  if (!document.Has("Game", "StreamingMemory")) {
    long old;
    const char *pChoice = "auto";
    if (ParseInt(text, &old) && old != 512 && old >= 50 && old <= 1024)
      pChoice = old < 768    ? "512"
                : old < 1536 ? "1024"
                : old < 3072 ? "2048"
                             : "4096";
    document.Set("Game", "StreamingMemory", pChoice);
  }
  document.Remove("Game", "StreamingMemoryMB");
  if (document.Get("Game", "StreamingVehicleModels", &text) && text == "100")
    document.Set("Game", "StreamingVehicleModels", "auto");
  return true;
}

// sa.ini read, then the ports' log file (#5733): [Game] LogFile=1 writes
// gta_sa.log next to it, from the start's first lines (kept in memory until
// now, 64 KB at most); 0, the default, drops those and writes none
void CUserSettings::Load() {
  if (ms_bLoaded)
    return;
  ms_bLoaded = true;
  LoadDocument();
  if (Upgrade(GetStoredDocument()))
    ms_bChanged = true;
  std::string logFile;
  bool logged =
      GetStoredDocument().Get("Game", "LogFile", &logFile) && logFile == "1";
  PortLogSetFile(logged ? GetFolderPath("gta_sa.log").c_str() : nullptr);
}

std::string CUserSettings::GetPath() { return GetFolderPath("sa.ini"); }

void CUserSettings::SetFolder(const char *folder) {
  GetFolderForTests() = folder ? folder : "";
  ms_bLoaded = false;
  ms_bChanged = false;
  GetStoredDocument() = CIniDocument();
}

CIniDocument &CUserSettings::GetDocument() {
  Load();
  return GetStoredDocument();
}

bool CUserSettings::Get(const char *section, const char *key,
                        std::string *value) {
  return GetDocument().Get(section, key, value);
}

void CUserSettings::Set(const char *section, const char *key,
                        const std::string &value) {
  std::string now;
  if (GetDocument().Get(section, key, &now) && now == value)
    return;
  GetStoredDocument().Set(section, key, value);
  ms_bChanged = true;
}

void CUserSettings::Remove(const char *section, const char *key) {
  if (!GetDocument().Has(section, key))
    return;
  GetStoredDocument().Remove(section, key);
  ms_bChanged = true;
}

void CUserSettings::MarkChanged() {
  Load();
  ms_bChanged = true;
}

bool CUserSettings::Save() {
  Load();
  if (!ms_bChanged)
    return true;

  // to sa.ini.new, then over sa.ini: a crash or a full disk while writing
  // leaves the old file whole
  std::string path = GetPath();
  std::string temporary = path + ".new";
  std::string text = GetStoredDocument().Write();
  FILE *file = fopen(temporary.c_str(), "wb");
  bool written = file &&
                 fwrite(text.data(), 1, text.size(), file) == text.size() &&
                 fflush(file) == 0;
  // the platform layer's (#6143): Windows' _commit and MoveFileExA, the ports'
  // fsync and rename
  if (file) {
    written = written && psFileCommit(file);
    written = fclose(file) == 0 && written;
  }
  written = written && psFileMoveOver(temporary.c_str(), path.c_str());
  if (!written) {
    if (file)
      remove(temporary.c_str());
    if (!ms_bSaidUnwritable)
      PortLogWarn("sa.ini: the user folder's sa.ini can't be written; the "
                  "settings aren't kept\n");
    ms_bSaidUnwritable = true;
    return false;
  }
  ms_bChanged = false;
  return true;
}

bool CUserSettings::HasMenuAndControls() {
  CIniDocument &settings = GetDocument();
  for (int i = 0; i < NUM_KEYS; i++) {
    const char *section = ms_aKeys[i].section;
    if ((strcmp(section, "Audio") == 0 || strcmp(section, "Bindings") == 0) &&
        !settings.Has(section, ms_aKeys[i].key))
      return false;
  }
  return true;
}

bool CUserSettings::GetNamed(const char *name, char *value, unsigned size) {
  const char *section, *key;
  bool inverted;
  GetNamedKey(name, &section, &key, &inverted);
  std::string text;
  if (size == 0 || !Get(section, key, &text))
    return false;

  // a value the setting doesn't take is said (once a start) and taken as
  // missing: the caller's default
  const NamedKey *named = FindNamed(name);
  if (named && named->kind != NamedKey::TEXT) {
    long number;
    if (!ParseInt(text, &number) || number < named->lowest ||
        number > named->highest) {
      static std::vector<std::string> said;
      bool before = false;
      for (size_t i = 0; i < said.size(); i++)
        before = before || said[i] == name;
      if (!before) {
        char what[64];
        if (named->kind == NamedKey::BOOL)
          sprintf(what, "0 or 1");
        else
          sprintf(what, "a number from %ld to %ld", named->lowest,
                  named->highest);
        SayUnread(section, key, text, what);
        said.push_back(name);
      }
      return false;
    }
  }
  if (inverted)
    text = Inverted(text);
  strncpy(value, text.c_str(), size - 1);
  value[size - 1] = '\0';
  return true;
}

void CUserSettings::FillDefaults() {
  for (size_t i = 0; i < sizeof(ms_aNamedKeys) / sizeof(ms_aNamedKeys[0]);
       i++) {
    if (ms_aNamedKeys[i].byDefault &&
        !GetDocument().Has(ms_aNamedKeys[i].section, ms_aNamedKeys[i].key))
      Set(ms_aNamedKeys[i].section, ms_aNamedKeys[i].key,
          ms_aNamedKeys[i].byDefault);
  }
}

void CUserSettings::SetNamed(const char *name, const char *value) {
  const char *section, *key;
  bool inverted;
  GetNamedKey(name, &section, &key, &inverted);
  // AllowTearing's "1" is VerticalSync 0, anything else 1
  Set(section, key,
      inverted ? std::string(strcmp(value, "1") == 0 ? "0" : "1")
               : std::string(value));
  Save();
}
