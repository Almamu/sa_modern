#pragma once

#include <stddef.h>

// #5949: the PS2 asset set. With sa.ini's [Display] PS2Assets on and the
// player's own PS2 disc found (PS2Disc.h), the game reads the disc's map and
// images in place of PC's, natively (the PS2's textures and models are decoded
// as they're read). Chosen at start-up: a change needs a restart.
//
// Taken from the disc, as "PS2:" names (the user's choices, 2026-12-26):
// - the images: gta3.img, gta_int.img, cutscene.img and player.img;
// - the map: every IDE and IPL of DATA\MAPS (the PS2's cull.ipl too), but
//   for the ones kept below;
// - plants.dat.
// Kept as PC's: the occlusion (occlu*.ipl), tunnels.ipl, audiozon.ipl,
// seabed.ipl (the same instances as the PS2's, without its draw-distance
// boxes), object.dat, popcycle.dat, carrec.img, script.img and main.scm, the
// fonts and the texts, and everything else outside the map. PC's draw
// distances apply to the PS2's models where the PS2's are shorter.

// whether the game uses the PS2 asset set; decided at the first call, which
// the start-up makes
bool PS2AssetsInUse();

// a file of PC's data (a name gta.dat or the code gives,
// "DATA\MAPS\LA\LAn.IDE", "MODELS\GTA3.IMG") as the PS2 set's name for it
// ("PS2:..." in pBuffer) when the set is in use and takes that file from the
// disc; else pName itself
const char *PS2AssetsName(const char *pName, char *pBuffer, size_t size);

// LoadLevel's: an IDE of PC's that the PS2 set read from the disc instead
// (its PC name), whose draw distances PS2AssetsApplyPcDrawDistances reads
void PS2AssetsAddPcObjectTypes(const char *pPcName);

// LoadLevel's, once the IDEs are loaded: each model of the PS2's whose draw
// distance is shorter than the same model's in PC's IDEs takes PC's
void PS2AssetsApplyPcDrawDistances();
