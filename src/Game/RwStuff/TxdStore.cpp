#include "TxdStore.h"

#include <stdio.h>

#include "../Core/KeyGen.h"
#include "../Renderer/Streaming.h"
// the original's file works out Camera.h's constants at startup (8556c0, #383)
#include "../Core/Camera.h"

#define rwID_TXDPARENTPLUGIN 0x0253F2F5

#include "../../../port/linux/platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "../FrontEnd/Frontend.h"
#include "../Renderer/MissingAssets.h"
#include "../skeleton/platform.h" // psFatalErrorMessage (#5711)
#include "TxdLoad.h"

static RwInt32 ms_txdPluginOffset;
int32 CTxdStore::ms_lastSlotFound;
int32 CTxdStore::ms_nNumSlotsUsed;
bool CTxdStore::ms_bDataRoomLogged;
RwTexDictionary *CTxdStore::ms_pStoredTxd;
CPool<TxdDef, TxdDef> *CTxdStore::ms_pTxdPool;
static int16 gSpecialSlots[NUM_TXD_SPECIAL_SLOTS];

void *TxdParentConstructor(void *pTxd, RwInt32 offset, RwInt32 size) {
  *(RwTexDictionary **)((RwUInt8 *)pTxd + ms_txdPluginOffset) = nullptr;
  return pTxd;
}

void *TxdParentDestructor(void *pTxd, RwInt32 offset, RwInt32 size) {
  return pTxd;
}

void *TxdParentCopyConstructor(void *pDestTxd, const void *pSrcTxd,
                               RwInt32 offset, RwInt32 size) {
  *(RwTexDictionary **)((RwUInt8 *)pDestTxd + ms_txdPluginOffset) = *(
      RwTexDictionary *const *)((const RwUInt8 *)pSrcTxd + ms_txdPluginOffset);
  return pDestTxd;
}

RwTexture *TxdStoreLoadCB(const char *pTexname, const char *pMaskName);

void CTxdStore::Initialise() {
  if (ms_pTxdPool == nullptr)
    ms_pTxdPool = new CPool<TxdDef, TxdDef>(TXDSTORE_SIZE, "TexDictionary");

  for (int32 i = 0; i < NUM_TXD_SPECIAL_SLOTS; i++)
    gSpecialSlots[i] = AddTxdSlot("*");

  RwTextureSetFindCallBack(TxdStoreFindCB);
  RwTextureSetReadCallBack(TxdStoreLoadCB);
}

bool CTxdStore::PluginAttach() {
  int plugInSize = sizeof(RwTexDictionary *);
  ms_txdPluginOffset = RwTexDictionaryRegisterPlugin(
      plugInSize, rwID_TXDPARENTPLUGIN, TxdParentConstructor,
      TxdParentDestructor, TxdParentCopyConstructor);

  return ms_txdPluginOffset != -1;
}

// A plain delete: its own null test keeps the pool in eax for the test and
// copies it for the destructor, where an if round it tests the copy
void CTxdStore::Shutdown() { delete ms_pTxdPool; }

void CTxdStore::GameShutdown() {
  for (int32 i = 0; i < TXDSTORE_SIZE; i++) {
    if (IsValidSlot(i) && GetNumRefs(i) == 0)
      RemoveTxdSlot(i);
  }
}

int32 CTxdStore::AddTxdSlot(const char *pName) {
  TxdDef *pTxdDef = ms_pTxdPool->New();

  // #6065: a full pool's New gives no slot, and PC wrote through it. The data
  // stops short of it (IsDataRoomLeft), so this is the game's own past its
  // TXDSTORE_GAME_SLOTS
  if (pTxdDef == nullptr) {
    PortLogError("txd: no slot left for %s: the pool's %d are in use (#6065)\n",
                 pName, ms_pTxdPool->GetSize());
    return -1;
  }
  ms_nNumSlotsUsed++;

  pTxdDef->pTxd = nullptr;
  pTxdDef->refCount = 0;
  pTxdDef->parentId = -1;

  pTxdDef->m_hashKey = CKeyGen::GetUppercaseKey(pName);

  return ms_pTxdPool->GetJustIndex(pTxdDef);
}

