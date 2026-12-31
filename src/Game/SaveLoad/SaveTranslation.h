#pragma once

#include "../Core/dma.h"
#include "SaveTranslationCore.h"

#include <stddef.h>
#include <vector>

// #5949: the save translation layer, the game's side (SaveTranslationCore.h
// has the tables and the record). A save is always PC's form on disk. With the
// PS2 asset set in use (PS2Assets.h), what the save holds of the map is turned
// into PC's as it's written and back as it's read:
// - a model id by the model's name (PC's from assets' data\pc-map.txt, the
//   running game's from its own IDEs);
// - an IPL slot by its name;
// - a building or a dummy of the text IPLs by its model and position.
// Whatever has no equal in PC's map is left out of PC's form, said in the log,
// and kept in the extension record at the end of the save's padding, which only
// a game with the PS2 set reads (and only while it still fits the save). With
// PC's files, nothing changes: every function gives back what it's given.
// #6145: was namespace SaveTranslation, its state and helpers file-scope
class CSaveTranslation {
public:
  // whether saves are translated (the PS2 asset set in use)
  static bool Active();

  // the save round trip's test with no game files (SaveRoundTrip.cpp,
  // tools/save-roundtrip.py codec --ps2): translation on, with PC's side from
  // pc-map.txt's text and the running game's from tests/saves/ps2-map.txt's
  // (the same format); false if either has no model
  static bool UseTestTables(const char *pPcText, size_t pcSize,
                            const char *pRunText, size_t runSize);

  // GenericSave's: before the blocks (the record emptied, the running game's
  // tables made), the SIMPLE_VARIABLES structure written (the record's stamp),
  // and after the blocks (the record to write at the end of the padding; empty
  // with PC's files)
  static void BeginSave();
  static void Stamp(const void *pSimpleVariables, size_t size);
  // #6065: room is the bytes the padding has for the record
  static std::vector<uint8_t> EndSave(size_t room);

  // GenericLoad's: before the blocks, with the save's file and the size of its
  // SIMPLE_VARIABLES structure (the record read, if the save has one that fits
  // it), and after them
  static void BeginLoad(const char *pFilename, size_t simpleVariablesSize);
  static void EndLoad();

  // the running game's ids and indices as PC's (ToPc) and back (FromPc); -1
  // when the other set has no equal. Identity with PC's files
  static int32 ModelToPc(int32 index);
  static int32 ModelFromPc(int32 index);
  static int32 IplToPc(int32 index);
  static int32 IplFromPc(int32 index);
  static int32 BuildingToPc(int32 index);
  static int32 BuildingFromPc(int32 index);
  static int32 DummyToPc(int32 index);
  static int32 DummyFromPc(int32 index);
  // a streaming resource (CStreaming's index): models and IPLs as above; the
  // other kinds that both sets number alike (nodes, car recordings, the
  // script's) as they are; texture dictionaries, collision files and animation
  // blocks, which the sets number by their images, have no equal
  static int32 ResourceToPc(int32 index);
  static int32 ResourceFromPc(int32 index);
  // #6065: whether PC 1.0 has a model at this id (data\pc-map.txt), for
  // CSaveModContent::IsModModel; every id is when the map isn't there
  static bool IsPcModel(int32 index);

  // the record: a value of the running game's, kept for a game with the PS2
  // set, or (#6065) what's past PC's sizes, kept in any build; priority is
  // SaveExtension::Priority's
  static void Keep(uint8 block, uint8 kind, int32 slot, const void *pData,
                   size_t size, uint8 priority = SaveExtension::PRIORITY_PS2);
  // what the save's record kept (BeginLoad), or nullptr
  static const SaveExtensionEntry *Kept(uint8 block, uint8 kind, int32 slot);
  static const std::vector<SaveExtensionEntry> &AllKept();

  // the log's line for something left out of a save or skipped in a load
  static void Skipped(const char *pWhat, int32 value);

private:
  // #6145: these were SaveTranslation.cpp's file-scope state and helpers
  static bool ms_bTablesLoaded;
  static bool ms_bTestTables; // UseTestTables
  static bool ms_bPcMapLoaded;
  static bool ms_bPcMapTried; // LoadPcMap
  static SaveTranslationTables ms_Tables;
  static SaveExtension ms_Record; // what this save keeps (BeginSave)
  static SaveExtension ms_Loaded; // what the save being loaded kept (BeginLoad)
  static uint32 ms_nStamp;
  static int32 ms_nSkippedCount;

  static void ReadRunModels(const char *pDatFile);
  static void LoadTables();
  static void LoadPcMap();
  static void ReadRunWorld();
  static int32 Resource(int32 index, bool toPc);
};
