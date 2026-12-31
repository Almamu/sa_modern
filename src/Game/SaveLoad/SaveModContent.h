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
// else (Reuse). After a load that hid anything, one notice lists what it hid
// (ShowNotice).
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
  static bool IsHidden(uint8 block, int32 slot);
  // the slot holds something else now: what it hid is dropped
  static void Reuse(uint8 block, int32 slot);
  // a new game or a load: nothing hidden
  static void Clear();
  // after a load: one help message naming what it hid, if anything
  static void ShowNotice();

private:
  struct ModelName {
    char text[32];
  };
  static std::map<std::pair<uint8, int32>, ModelName> ms_hidden;
  static std::vector<ModelName> ms_skipped;
  static void NoteSkipped(const ModelName &name);
};
