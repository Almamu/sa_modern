# 2026-12-30: the model info stores sized by the data, and a name index (lim1, #6064 part 1)

**Done.** The first part of #6064 (load-time tables sized from the data): the model infos.
- **`CStore` grows in blocks.** Its `SIZE` is the first block, PC's whole store. `GetNextItem` takes another block of
  `SIZE` when it's full, where PC's went on past its end. Each item keeps the place it was given out at (the model infos
  and 2d effects are pointed at); `operator[]` finds an item by its number and `GetIndex` gives an item's number. The
  blocks are kept for the store's next use after `SetItemsUsed(0)`, as PC's array was. That covers all nine model info
  stores (atomic 14000, damage 70, time 169, weapon 51, clump 92, vehicle 212, ped 278 and the LOD ones) and the 2d
  effects (100, which PC's own files fill to 97). The 2d effects' users moved from `FirstElement()[n]` to `store[n]`.
- **The ids bound the stores.** `CFileLoader::IsModelIdLoadable` leaves out an .ide line, with a log line, if its model
  has no place:
  - an id outside the 20000 model infos, which PC wrote past;
  - a vehicle outside PC's 400-611, where the tables indexed by a vehicle's id are (its audio settings, the streaming's
    vehicle counts);
  - a ped at or above `DARKEL_NUM_MODELS` (800), the size of CDarkel's kills by model.
  Moving the ranges is #6065's.
- **2dfx lines** for a model that isn't there are left out with a log line (PC used a null model), as are effects past
  what a model's int16 first effect and uint8 count reach.
- **A name index for `GetModelInfo(name)`.** `CModelInfo` keeps each hash key's ids, in order, and each model info's
  id. `SetModelInfo` (now out of line) and `CBaseModelInfo::SetModelName` (now in BaseModelInfo.cpp, through
  `NoteModelName`) keep it current, including the cutscene's and the streaming's renames. The three lookups find in it
  the id PC's walks found:
  - by name: the first id at or after the last one found, or else the last before it;
  - by key: the first id;
  - in a range: the first id from its start.

**Checked.**
- `store` (new ctest): 100 items in a store of 7 each stay where they were given out, are found both ways, are all
  visited by `ForAllItemsUsed`, and are given out at the same places after `SetItemsUsed(0)`.
- Headless pixel compare against main on the usual scenes.
- Stress: a scratch data copy (never deps/game) with an extra .ide (`data/lim1.ide`, scratch only), and a scratch check
  of the index against PC's walk.
