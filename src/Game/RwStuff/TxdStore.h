// Partial: declarations are added as decompiled units need them.
#pragma once

#include <rwcore.h>

#include "../Core/dma.h"
#include "../Templates/Pool.h"

// 0xc bytes here (CPlayerSkin::GetSkinTexture): Android's has its database name
// and keepCPU after these
using TxdDef = struct {
  RwTexDictionary *pTxd;
  int16 refCount;
  int16 parentId;
  uint32 m_hashKey;
};

// the texture dictionary slots; Android's name, which its text marks as its
// own and not confirmed. PC's 5000 (RESOURCE_ID_COL - RESOURCE_ID_TXD); #6065:
// the slots past them have streaming ids of their own (Streaming.h's
// RESOURCE_TXD_SLOTS)
#define TXDSTORE_SIZE 20000
// the "*" slots Initialise adds for GetSpecialTxdSlot. Real name unknown:
// Android has the literal
#define NUM_TXD_SPECIAL_SLOTS 4 // real name unknown
// #6065: the slots the data (the archives' .txd entries, the .ide files'
// models and txdp lines) leaves free for the dictionaries the game adds later
// (the menus', the loading screens', the scripts', the player's skin), so data
// that fills the pool loses its own last ones, never the game's. Not PC's:
// real name unknown
#define TXDSTORE_GAME_SLOTS 64

class CTxdStore {
private:
  static CPool<TxdDef, TxdDef> *ms_pTxdPool;

public:
  static RwTexDictionary *ms_pStoredTxd;

private:
  static int32 ms_lastSlotFound;
  // #6065: the slots in use (AddTxdSlot's less RemoveTxdSlot's), and whether
  // IsDataRoomLeft has said the data filled the pool. Not PC's: real names
  // unknown
  static int32 ms_nNumSlotsUsed;
  static bool ms_bDataRoomLogged;

public:
  static void Initialise();
  static void Shutdown();
  static void GameShutdown();
  static bool PluginAttach();
  // a new slot, or -1 with a log line when the pool is full (#6065: PC wrote
  // through the null slot its New gave then)
  static int32 AddTxdSlot(const char *pName);
  // #6065: whether the data may add a slot: the pool has more than the game's
  // own TXDSTORE_GAME_SLOTS free. The first time it hasn't is said in the log.
  // Not PC's: real name unknown
  static bool IsDataRoomLeft();
  static void RemoveTxdSlot(int32 index);
  // not PC's (#6026, GraphicsQuality.cpp's walk of the loaded TXDs): the
  // slots' count
  static int32 GetNumSlots() { return ms_pTxdPool->GetSize(); }
  static bool IsValidSlot(int32 index) {
    return ms_pTxdPool->GetSlot(index) != nullptr;
  }
  static RwTexDictionary *GetTxd(int32 index) {
    return ms_pTxdPool->GetSlot(index)->pTxd;
  }
  static void SetParentTxdSlot(int32 index, int32 parent) {
    ms_pTxdPool->GetSlot(index)->parentId = parent;
  }
  static int32 GetParentTxdSlot(int32 index) {
    return ms_pTxdPool->GetSlot(index)->parentId;
  }
  static int32 FindTxdSlot(const char *pName);
  static int32 FindTxdSlotFromHashKey(const int32 hashKey);
  static void Create(int32 index);
  static bool LoadTxd(int32 index, const char *pFilename);
  static bool LoadTxd(int32 index, RwStream *pStream);
  static bool StartLoadTxd(int32 index, RwStream *pStream);
  static bool FinishLoadTxd(int32 index, RwStream *pStream);
  static void RemoveTxd(int32 index);
  static void SetCurrentTxd(int32 index);
  static void PushCurrentTxd();
  static void PopCurrentTxd();
  static void AddRef(int32 index);
  static void RemoveRef(int32 index);
  static void RemoveRefWithoutDelete(int32 index);
  static int32 GetNumRefs(int32 index);
  static int32 GetSpecialTxdSlot(int32 index);
  static RwTexture *TxdStoreFindCB(const char *pTexname);
  // ours (#5711, #5712): a given-up TXD's stand-in (MissingAssets.h)
  static void CreateStandIn(int32 index);

private:
  static void SetTxdParent(RwTexDictionary *pTxd, RwTexDictionary *pParent);
  static RwTexDictionary *GetTxdParent(RwTexDictionary *pTxd);
  static void SetupTxdParent(int32 index);

private:
  // sa_modern's, not PC's (TxdStore.cpp): the rotor blur's alpha
  static bool RasterHasAlpha(RwRaster *pRaster);
  static void GiveRotorBlurAlpha(int32 index, RwTexDictionary *pTxd);
};
