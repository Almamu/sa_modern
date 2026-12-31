// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "../IOP/cdstream/CdStream.h" // CDSTREAM_IMAGE_NAME_LENGTH, MAX_CDIMAGES
#include "../Templates/LinkList.h"

class CDirectory;
class CEntity;
class CLoadedCarGroup;
class CPtrList;
struct CStreamingFile;
class CStreamingInfo;
class CVector;

// CStreamingInfo's flags
enum {
  STRFLAG_ONHARDDRIVE = 0x1,
  STRFLAG_DONTDELETE = 0x2,
  STRFLAG_MISSION_REQUIRED = 0x4,
  STRFLAG_FORCE_LOAD = 0x8,
  STRFLAG_PRIORITY_LOAD = 0x10,
  STRFLAG_LOADSCENE = 0x20,
  STRFLAG_READFROMHD = 0x40,
  STRFLAG_CPU_TEXTURE = 0x80,
};

#define RESOURCE_ID_TXD 20000
#define RESOURCE_ID_COL 25000
#define RESOURCE_ID_IPL 25255
#define RESOURCE_ID_DAT 25511
#define RESOURCE_ID_IFP 25575
#define RESOURCE_ID_RRR 25755
#define RESOURCE_ID_SCM 26230
#define RESOURCE_ID_LISTS 26312
#define NUM_RESOURCE_IDS 26316
#define NUM_STREAMED_SCRIPTS (RESOURCE_ID_LISTS - RESOURCE_ID_SCM) // Android's

// the streaming channels (CdStream's first two) and the models one channel's
// read can hold. Real names unknown: Android has the literals
#define NUM_STREAMING_CHANNELS 2        // real name unknown
#define NUM_STREAMING_CHANNEL_MODELS 16 // real name unknown
// the image files CStreaming can read (ms_files: gta3.img, gta_int.img and the
// ones the data files add), and the peds it keeps streamed in for the zone
// (ms_pedsLoaded). Real names unknown: Android has the literals. #6065: PC's
// 8, of which the game takes 6 itself (gta3, gta_int, carrec, script,
// cutscene and player.img), so gta.dat could add 2. 128 is Open Limit
// Adjuster's. A file's index is CStreamingInfo::m_image (a uint8) and the top
// byte of an extra object's position (LoadCdDirectory), so 256 at most, and
// each one takes a CdStream image too (MAX_CDIMAGES)
#define NUM_STREAMING_FILES 128 // real name unknown
#define MAX_PEDS_LOADED 8       // real name unknown
// the image start offsets and sizes CStreaming keeps (ms_imageOffsets,
// ms_imageSizes)
#define NUM_STREAMING_IMAGES 6 // real name unknown
// what CStreaming::Init2 sets up (Android has the literals):
// ms_pExtraObjectsDir's entries, the memory streaming may use and the vehicles
// it keeps loaded, and ms_rwObjectInstances' links. PC's Init2 runs after
// CStreaming::ReadIniFile, so it overwrote stream.ini's memory and vehicles
// lines (13500 KB and 12) with these: those lines never took effect on PC
// (#5708, smeas1's log). STREAMING_DEFAULT_MEMORY is PC's value, now the least
// fixed budget CStreaming::ChooseMemoryBudget takes: the budget is sa.ini's
// StreamingMemory, `auto` by default (#6066, streaming.cpp).
// STREAMING_DEFAULT_VEHICLES_LOADED is PC's
// vehicle limit, now the least sa.ini's StreamingVehicleModels takes (#5778,
// CStreaming::ChooseVehicleModelLimit)
#define EXTRA_OBJECTS_DIR_SIZE 550                  // real name unknown
#define STREAMING_DEFAULT_MEMORY (50 * 1024 * 1024) // real name unknown
#define STREAMING_DEFAULT_VEHICLES_LOADED 22        // real name unknown
// Fix from SilentPatch (MIT, by Silent): 1000 is too few. Looking down from
// high up with a high draw distance, more than 1000 buildings and objects can
// be in view, and when the list is full CStreaming::AddEntity deletes the RW
// object of one not being rendered at that moment to make room, so the world
// flickered as objects in view lost theirs and got them back. SilentPatch made
// it 1250, which was still full in every moving run at draw distance 1.8, with
// 840 to 5970 forced deletes a run: it limited the world before the streaming
// memory did. With the list unbounded, the low flight and the drive over LS
// used at most 3190 links, at every budget from 128 MB up (#5708, smem1's
// measurements), so this is about twice that. A link is three pointers: 144 KB
// on the 64-bit builds. #5729: 16000 (384 KB on the 64-bit builds): with
// DrawDistanceToFog the 60 m/s drive over LS filled the 6000
#define NUM_RW_OBJECT_INSTANCES 16000

