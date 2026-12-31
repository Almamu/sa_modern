#pragma once

#include <stddef.h>
#include <stdint.h>

// #5949: the player's own PlayStation 2 files of the game (from their PAL
// SLES-52541 v1.03 disc), copied into the game's own folders. There's no
// setting: the game recognises the files by their contents. Nothing of the
// disc is shipped.
//
// The PS2 asset set is in use when models\gta3.img is the PS2's (its size, its
// entry count and the SHA-1 of its directory). PS2Assets.h then checks that the
// rest of the map is the PS2's too.
//
// A map file of the set is named with the prefix "PS2:" (PS2:DATA\MAPS\...),
// short enough for the game's fixed buffers. CFileMgr's and the CdStreams'
// opens turn such a name into a file: the game's "ps2" folder's copy first (a
// file of the disc that had to be fixed, shipped whole from sa_data_files'
// ps2 set), else the file the set chose (CPS2Disc::Choose), else the game's
// own.

// the prefix of a name in the PS2 set
#define PS2DISC_PREFIX "PS2:"
#define PS2DISC_PREFIX_LENGTH 4

// #6145: was free functions (PS2DiscIsReady and the others) and file-scope
// state
class CPS2Disc {
public:
  // whether the game's models\gta3.img is the PS2's (PAL v1.03); looked at the
  // first call
  static bool IsReady();

  // a file's path: a "PS2:" name as described above; any other name as it is.
  // pBuffer holds the answer when it isn't the name itself
  static const char *Path(const char *pName, char *pBuffer, size_t size);

  // the file to open for a "PS2:" name's path (without the prefix): one of the
  // names that differ only by case, where a case-sensitive folder has both PC's
  // file and the PS2's (PS2Assets.cpp's check)
  static void Choose(const char *pPath, const char *pFile);

  // the game's ps2 folder's fixed copy of a disc's file (its path as gta.dat
  // names it, "DATA\MAPS\interior\gen_intb.ipl"), in pBuffer; nullptr when
  // the folder hasn't one
  static const char *FixedPath(const char *pPath, char *pBuffer, size_t size);

  // a path in the game's folder (as the game names it) made absolute
  static const char *GamePath(const char *pPath, char *pBuffer, size_t size);

  // whether the file at pFile is the PS2's gta3.img (PAL v1.03), as IsReady
  // tells the game's own; a resource pack's too (PS2Assets.h)
  static bool IsGta3Img(const char *pFile);

  // whether the file at pFile is an image (VER2) of this size and entry count
  // whose header and directory have this SHA-1
  static bool ImageIs(const char *pFile, long size, uint32_t entries,
                      const uint8_t sha1[20]);

  // the SHA-1 of a whole file; false when it can't be read
  static bool FileSha1(const char *pFile, uint8_t digest[20]);

private:
  static bool ms_bLooked;
  static bool ms_bReady;
  // SHA-1 (FIPS 180-4), for the directory's check
  struct Sha1;
  // the files the set chose for their names' paths (Choose), and the path
  // helpers: the C++ library's strings and map, which this header leaves out
  // (<string> brings <cstdio>, which would take the port's rename of fopen
  // away from FileMgr.cpp, which includes this); PS2Disc.cpp defines it
  struct Paths;
};
