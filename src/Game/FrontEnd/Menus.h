// The menu screens' table (aScreens, 0x8ce008): 0xe2 bytes a screen, twelve
// entries of 0x12 bytes from 0xa, as Android's Menus.h lays it out (the member
// names are Android's, which are its own guesses).
#pragma once

#include "../Core/dma.h"

// the menu screens, aScreens's indices. PC's follow Android's up to
// SCR_QUITTING_TO_OS, less Android's SCR_GAMEOPT after SCR_QUIT
enum {
  SCR_STATS,
  SCR_GAME,
  SCR_BRIEF,
  SCR_AUDIO,
  SCR_DISPLAY,
  SCR_MAP,
  SCR_NEWGAME,
  SCR_MISSIONPACKLIST,
  SCR_LOADMISSION,
  SCR_LOADGAME,
  SCR_DELETEGAME,
  SCR_SURETOLOAD,
  SCR_SURETODELETE,
  SCR_LOAD_WARNING,
  SCR_DELETE_WARNING,
  SCR_DELETE_SUCCESS,
  SCR_SAVEGAMELIST,
  SCR_SAVEGAMEPROCEED,
  SCR_SAVE_WARNING_SCR,
  SCR_SAVE_SUCCESS,
  SCR_LOAD_INFO,
  SCR_SAVE_INFO,
  SCR_SAVE_AND_CHEAT_SCR,
  SCR_DEFAULT_DISPLAY,
  SCR_DEFAULT_AUDIO,
  SCR_DEFAULT_CONTROLS,
  SCR_AUDIO_MP3,
  SCR_DISPLAY_ADVANCED,
  SCR_LANGUAGE,
  SCR_ERRORDELETING,
  SCR_ERRORSAVE_PC,
  SCR_ERRORLOAD_PC,
  SCR_ERROR_LOAD_CORRUPT,
  SCR_OPTIONS,
  SCR_MAINMENU,
  SCR_QUIT,
  SCR_CONTROLLER_CONFIG_PC,
  SCR_REDEFINE_CHOICE, // on foot or in a car (Android's name; aScreens's entry
                       // 37)
  SCR_CONTROLLER_REDEFINE,
  SCR_CONTROLLER_MOUSESETTINGS,
  SCR_CONTROLLER_JOYPADSETTINGS,
  SCR_PAUSEMENU,
  SCR_MAIN,
  SCR_QUITTING_TO_OS,
  // not PC's: the PlayStation 2 menu style's Controller page (#5680; the PS2's
  // screen 24, FEH_CON), which PC's table leaves empty
  SCR_PS2_CONTROLS,
  // not PC's: Display's pages (#5683; the user's layout, 2026-12-14; #6026's,
  // 2026-12-29). Display (SCR_DISPLAY) leads to Screen, Graphics (PC's
  // Advanced screen, SCR_DISPLAY_ADVANCED), View Distance, Visual Style,
  // Interface, HUD and Other; Interface, HUD and Other have their own Restore
  // Defaults (Screen's is PC's SCR_DEFAULT_DISPLAY)
  SCR_DISPLAY_SCREEN,
  SCR_DISPLAY_INTERFACE,
  SCR_DISPLAY_OTHER,
  SCR_DEFAULT_GRAPHICS,
  SCR_DEFAULT_INTERFACE,
  SCR_DEFAULT_OTHER,
  // not PC's: Display's HUD page (HUD Aspect and HUD Scale; the user's request,
  // 2026-12-14), between Interface and Other, and its Restore Defaults
  SCR_DISPLAY_HUD,
  SCR_DEFAULT_HUD,
  // not PC's: Display > Interface's Subtitles page (the subtitles' switch,
  // size, colour and background), and its Restore Defaults
  SCR_DISPLAY_SUBTITLES,
  SCR_DEFAULT_SUBTITLES,
  // not PC's: Display's View Distance page (#5824's Draw Distance page under
  // Graphics; on Display since #6026): PC's Draw Distance slider, Draw Into
  // Fog, Grass Distance, Car Spawn Distance and Pedestrian Spawn Distance. No
  // Restore Defaults, as Graphics
  SCR_DISPLAY_DRAW_DISTANCE,
  // not PC's: Display's Visual Style page (#6026): the look's choices, which
  // no graphics preset sets (PS2 Visuals, Vector Map and Icons)
  SCR_DISPLAY_LOOK,
  // not PC's: the question asked on leaving Display > Screen with a setting the
  // game reads only at the start changed (Renderer, Monitor): restart now, Yes
  // or No (restart1; the user's request, 2026-12-31)
  SCR_RESTART_ASK,
  NUM_MENU_SCREENS, // real name unknown: the tables' size
};