void CTxdStore::RemoveTxdSlot(int32 index) {
  TxdDef *pTxdDef = ms_pTxdPool->GetSlot(index);

  if (pTxdDef->pTxd)
    RwTexDictionaryDestroy(pTxdDef->pTxd);

  ms_pTxdPool->Delete(ms_pTxdPool->GetSlot(index));
  ms_nNumSlotsUsed--;
}

bool CTxdStore::IsDataRoomLeft() {
  if (ms_nNumSlotsUsed < ms_pTxdPool->GetSize() - TXDSTORE_GAME_SLOTS)
    return true;
  if (!ms_bDataRoomLogged) {
    ms_bDataRoomLogged = true;
    PortLogWarn("txd: the data has filled the texture dictionary pool (%d "
                "slots, %d of them kept for the game's own): the dictionaries "
                "past it are left out (#6065)\n",
                ms_pTxdPool->GetSize(), TXDSTORE_GAME_SLOTS);
  }
  return false;
}

int32 CTxdStore::FindTxdSlot(const char *pName) {
  TxdDef *pTxdDef;
  uint32 key = CKeyGen::GetUppercaseKey(pName);

  for (int32 i = ms_lastSlotFound; i >= 0; i--) {
    pTxdDef = ms_pTxdPool->GetSlot(i);

    if (pTxdDef && pTxdDef->m_hashKey == key) {
      ms_lastSlotFound = i;
      return i;
    }
  }

  for (int32 i = ms_lastSlotFound + 1; i < ms_pTxdPool->GetSize(); i++) {
    pTxdDef = ms_pTxdPool->GetSlot(i);

    if (pTxdDef && pTxdDef->m_hashKey == key) {
      ms_lastSlotFound = i;
      return i;
    }
  }

  return -1;
}

int32 CTxdStore::FindTxdSlotFromHashKey(const int32 hashKey) {
  TxdDef *pTxdDef;

  for (int32 i = 0; i < ms_pTxdPool->GetSize(); i++) {
    pTxdDef = ms_pTxdPool->GetSlot(i);

    if (pTxdDef && pTxdDef->m_hashKey == (uint32)hashKey)
      return i;
  }

  return -1;
}

bool CTxdStore::LoadTxd(int32 index, const char *pFilename) {
  char path[260]; // #4452: Windows' MAX_PATH as a literal (Android's LoadTxd is
                  // empty)
  RwStream *pStream;

  sprintf(path, "%s", pFilename);

  // Fix (#5711): a TXD that can't be opened is an error. PC tried to open it
  // again for good (over a million times in 40 s for a missing models\hud.txd
  // in smeas2's run), so the game hung at start-up with no message. These are
  // the game's own loose TXDs (the HUD, fonts, menus, particles...), which it
  // can't go on without
  pStream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, path);
  if (pStream == nullptr) {
    char text[512];
    snprintf(text, sizeof(text),
             "The game's texture file %s can't be opened (is it "
             "missing?).\n\nCheck the game's files (or copy "
             "them again).",
             pFilename);
    psFatalErrorMessage(text);
  }

  bool bResult = LoadTxd(index, pStream);

  RwStreamClose(pStream, nullptr);

  return bResult;
}

// PS2 Visuals (#5791): PC's maverick.txd and skimmer.txd hold the blurred
// rotor's cargobobrotorblack128 as DXT1 with no alpha, where PC's 9 other
// copies (polmav.txd's among them, the same picture) and the PS2's have it. PC
// never shows that disc, but the PS2 Visuals crossfade (CHeli::Render,
// CPlane::PreRender) would draw it as a grey square. With PS2 Visuals on when
// either loads, its copy is swapped for polmav.txd's, read from the image (PC's
// own file, nothing shipped). A copy that has alpha (the PS2's files) is kept
static const char *const aRotorBlurTxds[] = {"maverick", "skimmer"};
#define ROTOR_BLUR_TEXTURE "cargobobrotorblack128"
#define ROTOR_BLUR_DONOR_TXD "polmav"

bool CTxdStore::RasterHasAlpha(RwRaster *pRaster) {
  const RwInt32 format =
      RwRasterGetFormat(pRaster) & rwRASTERFORMATPIXELFORMATMASK;
  return format == rwRASTERFORMAT1555 || format == rwRASTERFORMAT4444 ||
         format == rwRASTERFORMAT8888;
}

