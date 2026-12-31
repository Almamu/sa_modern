// not PC's: gtasamf's resource table (GtasamfResources.h). Every member runs on
// the game's main thread, inside gtasamf's calls from the streaming code,
// except cd_complete (none here: sa_modern's CdStream is polled, and its
// CdStreamWait asks gtasamf_embed_cd_busy)
#include "GtasamfResources.h"

#include "../ModelInfo/ModelInfo.h"
#include "../Renderer/Streaming.h"
#include "../RwStuff/TxdStore.h"
#include "FileLoader.h"
#include "General.h"

#include <string.h>

gtasamf_i32 GtasamfResources::ArchiveCount() {
  gtasamf_i32 n = 0;
  while (n < NUM_STREAMING_FILES && CStreaming::ms_files[n].m_name[0] != '\0')
    n++;
  return n;
}

const char *GtasamfResources::ArchiveName(gtasamf_i32 image) {
  return CStreaming::ms_files[image].m_name;
}

// the top 8 bits of the archive's read positions (CStreamingInfo::GetCdPosn
// adds m_lsn to the entry's sector)
gtasamf_u32 GtasamfResources::ArchiveHandle(gtasamf_i32 image) {
  return (gtasamf_u32)CStreaming::ms_files[image].m_lsn >> 24;
}

void GtasamfResources::SlotGet(gtasamf_i32 slot, gtasamf_i32 *image,
                               gtasamf_u32 *posn, gtasamf_u32 *size,
                               gtasamf_i32 *status, gtasamf_i32 *nextOnCd) {
  CStreamingInfo &info = CStreaming::ms_aInfoForModel[slot];
  *image = info.m_image;
  *posn = info.m_cdPosn;
  *size = info.m_cdSize;
  *status = info.m_status;
  *nextOnCd = info.m_nextModelOnCd;
}

void GtasamfResources::SlotSet(gtasamf_i32 slot, gtasamf_i32 image,
                               gtasamf_u32 posn, gtasamf_u32 size) {
  CStreamingInfo &info = CStreaming::ms_aInfoForModel[slot];
  info.SetCdImage(image);
  info.SetCdPosnAndSize(posn, size);
}

void GtasamfResources::SlotSetNextOnCd(gtasamf_i32 slot, gtasamf_i32 next) {
  CStreaming::ms_aInfoForModel[slot].SetNextModelOnCd((int32)next);
}

gtasamf_u32 GtasamfResources::BufferSectors() {
  return (gtasamf_u32)CStreaming::ms_streamingBufferSize;
}

// only before CStreaming allocates the buffer (Init2, after LoadCdDirectory)
gtasamf_i32 GtasamfResources::BufferGrow(gtasamf_u32 sectors) {
  if (CStreaming::ms_pStreamingBuffer[0] != nullptr)
    return 0;
  if ((int32)sectors > CStreaming::ms_streamingBufferSize)
    CStreaming::ms_streamingBufferSize = (int32)sectors;
  return 1;
}

namespace {

gtasamf_i32 GTASAMF_CDECL GtasamfArchiveCount() {
  return GtasamfResources::ArchiveCount();
}
const char *GTASAMF_CDECL GtasamfArchiveName(gtasamf_i32 image) {
  return GtasamfResources::ArchiveName(image);
}
gtasamf_u32 GTASAMF_CDECL GtasamfArchiveHandle(gtasamf_i32 image) {
  return GtasamfResources::ArchiveHandle(image);
}
gtasamf_i32 GTASAMF_CDECL GtasamfSlotCount() { return NUM_RESOURCE_IDS_ALL; }
void GTASAMF_CDECL GtasamfSlotGet(gtasamf_i32 slot, gtasamf_i32 *image,
                                  gtasamf_u32 *posn, gtasamf_u32 *size,
                                  gtasamf_i32 *status, gtasamf_i32 *nextOnCd) {
  GtasamfResources::SlotGet(slot, image, posn, size, status, nextOnCd);
}
void GTASAMF_CDECL GtasamfSlotSet(gtasamf_i32 slot, gtasamf_i32 image,
                                  gtasamf_u32 posn, gtasamf_u32 size) {
  GtasamfResources::SlotSet(slot, image, posn, size);
}
void GTASAMF_CDECL GtasamfSlotSetNextOnCd(gtasamf_i32 slot, gtasamf_i32 next) {
  GtasamfResources::SlotSetNextOnCd(slot, next);
}
gtasamf_u32 GTASAMF_CDECL GtasamfBufferSectors() {
  return GtasamfResources::BufferSectors();
}
gtasamf_i32 GTASAMF_CDECL GtasamfBufferGrow(gtasamf_u32 sectors) {
  return GtasamfResources::BufferGrow(sectors);
}

// the streaming slot of a model or texture dictionary the game's data names
// but no archive has ("infernus.dff"), or -1: what LoadCdDirectory would give
// it
gtasamf_i32 GTASAMF_CDECL GtasamfSlotForName(const char *entry) {
  char name[32];
  const char *dot = strrchr(entry, '.');
  if (dot == nullptr || dot - entry >= (int)sizeof name)
    return -1;
  memcpy(name, entry, dot - entry);
  name[dot - entry] = '\0';
  if (!CGeneral::faststricmp(dot, ".dff")) {
    int32 index = -1;
    return CModelInfo::GetModelInfo(name, &index) ? index : -1;
  }
  if (!CGeneral::faststricmp(dot, ".txd")) {
    int32 slot = CTxdStore::FindTxdSlot(name);
    return slot >= 0 ? CStreaming::TxdResource(slot) : -1;
  }
  return -1;
}

// a pack's IDE file, read as one of gta.dat's (LoadLevel's IDE lines)
void GTASAMF_CDECL GtasamfLoadIde(const char *path) {
  CFileLoader::LoadObjectTypes(path);
}

} // namespace

const gtasamf_embed_resources *GtasamfResourcesTable() {
  static gtasamf_embed_resources table;
  if (table.struct_size == 0) {
    memset(&table, 0, sizeof table);
    table.struct_size = sizeof table;
    // sounds and tracks aren't called yet (their kinds are reported
    // unavailable): archives, loose files and IDE files
    table.calls = GTASAMF_EMBED_RES_LOOSE;
    table.game_dir = nullptr; // the current folder, the game's
    table.archive_count = GtasamfArchiveCount;
    table.archive_name = GtasamfArchiveName;
    table.archive_handle = GtasamfArchiveHandle;
    table.slot_count = GtasamfSlotCount;
    table.slot_get = GtasamfSlotGet;
    table.slot_set = GtasamfSlotSet;
    table.slot_set_next_on_cd = GtasamfSlotSetNextOnCd;
    table.buffer_sectors = GtasamfBufferSectors;
    table.buffer_grow = GtasamfBufferGrow;
    table.slot_for_name = GtasamfSlotForName;
    table.load_ide = GtasamfLoadIde;
  }
  return &table;
}
