#pragma once

// not PC's: what gtasamf's resource packs (thirdparty/gtasamf, specs 008 and
// 009) need from the game: CStreaming's table and archives, the name lookups
// for added entries, and the check of a pack before it's used (the PS2 disc's
// map, PS2Assets.h). Passed at start in
// gtasamf_embed_game.resources; on retail PC gtasamf reads the same through the
// symbols file (its contracts/embed-resources.md). The game calls gtasamf at
// the functions retail hooks: CStreaming::LoadCdDirectory (both),
// CdStreamRead, CdStreamGetStatus, CdStreamSync, CdStreamWait,
// CStreaming::RequestFile, RwStreamOpen and CFileMgr::OpenFile
#include "gtasamf/embed.h"

// gtasamf reads and adjusts the streaming table through this (a friend of
// CStreaming and CStreamingInfo, whose members are private)
// #6145: was struct GtasamfResources, with GtasamfResourcesTable and its
// entries file-scope
class CGtasamfResources {
public:
  static const gtasamf_embed_resources *GetTable();

  static gtasamf_i32 ArchiveCount();
  static const char *ArchiveName(gtasamf_i32 image);
  static gtasamf_u32 ArchiveHandle(gtasamf_i32 image);
  static void SlotGet(gtasamf_i32 slot, gtasamf_i32 *image, gtasamf_u32 *posn,
                      gtasamf_u32 *size, gtasamf_i32 *status,
                      gtasamf_i32 *nextOnCd);
  static void SlotSet(gtasamf_i32 slot, gtasamf_i32 image, gtasamf_u32 posn,
                      gtasamf_u32 size);
  static void SlotSetNextOnCd(gtasamf_i32 slot, gtasamf_i32 next);
  static gtasamf_u32 BufferSectors();
  static gtasamf_i32 BufferGrow(gtasamf_u32 sectors);

private:
  // the table's entries (GtasamfResources.cpp)
  struct Entries;
};
