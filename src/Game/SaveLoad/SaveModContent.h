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
// handed to gtasamf's Mods window, an item at a time (ReportMissing:
// gtasamf_embed_missing_begin and _report, gtasamf 0.7, which logs each), and
// one short help message points there (ShowNotice).
#pragma once

#include "../Core/dma.h"

// not <string>: the C++ library's <cstdio> undefines the ports' fopen
// (gtasa_linux_compat.h)
#include <map>
#include <utility>
#include <vector>

// #6065: the slots a block's items are named by (in the record and here) where
// the block has more than one array of them; the SCRIPTS block's brains are
// named by their index. Not PC's: real names unknown
#define SAVE_MOD_SLOT_OBJECT 0x10000 // POOLS: a mission object's pool slot
#define SAVE_MOD_SLOT_SWAP                                                     \
  0x1000                                // SCRIPTS: a building swap's new model
                                        // (+ 2 * index), its old one (+ 1)
#define SAVE_MOD_SLOT_ANIM_GROUP 0x2000 // SCRIPTS: an attached group's ped
#define SAVE_MOD_SLOT_BLOCKED                                                  \
  0x3000 // SCRIPTS: a vehicle model the
         // scripts block

class CSaveModContent {
public:
  // a model PC's form can't hold: past the stock ranges (ModelInfo.h's
  // MODEL_ID_EXTRA_START on), a vehicle outside PC's own, or (#6065) one at an
  // id PC 1.0 has no model at (data\pc-map.txt, CSaveTranslation::IsPcModel:
  // a mod's ped, object or vehicle in a free id), but with the PS2 asset set,
  // whose own translation names its models
  static bool IsModModel(int32 model);

  // a save's: the model a block's slot holds, as PC's form writes it: the
  // model itself when PC's can hold it, else PC's look-alike for a vehicle and
  // -1 for anything else, with its name kept in the record. A hidden slot
  // (LoadModel) writes its name again, and its model as it is
  static int32 SaveModel(uint8 block, int32 slot, int32 model);
  // a load's: the model of a block's slot, PC's form's pcModel unless the
  // record names one; the named one when it's loaded, else pcModel with the
  // slot hidden (IsHidden) and its name noted for the notice
  // pKind names the item for the missing list ("vehicle", "ped",
  // "object"...); the block's own when nullptr
  static int32 LoadModel(uint8 block, int32 slot, int32 pcModel,
                         const char *pKind = nullptr);
  // #6065: an item that has no place in the game while it's hidden (a mission
  // object, a building swap, an attached animation group): a load keeps what
  // the next save writes again for it (HideData: its record entry's kind and
  // data), and the names of its models
  // (HideName, for a model of it that is loaded). Each save writes them again
  // (GetHiddenSlots, GetHiddenData, then SaveModel(block, slot, -1) for its
  // names) or, once the slot holds something else, drops them (Reuse)
  static void HideData(uint8 block, int32 slot, uint8 kind, const void *pData,
                       size_t size);
  static void HideName(uint8 block, int32 slot, const char *pName);
  static std::vector<int32> GetHiddenSlots(uint8 block, uint8 kind);
  static const std::vector<uint8> *GetHiddenData(uint8 block, int32 slot);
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
  struct HiddenData {
    uint8 kind;
    std::vector<uint8> data;
  };
  static std::map<std::pair<uint8, int32>, HiddenData> ms_hiddenData;
  struct Colours {
    uint8 colours[8];
    int32 count;
  };
  static std::map<std::pair<uint8, int32>, Colours> ms_replacedColours;
  static int32 ms_nNumMissing; // what this load hid or replaced
  // an item a load hid (kind "vehicle", "object", "pickup" or "colour") or a
  // colour it replaced: to the Mods window
  // (gtasamf_embed_missing_report(kind, name, where))
  static void ReportMissing(const char *pKind, const char *pName, uint8 block,
                            int32 slot);
  // the save block's place, as the Mods window names it ("garage"...), and the
  // kind of model its slot holds
  static const char *GetWhere(uint8 block, int32 slot);
  static const char *GetModelKind(uint8 block, int32 slot);
};
