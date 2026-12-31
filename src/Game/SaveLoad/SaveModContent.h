// Not PC's (#6065): what a save keeps of a mod's models, by name. Real names
// unknown: none of this is PC's.
//
// PC's form of a save names a model by its id, and PC 1.0 knows only its own.
// So a model PC's form can't hold (CSaveModContent::IsModModel: one past the
// stock ranges, or a vehicle outside PC's 400-611) is written there as PC's
// look-alike (a vehicle: CVehicleModelInfo::GetStockLookAlike) or as none, and
// its name goes in the save's record (SaveExtension::MODEL_NAME, by block and
// slot). A load gives the slot the named model back when it's loaded. When it
// isn't (the mod was taken out), "hide it, keep it" (docs/saves.md): the item
// doesn't spawn, not even as the look-alike, its name is written again by
// every later save, and it's dropped only once its slot is used for something
// else (Reuse). After a load that hid anything, the list of what it hid is
// handed to gtasamf's Mods window, an item at a time (ReportMissing, the shape
// of gtasamf's gtasamf_embed_missing_begin and _report; the log until the
// submodule has them), and one short help message points there (ShowNotice).
#pragma once

#include "../Core/dma.h"

// not <string>: the C++ library's <cstdio> undefines the ports' fopen
// (gtasa_linux_compat.h)
#include <map>
#include <utility>
#include <vector>

class CSaveModContent {
public:
  // a model PC's form can't hold: past the stock ranges (ModelInfo.h's
  // MODEL_ID_EXTRA_START on), or a vehicle outside PC's own
  static bool IsModModel(int32 model);

  // a save's: the model a block's slot holds, as PC's form writes it: the
  // model itself when PC's can hold it, else PC's look-alike for a vehicle and
  // -1 for anything else, with its name kept in the record. A hidden slot
  // (LoadModel) writes its name again, and its model as it is
  static int32 SaveModel(uint8 block, int32 slot, int32 model);
  // a load's: the model of a block's slot, PC's form's pcModel unless the
  // record names one; the named one when it's loaded, else pcModel with the
  // slot hidden (IsHidden) and its name noted for the notice
  static int32 LoadModel(uint8 block, int32 slot, int32 pcModel);
  // #6065: a slot's car colours (count bytes; none, a byte that means no
  // colour, is left as it is), as PC's form writes them: the nearest of PC's
  // 128 for one past them, the real ones kept in the record. A load's: the
  // record's when the game has those colours; else PC's form's (the nearest
  // stock ones) and the item still spawns: only a missing model hides one. The
  // real ones are written again by every later save (carried forward, so the
  // pack's colours come back with it), and the replacement is in the missing
  // list
  static void SaveColours(uint8 block, int32 slot, uint8 *pColours, int32 count,
                          int32 none);
  static void LoadColours(uint8 block, int32 slot, uint8 *pColours, int32 count,
                          int32 none);
  static bool IsHidden(uint8 block, int32 slot);
  // the slot holds something else now: what it hid is dropped
  static void Reuse(uint8 block, int32 slot);
  // a new game or a load: nothing hidden
  static void Clear();
  // after a load that hid anything: what it hid to the Mods window
  // (ReportMissing), and one help message pointing there (FES_MMS)
  static void ShowNotice();
  // a load's start: the last load's missing list dropped (gtasamf's
  // gtasamf_embed_missing_begin)
  static void BeginLoad();

private:
  struct ModelName {
    char text[32];
  };

  static std::map<std::pair<uint8, int32>, ModelName> ms_hidden;
  struct Colours {
    uint8 colours[8];
    int32 count;
  };
  static std::map<std::pair<uint8, int32>, Colours> ms_replacedColours;
  static int32 ms_nNumMissing; // what this load hid or replaced
  // an item a load hid (kind "vehicle", "object", "pickup" or "colour") or a
  // colour it replaced: to the Mods window, as gtasamf's
  // gtasamf_embed_missing_report(kind, name, where) takes it (the log until
  // the submodule has it)
  static void ReportMissing(const char *pKind, const char *pName, uint8 block);
  // the save block's place, as the Mods window names it ("garage"...)
  static const char *GetWhere(uint8 block);
  static const char *GetModelKind(uint8 block);
};