void CTxdStore::GiveRotorBlurAlpha(int32 index, RwTexDictionary *pTxd) {
  if (!CMenuManager::GetPS2Visuals() || pTxd == nullptr)
    return;
  bool bRotorTxd = false;
  for (const char *pName : aRotorBlurTxds)
    if (CTxdStore::FindTxdSlot(pName) == index)
      bRotorTxd = true;
  if (!bRotorTxd)
    return;

  RwTexture *pTexture =
      RwTexDictionaryFindNamedTexture(pTxd, ROTOR_BLUR_TEXTURE);
  if (pTexture == nullptr || RwTextureGetRaster(pTexture) == nullptr ||
      RasterHasAlpha(RwTextureGetRaster(pTexture)))
    return;

  const int32 donorSlot = CTxdStore::FindTxdSlot(ROTOR_BLUR_DONOR_TXD);
  if (donorSlot == -1)
    return;
  RwStream *pStream =
      CStreaming::OpenResourceStream(CStreaming::TxdResource(donorSlot));
  if (pStream == nullptr)
    return;
  RwTexDictionary *pDonorTxd = nullptr;
  if (RwStreamFindChunk(pStream, rwID_TEXDICTIONARY, nullptr, nullptr))
    pDonorTxd = RwTexDictionaryGtaStreamRead(pStream);
  RwStreamClose(pStream, nullptr);
  if (pDonorTxd == nullptr)
    return;

  RwTexture *pDonor =
      RwTexDictionaryFindNamedTexture(pDonorTxd, ROTOR_BLUR_TEXTURE);
  if (pDonor && RwTextureGetRaster(pDonor) &&
      RasterHasAlpha(RwTextureGetRaster(pDonor))) {
    RwTexDictionaryRemoveTexture(pDonor);
    RwTexDictionaryRemoveTexture(pTexture);
    RwTextureDestroy(pTexture);
    RwTexDictionaryAddTexture(pTxd, pDonor);
  }
  RwTexDictionaryDestroy(pDonorTxd);
}

void CTxdStore::SetupTxdParent(int32 index) {
  TxdDef *pTxdDef = ms_pTxdPool->GetSlot(index);

  if (pTxdDef->parentId != -1) {
    TxdDef *pParentTxdDef = ms_pTxdPool->GetSlot(pTxdDef->parentId);

    SetTxdParent(pTxdDef->pTxd, pParentTxdDef->pTxd);
    AddRef(pTxdDef->parentId);
  }
}

bool CTxdStore::LoadTxd(int32 index, RwStream *pStream) {
  TxdDef *pTxdDef = ms_pTxdPool->GetSlot(index);

  if (RwStreamFindChunk(pStream, rwID_TEXDICTIONARY, nullptr, nullptr)) {
    pTxdDef->pTxd = RwTexDictionaryGtaStreamRead(pStream);

    if (pTxdDef->pTxd) {
      GiveRotorBlurAlpha(index, pTxdDef->pTxd); // #5791
      SetupTxdParent(index);
    }

    return pTxdDef->pTxd != nullptr;
  }

  return false;
}

bool CTxdStore::StartLoadTxd(int32 index, RwStream *pStream) {
  TxdDef *pTxdDef = ms_pTxdPool->GetSlot(index);

  if (RwStreamFindChunk(pStream, rwID_TEXDICTIONARY, nullptr, nullptr)) {
    pTxdDef->pTxd = RwTexDictionaryGtaStreamRead1(pStream);

    return pTxdDef->pTxd != nullptr;
  }

  return false;
}

bool CTxdStore::FinishLoadTxd(int32 index, RwStream *pStream) {
  TxdDef *pTxdDef = ms_pTxdPool->GetSlot(index);

  pTxdDef->pTxd = RwTexDictionaryGtaStreamRead2(pStream, pTxdDef->pTxd);

  if (pTxdDef->pTxd) {
    GiveRotorBlurAlpha(index, pTxdDef->pTxd); // #5791
    SetupTxdParent(index);
  }

  return pTxdDef->pTxd != nullptr;
}