// CStreamingInfo::m_status: the DWARF's anonymous enum of Streaming.h
enum {
  STRINFO_NOTLOADED,
  STRINFO_LOADED,
  STRINFO_LOADREQUESTED,
  STRINFO_LOADING,
  STRINFO_LOADING_LARGEFILE,
};

// 0x14 bytes: LoadEverythingBecauseCutsceneDeletedAllOfIt indexes
// ms_aInfoForModel with that stride, and reads m_flags at 6
class CStreamingInfo {
  int16 m_nextIndex;
  int16 m_prevIndex;
  int16 m_nextModelOnCd;
  uint8 m_flags;
  uint8 m_image;
  uint32 m_cdPosn;
  uint32 m_cdSize;
  uint8 m_status;
  // sa_modern's (#6066): when the streaming memory budget let this file go, on
  // the game clock; 0 for not since it was last asked for (RemoveModel,
  // RequestModel: CStreamingBudget's thrash count). Not PC's: nothing saves
  // this structure
  uint32 m_letGoAt;
  static CStreamingInfo *ms_pArrayBase;
  // sa_modern's (#5708): a status of a model waiting for its read (requested,
  // or in a channel being read or converted), for SetStatus' counts
  static bool IsPendingStatus(int32 status);
  friend class CStreaming;
  friend class CGtasamfResources; // not PC's: gtasamf's resource table
                                  // (GtasamfResources.h)

public:
  void Init();
  int32 GetStatus() { return m_status; }
  // streaming.cpp's: it keeps CStreaming's counts of the requested and loading
  // models that use each TXD and anim file up to date (#5708). PC's was the
  // assignment alone
  void SetStatus(int32 status);
  void ClearFlags() { m_flags = 0; }
  uint8 GetFlags() { return m_flags; }
  void ClearFlag(int32 flag) { m_flags &= ~flag; }
  void SetFlag(int32 flag) { m_flags |= flag; }
  uint8 IsFlagSet(int32 flag) { return m_flags & flag; }
  void AddToList(CStreamingInfo *pListHead);
  void RemoveFromList();
  CStreamingInfo *GetNext();
  CStreamingInfo *GetPrev();
  // Android's and libGTASA's SetNext and SetPrev declarations are left out: PC
  // has neither (streaming.cpp's note), a count payment for Timer.h's
  // GetDebugTimer (#3751, pch7)
  bool InList();
  uint32 GetCdPosn();
  uint32 GetCdSize();
  bool GetCdPosnAndSize(uint32 &posn, uint32 &size);
  void SetCdPosnAndSize(uint32 posn, uint32 size);
  int16 GetNextModelOnCd() { return m_nextModelOnCd; }
  void SetNextModelOnCd(int16 next) { m_nextModelOnCd = next; }
  void SetCdImage(int32 image) { m_image = image; }
  static void SetArrayBase(CStreamingInfo *pBase) { ms_pArrayBase = pBase; }
  uint32 GetLetGoAt() { return m_letGoAt; }
  void SetLetGoAt(uint32 time) { m_letGoAt = time; }
};

static_assert(NUM_STREAMING_FILES <= 256,
              "a streaming file's index is a byte (CStreamingInfo::m_image)");
static_assert(NUM_STREAMING_FILES < MAX_CDIMAGES,
              "each streaming file takes one of CdStream's images");

struct CStreamingFile {
  // #6065: a streaming file's name, its path from gta.dat's IMG line. 40 bytes
  // in Android's and PC's (#4452), which PC filled with strcpy, so a longer
  // path wrote past it; CdStream's length now (AddImageToList refuses a longer
  // one)
  char m_name[CDSTREAM_IMAGE_NAME_LENGTH];
  bool m_bRegister;
  int32 m_lsn;
};

