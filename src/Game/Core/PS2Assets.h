#pragma once

#include <stddef.h>

// #5949: the PS2 asset set. There's no setting (the user, 2026-12-26): the game
// uses the PS2's map, models and textures when the player has copied their own
// PS2 disc's files (PAL SLES-52541 v1.03) into its folders, which it tells by
// their contents (PS2Disc.h). The PS2's textures and models are decoded as
// they're read. Decided at start-up.
//
// The files the player copies (docs/ps2-files.md):
// - models\gta3.img, gta_int.img, cutscene.img and player.img;
// - data\maps (its IDE and IPL files, the PS2's cull.ipl too);
// - data\plants.dat.
// The map is all or nothing: its IDs tie gta3.img, gta_int.img and every IDE
// and IPL together, so a folder with some of them the PS2's and some PC's
// stops the game with a message naming the files, as a broken gta3.img does.
// cutscene.img, player.img and plants.dat are read whichever they are.
//
// Kept as PC's: the occlusion, tunnels.ipl, audiozon.ipl, seabed.ipl's draw
// distance boxes (the PS2's are skipped), object.dat, popcycle.dat, the car
// recordings, the script, the fonts, the texts and the audio. Where one of
// those is the disc's (a copy of the whole folder), the log says so. PC's draw
// distances, from assets' data\pc-map.txt, apply where the PS2's are shorter.

// #6145: was free functions (PS2AssetsInUse and the others) and file-scope
// state
class CPS2Assets {
public:
  // whether the game uses the PS2 asset set; decided at the first call, which
  // the start-up makes
  static bool IsInUse();

  // a map file gta.dat names ("DATA\MAPS\LA\LAn.IDE") as the set's name for it,
  // "PS2:..." in pBuffer (PS2Disc.h: the game's ps2 folder's fixed copy first),
  // when the set is in use and the file isn't one kept as PC's; else pName
  static const char *Name(const char *pName, char *pBuffer, size_t size);

  // LoadLevel's, once the IDEs are loaded: each model of the PS2's whose draw
  // distance is shorter than the same model's in PC's map takes PC's
  static void ApplyPcDrawDistances();

  // LoadScene's: whether a file's tcyc lines are left out (seabed.ipl's, with
  // the set in use)
  static bool SkipTimeCycleBoxes(const char *pFilename);

  // the text of assets' data\pc-map.txt (tools/ps2-tables.py), read once; empty
  // when the game's folder hasn't it
  static const char *PcMap(size_t *pSize);

private:
  static bool ms_bDecided;
  static bool ms_bInUse;
  static bool ms_bPcMapRead;

  static const char *BaseName(const char *pName);
  static bool IsKept(const char *pName);
  static bool IsMapFile(const char *pName);
  static void Decide();

  // pc-map.txt's text and the helpers that take the C++ library's strings,
  // which this header leaves out as PS2Disc.h does; PS2Assets.cpp defines it
  struct Files;
};