// a menu screen's entries, and the length of a screen's title and an entry's
// GXT key (JumpToGenericMessageScreen copies them with strncpy). Real names
// unknown: Android has the literals
#define NUM_MENU_ENTRIES 12    // real name unknown
#define MENU_TEXT_KEY_LENGTH 8 // real name unknown

// an entry's alignment (sMenuEntry's m_nAlign): DrawStandardMenus draws it
// left-aligned, right-aligned or, for anything else, centred (the table's
// centred entries have 3). Real names unknown: Android has the literals
#define MENU_ALIGN_LEFT 1   // real name unknown
#define MENU_ALIGN_RIGHT 2  // real name unknown
#define MENU_ALIGN_CENTRE 3 // real name unknown

struct sMenuEntry {
  uint8 m_nAction;                     // what selecting it does
  char m_szName[MENU_TEXT_KEY_LENGTH]; // GXT key of its text
  int8 m_nTextType;   // signed on PC: ProcessUserInput's slot test is a signed
                      // compare
  int8 m_nTargetMenu; // the screen it leads to
  // 0x0b: m_nX's alignment (was m_Unknown11, 0 in every entry and read by
  // nothing)
  int16 m_nX;
  int16 m_nY;
  // real name unknown: named from its use in DrawStandardMenus (was
  // m_Unknown10[0]; m_Unknown10[1], 0 in every entry and read by nothing, was
  // the struct's trailing alignment to 0x12)
  int8 m_nAlign;
};

using sMenuScreen = struct {
  char m_szTitle[MENU_TEXT_KEY_LENGTH];
  int8 m_nParentScreen;
  int8 m_nParentOption;
  sMenuEntry m_aEntries[NUM_MENU_ENTRIES];
};

