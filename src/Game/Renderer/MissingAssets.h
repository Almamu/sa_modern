// Stand-ins for what streaming couldn't load (#5711, #5712), not PC's: sa.ini's
// [Game] ShowMissingAssets. With it on (the default), a TXD the streaming gave
// up on (missing, corrupt or truncated, or refused as too big) is replaced by
// an empty dictionary whose textures all look up as a black and magenta
// checker, and an atomic model it gave up on by a box the size of its collision
// bounds, textured with the word MISSING. With it off, or for what isn't given
// up, the game is PC's: a given-up file isn't drawn, and a texture a model
// names but its TXD hasn't (1.0 has such) is untextured. Both stand-ins are
// built in code at start-up: nothing is read from the images or the data files.
#pragma once

#include <rpworld.h>
#include <rwcore.h>

#include "../Core/dma.h"

// #6145: was free functions (MissingAssetsShown, MissingAssetsInit,
// MissingAssetsParentTxd, MissingAssetsCheckerTexture,
// MissingAssetsCreateAtomic) and file-scope state
class CMissingAssets {
public:
  // sa.ini's ShowMissingAssets, read once: 1 (none, or one it can't read) or 0
  static bool IsShown();
  // at start-up (CStreaming::Init2), when shown: the checker and the MISSING
  // textures
  static void Init();
  // the dictionary every stand-in TXD has as its parent:
  // CTxdStore::TxdStoreFindCB gives the checker when it gets there. NULL when
  // not shown
  static RwTexDictionary *GetParentTxd();
  static RwTexture *GetCheckerTexture();
  // the MISSING box for model `index`, sized from its collision bounds (a 2 m
  // cube without them): one atomic with a frame of its own, or NULL
  static RpAtomic *CreateAtomic(int32 index);

private:
  static int32 ms_nShown; // -1 until read
  static RwTexDictionary *ms_pParentTxd;
  static RwTexture *ms_pCheckerTexture;
  static RwTexture *ms_pMissingTexture;

  static void SetPixel(uint8 *pPixels, int32 width, int32 x, int32 y,
                       bool bBlack);
  static RwTexture *CreateTexture(uint8 *pPixels, int32 width, int32 height,
                                  const char *pName);
};
