#pragma once

#include <stddef.h>
#include <stdint.h>

// #5949: the PS2 asset set. There's no setting (the user, 2026-12-26): the game
// uses the PS2's map, models and textures when the player has copied their own
// PS2 disc's files (PAL SLES-52541 v1.03) into its folders, or has put them in
// a resource pack, which it tells by their contents (PS2Disc.h). The PS2's
// textures and models are decoded as they're read. Decided at start-up.
//
// Two layouts (docs/ps2-files.md):
// - copied over the game's own files: the map's files gta.dat names are given
//   "PS2:" names (Name), which CFileMgr opens from the disc's files;
// - a resource pack (<user dir>/resourcepacks/<name>/, gtasamf 0.6 and 0.7):
//   gtasamf serves the pack's archives' entries and data files in the game's,
//   so nothing is renamed. gtasamf asks the game to check each pack at its
//   start (CheckEntry), and the set is in use when the map's files in effect
//   are the accepted pack's (gtasamf_embed_data_source), alone or merged.
//
// The files the player copies:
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

  // whether the set in use is a resource pack's (IsInUse)
  static bool IsFromPack();

  // a map file gta.dat names ("DATA\MAPS\LA\LAn.IDE") as the set's name for it,
  // "PS2:..." in pBuffer (PS2Disc.h: the game's ps2 folder's fixed copy first),
  // when the set copied over the game's files is in use and the file isn't one
  // kept as PC's; else pName (a pack's set too: gtasamf serves its files)
  static const char *Name(const char *pName, char *pBuffer, size_t size);

  // CFileMgr::OpenFile's, with the set a pack's: the game's ps2 folder's fixed
  // copy of a map file that the pack serves alone, in pBuffer; else nullptr
  static const char *GetFixedCopy(const char *pName, char *pBuffer,
                                  size_t size);

  // gtasamf's check of a resource pack (gtasamf_embed_resources.check_entry,
  // at gtasamf's start): a pack holding any of the PS2 disc's map must hold all
  // of it, as the copied set must, or it's refused with the reason in pReason
  // (UTF-8, size bytes). A pack whose pack.ini says `requires = pc-map` in
  // its [sa_modern] section (sa_data_files' map fixes) is refused while the
  // PS2's map is in use; every other pack is accepted. pFolder is absolute,
  // ppFiles count paths relative to it, both UTF-8
  static bool CheckEntry(const char *pFolder, const char *const *ppFiles,
                         uint32_t count, char *pReason, size_t size);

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
  static bool ms_bFromPack;

  static const char *BaseName(const char *pName);
  static bool IsKept(const char *pName);
  static bool IsMapFile(const char *pName);
  static void Decide();
  // the set from a pack: whether the pack CheckEntry accepted is in use and
  // the map's files in effect are its
  static void DecidePack();
  // whether gtasamf's data file of this name in effect is the accepted pack's:
  // alone (bAlone), or alone or in a merge
  static bool IsServedByPack(const char *pName, bool bAlone);

  // pc-map.txt's text, the accepted packs and the helpers that take the C++
  // library's strings, which this header leaves out as PS2Disc.h does;
  // PS2Assets.cpp defines it
  struct Files;
};
