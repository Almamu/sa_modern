// not PC's: gtasamf's resource table (GtasamfResources.h). Every member runs on
// the game's main thread, inside gtasamf's calls from the streaming code,
// except cd_complete (none here: sa_modern's CdStream is polled, and its
// CdStreamWait asks gtasamf_embed_cd_busy)
#include "GtasamfResources.h"

#include "../Buildings/IplStore.h"
#include "../ModelInfo/ModelInfo.h"
#include "../Renderer/Streaming.h"
#include "../RwStuff/TxdStore.h"
#include "General.h"
#include "PS2Assets.h"

#include <ctype.h>
#include <string.h>

gtasamf_i32 CGtasamfResources::ArchiveCount() {
  gtasamf_i32 n = 0;
  while (n < NUM_STREAMING_FILES && CStreaming::ms_files[n].m_name[0] != '\0')
    n++;
  return n;
}

// the archive's path without the spaces gta.dat's IMG lines end with (LoadLine
// turns their CR LF into spaces, and the game opens the file with them, which
// Windows' and the ports' opens take): gtasamf opens the archive by this name
// to read its directory, and with "MODELS\CUTSCENE.IMG " it found none, so a
// pack's entries of cutscene.img were never served (sa_modern#6226, #5731)
const char *CGtasamfResources::ArchiveName(gtasamf_i32 image) {
  static char names[NUM_STREAMING_FILES]
                   [sizeof(CStreaming::ms_files[0].m_name)];
  char *pName = names[image];
  strncpy(pName, CStreaming::ms_files[image].m_name, sizeof(names[0]) - 1);
  pName[sizeof(names[0]) - 1] = '\0';
  size_t length = strlen(pName);
  while (length > 0 && isspace((unsigned char)pName[length - 1]))
    pName[--length] = '\0';
  return pName;
}

// the top 8 bits of the archive's read positions (CStreamingInfo::GetCdPosn
// adds m_lsn to the entry's sector)
gtasamf_u32 CGtasamfResources::ArchiveHandle(gtasamf_i32 image) {
  return (gtasamf_u32)CStreaming::ms_files[image].m_lsn >> 24;
}

void CGtasamfResources::SlotGet(gtasamf_i32 slot, gtasamf_i32 *image,
                                gtasamf_u32 *posn, gtasamf_u32 *size,
                                gtasamf_i32 *status, gtasamf_i32 *nextOnCd) {
  CStreamingInfo &info = CStreaming::ms_aInfoForModel[slot];
  *image = info.m_image;
  *posn = info.m_cdPosn;
  *size = info.m_cdSize;
  *status = info.m_status;
  *nextOnCd = info.m_nextModelOnCd;
}

void CGtasamfResources::SlotSet(gtasamf_i32 slot, gtasamf_i32 image,
                                gtasamf_u32 posn, gtasamf_u32 size) {
  CStreamingInfo &info = CStreaming::ms_aInfoForModel[slot];
  info.SetCdImage(image);
  info.SetCdPosnAndSize(posn, size);
}

void CGtasamfResources::SlotSetNextOnCd(gtasamf_i32 slot, gtasamf_i32 next) {
  CStreaming::ms_aInfoForModel[slot].SetNextModelOnCd((int32)next);
}

gtasamf_u32 CGtasamfResources::BufferSectors() {
  return (gtasamf_u32)CStreaming::ms_streamingBufferSize;
}

// only before CStreaming allocates the buffer (Init2, after LoadCdDirectory)
gtasamf_i32 CGtasamfResources::BufferGrow(gtasamf_u32 sectors) {
  if (CStreaming::ms_pStreamingBuffer[0] != nullptr)
    return 0;
  if ((int32)sectors > CStreaming::ms_streamingBufferSize)
    CStreaming::ms_streamingBufferSize = (int32)sectors;
  return 1;
}