// sa_modern's (#6066): the streaming's figures, for the performance overlay
// (CStreaming::GetStats). The totals only count up, from the start
struct CStreamingStats {
  Int64 m_nBudgetBytes;      // the memory budget now (ms_memoryAvailable)
  bool m_bAutoBudget;        // sa.ini's StreamingMemory is `auto`
  Int64 m_nUsedBytes;        // what's loaded (ms_memoryUsed)
  int32 m_nRequestsInFlight; // files requested or being read
  bool m_bBigModelLoading;   // a file too big for one channel
                             // (ms_bLoadingBigModel)
  uint64 m_nEvictionsTotal;  // files the budget let go (MakeSpaceFor's, the
                             // trim's: CStreamingBudget)
  uint64 m_nThrashTotal;     // of those, asked for again within 5 s
  uint64 m_nWaitsTotal;      // the main thread's waits for a read (CdStream's)
  uint64 m_nWaitNsTotal;     // and their time, in nanoseconds
};

class CStreaming {
  // ms_files is private in libGTASA's DWARF, which has no friend records:
  // CStreamingInfo::GetCdPosn and GetCdPosnAndSize read it directly, and
  // Android's Streaming.h makes CStreamingInfo a friend
  friend class CStreamingInfo;
  friend class CGtasamfResources; // not PC's: gtasamf's resource table
                                  // (GtasamfResources.h)

public:
  enum Status {
    STATUS_IDLE,
    STATUS_LOADING,
    STATUS_LOADING_LARGEFILE,
    STATUS_ERROR,
  };
  struct StreamChannel {
    int32 currentLoading[NUM_STREAMING_CHANNEL_MODELS];
    int32 bufferOffset[NUM_STREAMING_CHANNEL_MODELS];
    CStreaming::Status status;
    int32 loadTime;
    int32 loadStart;
    int32 loadSize;
    int32 attempts;
    int32 error;
  };
  static void Init();
  static void Init2();
  // a file stream at a resource's start in its image, for reading one outside
  // the streaming (CTxdStore's rotor blur texture, #5791); nullptr when it has
  // no place in an image
  static RwStream *OpenResourceStream(int32 index);
  static void ReadIniFile();
  static void ReInit();
  static void Update();
  static bool IsInitialised();
  static void InitImageList();
  static int32 AddImageToList(const char *pImageName, bool bRegisterFiles);
  static void UpdateForAnimViewer();
  static void Shutdown();
  static void DisableStreaming() { ms_disableStreaming = true; }
  static void EnableStreaming() { ms_disableStreaming = false; }
  static bool IsStreamingDisabled() { return ms_disableStreaming; }
  static bool HasModelLoaded(int32 index) {
    return ms_aInfoForModel[index].GetStatus() == STRINFO_LOADED;
  }
  static uint32 GetModelFlags(int32 index) {
    return ms_aInfoForModel[index].GetFlags();
  }
  static bool IsObjectInCdImage(int32 index);
  static int32 GetNumberModelsRequested() { return ms_numModelsRequested; }
  // Android's and libGTASA's GetMemoryUsed declaration (Streaming.h:273) is
  // left out: no file defines it and PC has no copy (it pays for CLightFxs in
  // specialfx.h, its home, cs2)
  static void ClearFlagForAll(uint32 flag);
  static char *GetStreamingBuffer() { return ms_pStreamingBuffer[0]; }
  // PC's returns the size in bytes, the shift that Android's ClothesBuilder.cpp
  // writes after the call: its copy (5a4120, in ClothesBuilder.cpp's run) is
  // mov eax, [ms_streamingBufferSize] / shl eax, 0Ch
  static int32 GetStreamingBufferSize() { return ms_streamingBufferSize << 12; }
  static bool IsVeryBusy();
  static void DeleteAllRwObjects();
  static void DeleteRwObjectsAfterDeath(const CVector &posn);
  static void AddModelsToRequestList(const CVector &posn, uint32 reqFlag);
  static void AddLodsToRequestList(const CVector &posn, uint32 reqFlag);
  static void InstanceLoadedModels(const CVector &posn);
  static void RequestModel(int32 index, int32 flags);
  static void RemoveModel(int32 index);
  static void RemoveAllUnusedModels();
  static void RemoveUnusedModelsInLoadedList();
  static void LoadAllRequestedModels(bool bPriorityRequestsOnly);
  static void LoadRequestedModels();
  static void RequestFilesInChannel(int32 ch);
  static void FlushChannels();
  static void FlushRequestList();
  static void LoadScene(const CVector &posn);
  static void LoadSceneCollision(const CVector &posn);
  static void SetModelIsDeletable(int32 index);
  static void SetModelTxdIsDeletable(int32 index);
  static void SetMissionDoesntRequireModel(int32 index);
  static void RequestSpecialModel(int32 index, const char *pName, int32 flags);
  static void RequestPlayerSection(int32 index, const char *pName, int32 flags);
  static void RequestFile(int32 index, int32 posn, int32 size, int32 image,
                          int32 flags);
  static void MakeSpaceFor(int32 bytes);
  static void ImGonnaUseStreamingMemory();
  static void IHaveUsedStreamingMemory();
  static void RemoveBigBuildings();
  static void RequestBigBuildings(const CVector &posn);
  static void RemoveBuildingsNotInArea(int32 area);
  static void RequestAllModels();
  static void RequestModelStream(int32 ch);
  static void PurgeRequestList();
  static int32 GetDefaultCopModel();
  static int32 GetDefaultCopCarModel(Bool bNoBikes);
  static void StreamCopModels(int32 level);
  static void DisableCopBikes(bool disable);
  static int32 GetDefaultMedicModel();
  static int32 GetDefaultAmbulanceModel();
  static int32 GetDefaultFiremanModel();
  static int32 GetDefaultFireEngineModel();
  static int32 GetDefaultCabDriverModel();
  static bool StreamAmbulanceAndMedic(bool bInMemory);
  static bool StreamFireEngineAndFireman(bool bInMemory);
  static void StreamZoneModels(const CVector &posn);
  static void StreamZoneModels_Gangs(const CVector &posn);
  static void LoadInitialPeds();
  static void RemoveInappropriatePedModels();
  static void RequestSpecialChar(int32 index, const char *pName, int32 flags);
  static bool HasSpecialCharLoaded(int32 index);
  static void SetSpecialCharIsDeletable(int32 index);
  static void SetMissionDoesntRequireSpecialChar(int32 index);
  static void ReclassifyLoadedCars();
  static bool IsCarModelNeededInCurrentZone(Int32 MI);
  static void RemoveCurrentZonesModels();
  static bool RemoveLoadedZoneModel();
  static void StreamPedsIntoRandomSlots(Int32 *pMI);
  static void RemoveDodgyPedsFromRandomSlots();
  static void LoadInitialVehicles();
  static void LoadZoneVehicle(const CVector &posn);
  static bool CarIsCandateForRemoval(Int32 MI);
  // #5778: bKeepJustRequested leaves a model asked for within the last second
  // (WasVehicleJustRequested), for the vehicle limit's eviction
  static bool RemoveLoadedVehicle(bool bKeepJustRequested = false);
  static void RemoveCarModel(Int32 modelId);
  static void SetLoadVehiclesInLoadScene(bool bLoad);
  static void LoadInitialWeapons();
  // The txd pair, PC's: mobile streams no txds. Real names unknown: named as
  // the groups below (RequestTxd was 407100)
  static void RequestTxd(int32 index, int32 flags) {
    RequestModel(index + RESOURCE_ID_TXD, flags);
  }
  static void RemoveTxd(int32 index) { RemoveModel(index + RESOURCE_ID_TXD); }
  static void RequestCollisionModels(int32 index, int32 flags) {
    RequestModel(index + RESOURCE_ID_COL, flags);
  }
  static void RemoveCollisionModels(int32 index) {
    RemoveModel(index + RESOURCE_ID_COL);
  }
  static uint32 GetCollisionFlags(int32 index) {
    return GetModelFlags(index + RESOURCE_ID_COL);
  }
  static void RequestIpl(int32 index, int32 flags) {
    RequestModel(index + RESOURCE_ID_IPL, flags);
  }
  static void RemoveIpl(int32 index) { RemoveModel(index + RESOURCE_ID_IPL); }
  static uint32 GetIplFlags(int32 index) {
    return GetModelFlags(index + RESOURCE_ID_IPL);
  }
  static void RequestPathRegion(int32 index, int32 flags) {
    RequestModel(index + RESOURCE_ID_DAT, flags);
  }
  static void RemovePathRegion(int32 index) {
    RemoveModel(index + RESOURCE_ID_DAT);
  }
  static void RequestAnimations(int32 index, int32 flags) {
    RequestModel(index + RESOURCE_ID_IFP, flags);
  }
  static void RemoveAnimations(int32 index) {
    RemoveModel(index + RESOURCE_ID_IFP);
  }
  static void SetAnimationsAreDeletable(int32 index) {
    SetModelIsDeletable(index + RESOURCE_ID_IFP);
  }
  static void SetMissionDoesntRequireAnimations(int32 index) {
    SetMissionDoesntRequireModel(index + RESOURCE_ID_IFP);
  }
  static void RequestScript(int32 index, int32 flags) {
    RequestModel(index + RESOURCE_ID_SCM, flags);
  }
  static void RemoveScript(int32 index) {
    RemoveModel(index + RESOURCE_ID_SCM);
  }
  static bool HasScriptLoaded(int32 index) {
    return HasModelLoaded(index + RESOURCE_ID_SCM);
  }
  static void SetMissionDoesntRequireScript(int32 index) {
    SetMissionDoesntRequireModel(index + RESOURCE_ID_SCM);
  }
  static void RequestVehicleUpgrade(int32 modelId, int32 flags);
  static bool HasVehicleUpgradeLoaded(int32 modelId);
  static CLink<CEntity *> *AddEntity(CEntity *pEntity);
  static void RenderEntity(CLink<CEntity *> *pLink);
  static void StartRenderEntities();
  static void RemoveEntity(CLink<CEntity *> *pLink);
  static bool DeleteLeastUsedEntityRwObject(bool bVisibleOnly,
                                            uint32 ignoreFlags);
  static bool Save();
  static bool Load();
  static int32 GetDiscInDrive();
  static void ForceLayerToRead(int32 layer);
  static Int64 ms_memoryAvailable;
  static void PossiblyStreamCarOutAfterCreation(Int32 MI);
  static bool WeAreTryingToPhaseVehicleOut(Int32 MI);
  static void ClearSlots(Int32 SlotsToClear);
  static void StreamPedsForInterior(Int32 InteriorType);
  static Int32 FindMIPedSlotForInterior(Int32 Slot);
  static int32 GetGta3ImageIndex();
  static void LoadCdDirectory();
  static void LoadCdDirectory(const char *pDirName, int32 imgIndex);
  static void DeleteRwObjectsInSectorList(CPtrList &list, Int32 x = -1,
                                          Int32 y = -1);
  static void ProcessEntitiesInSectorList(CPtrList &list, float CenterX,
                                          float CenterY, float MinX, float MinY,
                                          float MaxX, float MaxY, float radius,
                                          uint32 reqFlag);
  static void ProcessEntitiesInSectorList(CPtrList &list, uint32 reqFlag);
  static void InstanceLoadedModelsInSectorList(CPtrList &list);
  static bool RemoveLeastUsedModel(uint32 ignoreFlags);
  static void DeleteRwObjectsBehindCamera(Int64 memory);
  static bool DeleteRwObjectsBehindCameraInSectorList(CPtrList &list,
                                                      Int64 memory);
  static bool DeleteRwObjectsNotInFrustumInSectorList(CPtrList &list,
                                                      Int64 memory);
  static bool AreAnimsUsedByRequestedModels(int32 index);
  // real name unknown: named from what it does, after
  // AreAnimsUsedByRequestedModels (was sub_409a90)
  static bool IsTxdUsedByRequestedModels(int32 txd);
  // real name unknown: named from what it does: removes unreferenced txds until
  // memory is free (was sub_40D270)
  static bool RemoveUnusedTxds(Int64 memory);
  // real name unknown: named from what it does: removes loaded txds from the
  // least used until memory is free (was sub_40d2f0)
  static bool RemoveLeastUsedTxds(Int64 memory);
  // sa_modern's (#5708, #6066): the streaming memory budget from sa.ini's
  // StreamingMemory and stream.ini, for Init2; the counts behind
  // IsTxdUsedByRequestedModels and AreAnimsUsedByRequestedModels, kept by
  // CStreamingInfo::SetStatus; and a rendered model's move to the front of the
  // loaded list (RenderEntity)
  static void ChooseMemoryBudget();
  // sa_modern's (#6066): the budget set (more at once, less stepped down to),
  // and Update's step of it: the step down and Auto's once a second
  static void SetMemoryBudget(Int64 budget, const char *pWhy);
  static void UpdateMemoryBudget();
  // sa_modern's (#6066): every file the images hold, as ms_memoryUsed would
  // count them all loaded; and sa.ini's StreamingMemory read into
  // CStreamingBudget (once: Init2, or the menu's row before it)
  static Int64 GetImagesSize();
  static void ReadMemoryChoice();
  static void GetStats(CStreamingStats *pStats);
  // Display > View Distance's Streaming Memory row (#6066): sa.ini's
  // StreamingMemory, 0 for Auto, else the megabytes; set, it's kept in sa.ini
  // and used at once (more at once, less stepped down to)
  static int32 GetMemoryChoice();
  static void SetMemoryChoice(int32 megabytes);
  // sa_modern's (#5778, #6066): the vehicle limit from sa.ini's
  // StreamingVehicleModels or the budget, for Init2, and whether a vehicle
  // model was asked for in the last STREAMING_VEHICLE_KEEP_REQUESTED_MS
  // (RequestModel keeps the times)
  static void ChooseVehicleModelLimit();
  static bool WasVehicleJustRequested(int32 MI);
  // sa_modern's (#5807): sa.ini's TrafficVariety, read with the vehicle limit,
  // and StreamVehiclesAndPeds' next car with it on (streaming.cpp, "Traffic
  // variety")
  static bool ms_bTrafficVariety;
  static int32 StreamVarietyCar();
  static void SetTrafficVariety(bool bOn); // Display > Other's Traffic Variety
                                           // row: kept in sa.ini, used at once
  static void CountPendingModel(int32 index, bool bPending);
  static void MarkModelUsed(int32 index);
  // sa_modern's (#5711, #5712): files the streaming gave up on, after
  // STREAMING_MAX_LOAD_FAILURES failed conversions or because they can't be
  // read into the buffer (streaming.cpp, "Load failures"). RequestModel refuses
  // them
  static bool IsModelGivenUp(int32 index);
  static void GiveUpOnModel(int32 index, const char *pWhy);
  static void ClearLoadFailures(int32 index);
  static bool RequestAgainAfterFailure(int32 index);
  static void DescribeFile(int32 index, char *pText, int32 size);
  // sa_modern's (#5711, #5712): MissingAssets.h's stand-ins for given-up files,
  // with sa.ini's ShowMissingAssets
  static bool HasStandIn(int32 index);
  static void LoadStandIn(int32 index);
  // sa_modern's (#5712): the streaming buffer's size, from the images' largest
  // entry and sa.ini's StreamingBufferKB
  static uint32 LargestEntryInImage(const char *pImageName);
  static void AllocateStreamingBuffer(int32 sectors);
  static void FitStreamingBuffer(const char *pImageName);
  static int32 GetCdImageOffset(int32 cdPosn);
  static int32 GetNextFileOnCd(int32 cdPosn, bool bUsePriority);
#if defined(PLATFORM_LINUX)
  static void
  HintNextFilesOnCd(uint32 posn); // the ports' (#5705): streaming.cpp
#endif
  static bool ProcessLoadingChannel(int32 ch);
  static bool ConvertBufferToObject(char *pBuffer, int32 index, int32 ch);
  static bool FinishLoadingLargeFile(char *pBuffer, int32 index);
  static void RetryLoadFile(int32 ch);
  static void StreamOneNewCar();
  static bool PlayerIsFlyingFast();
  static void StreamVehiclesAndPeds_Always(const CVector &posn);
  static void StreamVehiclesAndPeds();
  static bool AddToLoadedVehiclesList(int32 MI);

private:
  static bool ms_disableStreaming;

public:
  static CStreamingInfo ms_aInfoForModel[NUM_RESOURCE_IDS];

private:
  static uint32 ms_imageOffsets[NUM_STREAMING_IMAGES];
  static uint32 ms_imageSizes[NUM_STREAMING_IMAGES];
  static uint32 ms_interiorImageOffsets[2];
  // gta3.img's size: bytes, then sectors (LoadCdDirectory). 64-bit (#5998):
  // PC's uint32 held the bytes of an image over 4 GB wrapped. Only
  // GetCdImageOffset reads it, and nothing calls that
  static uint64 ms_imageSize;
  static uint32 ms_lastImageRead;
  static CStreamingInfo *ms_pStartLoadedList;
  static CStreamingInfo *ms_pEndLoadedList;
  static CStreamingInfo *ms_pStartRequestedList;
  static CStreamingInfo *ms_pEndRequestedList;
  static int32 ms_numModelsRequested;
  static Int64 ms_memoryUsed;
  static bool ms_bEnableRequestListPurge;
  static int32 desiredNumVehiclesLoaded;
  static Int32 ms_currentZoneType;
  static int16 ms_loadedGangs;
  static int16 ms_loadedGangCars;
  static int32 ms_lastCullZone;
  static int32 ms_numPriorityRequests;
  static bool m_bHarvesterModelsRequested;
  static int32 ms_oldSectorX;
  static int32 ms_oldSectorY;
  static int32 ms_channelError;
  static int32 ms_bIsInitialised;
  static CStreaming::StreamChannel ms_channel[NUM_STREAMING_CHANNELS];
  static char *ms_pStreamingBuffer[NUM_STREAMING_CHANNELS];
  static int32 ms_streamingBufferSize;
  static bool ms_bLoadingBigModel;
  static CDirectory *ms_pExtraObjectsDir;
  static CLinkList<CEntity *> ms_rwObjectInstances;
  static CStreamingFile ms_files[NUM_STREAMING_FILES];
  static bool m_bBoatsNeeded;

