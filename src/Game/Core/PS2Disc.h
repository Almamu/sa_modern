#pragma once

#include <stddef.h>

// #5949: the player's own PlayStation 2 disc of the game (PAL SLES-52541,
// v1.03), whose files the PS2 asset set reads natively: its gta3.img's models
// and textures and its map. Nothing of it is shipped; the game finds the
// disc's folder (sa.ini's [Display] PS2Disc, else a "ps2disc" folder in the
// user folder or the game's) and checks it's that release before using it.
//
// The game names the disc's files with the prefix "PS2:" (PS2:MODELS\GTA3.IMG),
// short enough for its fixed buffers; CFileMgr's and the CdStreams' opens turn
// such a name into the file. A file of the disc that had to be fixed ships
// whole in the game's "ps2" folder (from sa_data_files' ps2 set), and is taken
// before the disc's.

// the prefix of a name on the disc
#define PS2DISC_PREFIX "PS2:"
#define PS2DISC_PREFIX_LENGTH 4

// whether the disc was found and is PAL v1.03's; looked for at the first call
bool PS2DiscIsReady();

// the disc's folder ("" when there's none)
const char *PS2DiscRoot();

// a file's path: a "PS2:" name as the fixed copy in the game's "ps2" folder if
// there's one, else the file on the disc; any other name as it is. pBuffer
// holds the answer when it isn't the name itself
const char *PS2DiscPath(const char *pName, char *pBuffer, size_t size);

// what was found, for the log and the menu: "", or why the disc isn't used
const char *PS2DiscStatus();