// Ours (#5711, #5712): an empty dictionary in place of a TXD the streaming gave
// up on, whose parent is MissingAssets' (TxdStoreFindCB). Its real parent is
// referenced as SetupTxdParent's would be, so RemoveTxd's RemoveRef stays even
void CTxdStore::CreateStandIn(int32 index) {
  TxdDef *pTxdDef = ms_pTxdPool->GetSlot(index);

  pTxdDef->pTxd = RwTexDictionaryCreate();
  SetTxdParent(pTxdDef->pTxd, CMissingAssets::GetParentTxd());
  if (pTxdDef->parentId != -1)
    AddRef(pTxdDef->parentId);
}

void CTxdStore::Create(int32 index) {
  TxdDef *pTxdDef = ms_pTxdPool->GetSlot(index);

  pTxdDef->pTxd = RwTexDictionaryCreate();
}

RwTexture *RemoveIfRefCountIsGreaterThanOne(RwTexture *pTexture, void *pData) {
  if (pTexture->refCount > 1) {
    RwTextureDestroy(pTexture);
    RwTexDictionaryRemoveTexture(pTexture);
  }

  return pTexture;
}

void CTxdStore::RemoveTxd(int32 index) {
  TxdDef *pTxdDef = ms_pTxdPool->GetSlot(index);

  if (pTxdDef->pTxd) {
    RwTexDictionaryForAllTextures(pTxdDef->pTxd,
                                  RemoveIfRefCountIsGreaterThanOne, nullptr);
    RwTexDictionaryDestroy(pTxdDef->pTxd);
  }

  if (pTxdDef->parentId != -1)
    RemoveRef(pTxdDef->parentId);

  pTxdDef->pTxd = nullptr;
}

void CTxdStore::SetCurrentTxd(int32 index) {
  TxdDef *pTxdDef = ms_pTxdPool->GetSlot(index);

  RwTexDictionarySetCurrent(pTxdDef->pTxd);
}

void CTxdStore::PushCurrentTxd() {
  ms_pStoredTxd = RwTexDictionaryGetCurrent();
}

void CTxdStore::PopCurrentTxd() {
  RwTexDictionarySetCurrent(ms_pStoredTxd);
  ms_pStoredTxd = nullptr;
}

void CTxdStore::AddRef(int32 index) {
  TxdDef *pTxdDef = ms_pTxdPool->GetSlot(index);

  pTxdDef->refCount++;
}

void CTxdStore::RemoveRef(int32 index) {
  TxdDef *pTxdDef = ms_pTxdPool->GetSlot(index);

  pTxdDef->refCount--;

  if (pTxdDef->refCount <= 0)
    CStreaming::RemoveModel(CStreaming::TxdResource(index));
}

void CTxdStore::RemoveRefWithoutDelete(int32 index) {
  TxdDef *pTxdDef = ms_pTxdPool->GetSlot(index);

  pTxdDef->refCount--;
}

int32 CTxdStore::GetNumRefs(int32 index) {
  TxdDef *pTxdDef = ms_pTxdPool->GetSlot(index);

  return pTxdDef->refCount;
}

int32 CTxdStore::GetSpecialTxdSlot(int32 index) { return gSpecialSlots[index]; }

void CTxdStore::SetTxdParent(RwTexDictionary *pTxd, RwTexDictionary *pParent) {
  *(RwTexDictionary **)((RwUInt8 *)pTxd + ms_txdPluginOffset) = pParent;
}

RwTexDictionary *CTxdStore::GetTxdParent(RwTexDictionary *pTxd) {
  return *(RwTexDictionary **)((RwUInt8 *)pTxd + ms_txdPluginOffset);
}

RwTexture *TxdStoreLoadCB(const char *pTexname, const char *pMaskName) {
  return nullptr;
}

RwTexture *CTxdStore::TxdStoreFindCB(const char *pTexname) {
  RwTexDictionary *pCurrent = RwTexDictionaryGetCurrent();

  while (pCurrent) {
    // Ours (#5711, #5712): a stand-in TXD's lookups end at MissingAssets'
    // parent, which gives the checker. Only a TXD the streaming gave up on has
    // it, so a texture a model names that its own TXD doesn't have (1.0 has
    // such) is still not found, and untextured, as on PC
    if (pCurrent == CMissingAssets::GetParentTxd())
      return CMissingAssets::GetCheckerTexture();

    RwTexture *pTexture = RwTexDictionaryFindNamedTexture(pCurrent, pTexname);

    if (pTexture)
      return pTexture;

    pCurrent = GetTxdParent(pCurrent);
  }

  return nullptr;
}