  // sa_modern's, not PC's (streaming.cpp says more at each). #5778: when each
  // vehicle model was last asked for (WasVehicleJustRequested)
  static uint32 ms_anVehicleRequestedAt[RESOURCE_ID_TXD];
  // #5708: the waiting models that use each TXD and anim file
  // (CountPendingModel), and the TXD and anim file each model counted. The
  // first two are TXDSTORE_SIZE and NUM_ANIM_BLOCKS long (streaming.cpp), which
  // this header doesn't include
  static uint16 ms_anTxdPendingUsers[];
  static uint16 ms_anAnimPendingUsers[];
  static int16 ms_anPendingModelTxd[NUM_RESOURCE_IDS];
  static int16 ms_anPendingModelAnims[NUM_RESOURCE_IDS];
#if defined(PLATFORM_LINUX)
  // #5705: sa.ini's StreamingPrefetch (-1 until read), and whether
  // LoadAllRequestedModels has the hints paused
  static int32 ms_nChosenStreamingPrefetch;
  static bool ms_bStreamingPrefetchPaused;
#endif
  // #5706: sa.ini's StreamingBudgetMs (-1 until read), and what it is
  static int32 ms_nChosenStreamingBudget;
  static int32 GetStreamingBudget();
  // #5709: PC's streaming frames this frame passed
  static int32 StreamingFramesElapsed();
  // #5713: an image that can't be used, and a read that kept failing, end the
  // game with a message
  static void ImageFailed(const char *pImageName, const char *pWhy);
  static void ReadFailed(uint32 posn, uint32 size);
  // #4860: an entity whose escalator is running isn't let go
  static bool EntityOwnsActiveEscalator(CEntity *pEntity);
  // #5708: the loaded list kept in the order the models were used
  static void MoveToFrontOfLoadedList(CStreamingInfo *pInfo,
                                      CStreamingInfo *pStart);

public:
  static int32 ms_numPedsLoaded;
  static Int32
      ms_NextPedToLoadFromGroup[18]; // one per POPCYCLE_TYPEGROUPS (PopCycle.h
                                     // isn't included here, #4452)
  static Int32 ms_pedsLoaded[MAX_PEDS_LOADED];
  static bool m_bStreamHarvesterModelsThisFrame;
  static CLoadedCarGroup ms_vehiclesLoaded;

private:
  // sa_modern's, not PC's (#5711, #5712; streaming.cpp): each file's failed
  // loads in a row, STREAMING_GIVEN_UP once given up
  static uint8 ms_anLoadFailures[NUM_RESOURCE_IDS];
};