// what a menu entry does (sMenuEntry's m_nAction): Android's, without its
// Russian, Japanese and Korean entries (ProcessPCMenuOptions's jump table), up
// to the last one PC's code shows
enum {
  MENUOPT_NONE,
  MENU_SUBTITLE,
  MENUOPT_BACK,
  MENUOPT_YES,
  MENUOPT_NO,
  MENUOPT_JUMP,
  MENUOPT_SCAN,
  MENUOPT_JUMP_MOUSEJOYPAD,
  MENUOPT_JUMP_CONTROLS_FOOT,
  MENUOPT_JUMP_CONTROLS_CAR,
  MENUOPT_CHOOSE_NEWGAME,
  MENUOPT_CHOOSE_MISSIONPACK,
  MENUOPT_LOAD_MISSION,
  MENUOPT_SELECTGAMESLOT,
  MENUOPT_NEWGAME,
  MENUOPT_LEAVESAFEHOUSE,
  MENUOPT_SELECTLOADGAMES,
  MENUOPT_SELECTDELETEGAMES,
  MENUOPT_SELECTSAVESLOT,
  MENUOPT_SWITCHABLE_START,
  MENUOPT_SKIP,
  MENUOPT_SCROLL_STATS,
  MENUOPT_ONOFF_INVERT_CONTROLS,
  MENUOPT_ONOFF_CONTDISPLAY,
  MENUOPT_ONOFF_FRAME,
  MENUOPT_ONOFF_SUBTITLES,
  MENUOPT_ONOFF_WIDESCREEN,
  MENUOPT_SLIDER_BRIGHTNESS,
  MENUOPT_SLIDER_MUSICVOLUME,
  MENUOPT_SLIDER_SFXVOLUME,
  MENUOPT_ONOFF_BASS,
  MENUOPT_AUTO_RETUNE,
  MENUOPT_CHANNEL,
  MENUOPT_ONOFF_LEGEND,
  MENUOPT_RADAR_MODE,
  MENUOPT_HUD_MODE,
  MENUOPT_LANGUAGE,
  MENUOPT_LANGUAGE_ENGLISH,
  MENUOPT_LANGUAGE_FRENCH,
  MENUOPT_LANGUAGE_GERMAN,
  MENUOPT_LANGUAGE_ITALIAN,
  MENUOPT_LANGUAGE_SPANISH,
  MENUOPT_FX_QUALITY,
  MENUOPT_ONOFF_MIPMAP,
  MENUOPT_ANTIALIASING,
  MENUOPT_CONTROL_CONFIGURATOR,
  MENUOPT_ONOFF_MS_Y_INVERSION,
  MENUOPT_ONOFF_JOY_LEFT_X_INVERSION,
  MENUOPT_ONOFF_JOY_LEFT_Y_INVERSION,
  MENUOPT_ONOFF_JOY_RIGHT_X_INVERSION,
  MENUOPT_ONOFF_JOY_RIGHT_Y_INVERSION,
  MENUOPT_ONOFF_JOY_LEFT_AXIS_INVERSION,
  MENUOPT_ONOFF_JOY_RIGHT_AXIS_INVERSION,
  MENUOPT_QUITGAME,
  MENUOPT_RESUME,
  MENUOPT_NOSELECTED,
  MENUOPT_RESOLUTION,
  MENUOPT_DEFAULT,
  MENUOPT_CONTROLMETHOD,
  MENUOPT_MOUSE_STEERING,
  MENUOPT_MOUSE_FLYING,
  MENUOPT_SLIDER_LOD,
  MENUOPT_SLIDER_MS_SPD_HORIZONTAL,
  MENUOPT_PLAY_MODE,
  MENUOPT_ONOFF_MP3_MEDIA_SCAN,
  MENUOPT_ONOFF_GALLERY,
  MENUOPT_ONOFF_VSYNC,   // Display Setup's Vertical Sync row (Frontend_PC.cpp's
                         // GetVerticalSync), not PC's
  MENUOPT_ONOFF_DISCORD, // Display Setup > Advanced's Discord Presence row
                         // (discord_presence.cpp), not PC's
  MENUOPT_ONOFF_SMOOTH_GRADIENTS, // Display Setup > Advanced's Smooth Gradients
                                  // row (Frontend_PC.cpp), not PC's
  MENUOPT_ONOFF_VIBRATION,        // Controller Setup's Vibration row: PC's
                           // m_PrefsUseVibration (Frontend_PC.cpp), not PC's
                           // row
  MENUOPT_MENU_STYLE, // Display's Menu Style row, PS2 or PC (Frontend_PS2.cpp,
                      // #5680), not PC's
  // not PC's rows of Display's pages (#5683, Frontend_PC.cpp): Screen's Monitor
  // and Frame Pacing, Other's Skip Intro
  MENUOPT_DISPLAY_MONITOR,
  MENUOPT_ONOFF_FRAME_PACING,
  MENUOPT_ONOFF_SKIP_INTRO,
  // not PC's rows of Display's HUD page (Frontend_PC.cpp,
  // CSprite2d::SetHudAnchor): HUD Aspect and HUD Scale
  MENUOPT_HUD_ASPECT,
  MENUOPT_HUD_SCALE,
  // and the Subtitles page's (Frontend_PC.cpp's GetSubtitleSetting)
  MENUOPT_SUBTITLE_SIZE,
  MENUOPT_SUBTITLE_COLOUR,
  MENUOPT_SUBTITLE_BACKGROUND,
  MENUOPT_SUBTITLE_OPACITY,
  // Display's Screen page's Start-up Window row, Show or Skip
  // (Frontend_PC.cpp's GetSkipDeviceWindow), not PC's
  MENUOPT_STARTUP_WINDOW,
  // Display's Graphics page's Draw Into Fog row, On or Off (sa.ini's
  // DrawDistanceToFog, CRenderer::GetDrawToFog, #5783), not PC's
  MENUOPT_ONOFF_DRAW_TO_FOG,
  // Display's Screen page's Display Mode row, Full Screen, Borderless or
  // Windowed (Frontend_PC.cpp's GetWindowMode, #5808), not PC's
  MENUOPT_WINDOW_MODE,
  // Display's Graphics page's Render Scale row, 50% to 400% (Frontend_PC.cpp's
  // GetRenderScale, #5816), not PC's
  MENUOPT_RENDER_SCALE,
  // Display > Graphics > Draw Distance's Car Spawn Distance and Pedestrian
  // Spawn Distance rows, 100% to 300% (CCarCtrl::GetCarSpawnDistanceSetting,
  // CPopulation::GetPedSpawnDistanceSetting; #5824), not PC's
  MENUOPT_CAR_SPAWN_DISTANCE,
  MENUOPT_PED_SPAWN_DISTANCE,
  // and its Grass Distance row, Off (PC's) or 100% to 300%
  // (CPlantMgr::GetGrassDistanceSetting; #5824), not PC's
  MENUOPT_GRASS_DISTANCE,
  // Display > Other's Traffic Variety row, On or Off (sa.ini's TrafficVariety,
  // CStreaming::ms_bTrafficVariety; #5807), not PC's
  MENUOPT_ONOFF_TRAFFIC_VARIETY,
  // Display > Other's Keep Traffic When Turning row, On or Off (sa.ini's
  // KeepTrafficWhenTurning, CCarCtrl::GetKeepTrafficSetting; #5851), not PC's
  MENUOPT_ONOFF_KEEP_TRAFFIC,
  // Display > Graphics' PS2 Visuals row, On or Off (sa.ini's PS2Visuals,
  // GetPS2Visuals; #5791), not PC's
  MENUOPT_ONOFF_PS2_VISUALS,
  // Display > Graphics' Vector Map and Icons row, On or Off (sa.ini's
  // VectorArt, GetVectorArt; #5977), not PC's
  MENUOPT_ONOFF_VECTOR_ART,
  // Display > Graphics' Shadow Quality row, Disabled, Low or Medium (Original)
  // (sa.ini's ShadowQuality, CGraphicsQualityMgr::GetShadowQuality; #6025), not
  // PC's
  MENUOPT_SHADOW_QUALITY,
  // Controller Setup's Player row, 1 or 2, whose settings the page shows
  // (CPlayerPads::ShowInMenu; #5954), and Joypad Settings' Stick Sensitivity,
  // 50% to 200% (CPlayerPads; #5954), not PC's
  MENUOPT_PLAYER_SELECT,
  MENUOPT_STICK_SENSITIVITY,
  // Display > Graphics' rows for Visual FX Quality's split settings (#6026,
  // GraphicsQuality.h), and Display > Screen's Renderer row (the renderer for
  // the next start, as the start-up window chooses it), not PC's
  MENUOPT_PARTICLE_QUALITY,
  MENUOPT_VEGETATION_QUALITY,
  MENUOPT_REFLECTION_QUALITY,
  MENUOPT_CLOUD_QUALITY,
  MENUOPT_TEXTURE_FILTERING,
  MENUOPT_RENDERER,
  // Display > Graphics' Graphics Preset row (#6026, Frontend_PC.cpp's
  // GraphicsPresets), not PC's
  MENUOPT_GRAPHICS_PRESET,
  // Display > View Distance's Streaming Memory row, Auto, 512 MB, 1 GB, 2 GB or
  // 4 GB (sa.ini's StreamingMemory, CStreaming::GetMemoryChoice; #6066), not
  // PC's
  MENUOPT_STREAMING_MEMORY,
  // Display > Other's Performance Overlay row, Off, Simple or Detailed
  // (sa.ini's PerfOverlay, CPerfOverlay; #6075), not PC's
  MENUOPT_PERF_OVERLAY,
  // the restart question's Yes (SCR_RESTART_ASK): the game quits as Quit Game
  // does and starts again (CMenuManager::ms_bRestartAfterQuit, psRelaunch),
  // not PC's
  MENUOPT_RESTART_GAME,
};

// what a menu entry shows (sMenuEntry's m_nTextType): Android's up to the
// slots. PC has no SLOTAUTO and CP slots, so its TI_OPTION is 12
// (ProcessUserInput)
enum {
  TI_STRING,
  TI_SLOT1,
  TI_SLOT2,
  TI_SLOT3,
  TI_SLOT4,
  TI_SLOT5,
  TI_SLOT6,
  TI_SLOT7,
  TI_SLOT8,
  TI_MPACK,
  TI_MOUSEJOYPAD,
  TI_ENTER,
  TI_OPTION,
};

// The menus' screens: PC's table (Menus.cpp), or with the PlayStation 2 menu
// style (#5680) the PS2 one (Frontend_PS2.cpp), which is PC's with the PS2's
// pages in place of PC's. aScreens points at the one in use
extern "C" sMenuScreen aScreensPC[NUM_MENU_SCREENS];
extern "C" sMenuScreen *aScreens;