// #6145: the file-scope state and helpers, CGtasamfResources's
struct CGtasamfResources::Entries {
  static gtasamf_i32 GTASAMF_CDECL GtasamfArchiveCount() {
    return CGtasamfResources::ArchiveCount();
  }
  static const char *GTASAMF_CDECL GtasamfArchiveName(gtasamf_i32 image) {
    return CGtasamfResources::ArchiveName(image);
  }
  static gtasamf_u32 GTASAMF_CDECL GtasamfArchiveHandle(gtasamf_i32 image) {
    return CGtasamfResources::ArchiveHandle(image);
  }
  static gtasamf_i32 GTASAMF_CDECL GtasamfSlotCount() {
    return NUM_RESOURCE_IDS_ALL; // #6065: the ids past PC's too
  }
  static void GTASAMF_CDECL GtasamfSlotGet(gtasamf_i32 slot, gtasamf_i32 *image,
                                           gtasamf_u32 *posn, gtasamf_u32 *size,
                                           gtasamf_i32 *status,
                                           gtasamf_i32 *nextOnCd) {
    CGtasamfResources::SlotGet(slot, image, posn, size, status, nextOnCd);
  }
  static void GTASAMF_CDECL GtasamfSlotSet(gtasamf_i32 slot, gtasamf_i32 image,
                                           gtasamf_u32 posn, gtasamf_u32 size) {
    CGtasamfResources::SlotSet(slot, image, posn, size);
  }
  static void GTASAMF_CDECL GtasamfSlotSetNextOnCd(gtasamf_i32 slot,
                                                   gtasamf_i32 next) {
    CGtasamfResources::SlotSetNextOnCd(slot, next);
  }
  static gtasamf_u32 GTASAMF_CDECL GtasamfBufferSectors() {
    return CGtasamfResources::BufferSectors();
  }
  static gtasamf_i32 GTASAMF_CDECL GtasamfBufferGrow(gtasamf_u32 sectors) {
    return CGtasamfResources::BufferGrow(sectors);
  }

  // the streaming slot of a model or texture dictionary the game's data names
  // but no archive has ("infernus.dff"), or -1: what LoadCdDirectory would give
  // it
  static gtasamf_i32 GTASAMF_CDECL GtasamfSlotForName(const char *entry) {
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
    // gtasamf 0.7: a streamed IPL ("lan_stream3.ipl") gets a slot as
    // LoadCdDirectory gives an archive's: the PS2 disc's map as a pack has 65
    // that PC's archives haven't, whose buildings its text IPLs' LODs stand for
    // (LoadScene's AddBuildingInstancesToWorld gave such a LOD no collision)
    char lower[32];
    size_t i = 0;
    for (; name[i] != '\0'; i++)
      lower[i] = (char)tolower((unsigned char)name[i]);
    lower[i] = '\0';
    if (!CGeneral::faststricmp(dot, ".ipl") && strstr(lower, "_stream")) {
      int32 slot = CIplStore::FindIplSlot(name);
      if (slot == -1)
        slot = CIplStore::AddIplSlot(name);
      return slot >= 0 ? CStreaming::IplResource(slot) : -1;
    }
    return -1;
  }

  // gtasamf 0.7: a pack's files checked before it's used, at gtasamf's start
  // (its load_ide, the packs' IDE files, is no longer called from 0.6: an
  // entry's IDE lines are in gtasamf's generated gta.dat, which LoadLevel
  // reads)
  static gtasamf_i32 GTASAMF_CDECL GtasamfCheckEntry(const char *folder,
                                                     const char *const *files,
                                                     gtasamf_u32 count,
                                                     char *reason,
                                                     gtasamf_u32 cap) {
    return CPS2Assets::CheckEntry(folder, files, count, reason, cap) ? 1 : 0;
  }
};

const gtasamf_embed_resources *CGtasamfResources::GetTable() {
  static gtasamf_embed_resources table;
  if (table.struct_size == 0) {
    memset(&table, 0, sizeof table);
    table.struct_size = sizeof table;
    // sounds and tracks aren't called yet (their kinds are reported
    // unavailable): archives, loose files and data files (gtasamf 0.6)
    table.calls = GTASAMF_EMBED_RES_LOOSE;
    table.game_dir = nullptr; // the current folder, the game's
    table.archive_count = Entries::GtasamfArchiveCount;
    table.archive_name = Entries::GtasamfArchiveName;
    table.archive_handle = Entries::GtasamfArchiveHandle;
    table.slot_count = Entries::GtasamfSlotCount;
    table.slot_get = Entries::GtasamfSlotGet;
    table.slot_set = Entries::GtasamfSlotSet;
    table.slot_set_next_on_cd = Entries::GtasamfSlotSetNextOnCd;
    table.buffer_sectors = Entries::GtasamfBufferSectors;
    table.buffer_grow = Entries::GtasamfBufferGrow;
    table.slot_for_name = Entries::GtasamfSlotForName;
    table.check_entry = Entries::GtasamfCheckEntry; // the PS2 disc's map
  }
  return &table;
}
