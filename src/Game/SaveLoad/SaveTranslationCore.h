#pragma once

// #5949: the save translation layer's tables and its extension record, with
// nothing of the game in them, so that the tests can run them on their own
// (port/linux/tests/save_translation.cpp). SaveTranslation.h is the game's
// side.
//
// A save is always PC's form on disk. With the PS2 asset set, the running
// game's models, IPL slots and static buildings are the PS2's: each is turned
// into PC's by its identity (a model by its name; a building or a dummy of the
// text IPLs by its model's name and position) and back. What PC's data has no
// equal for is left out of PC's form and kept in the extension record, which is
// written in the save's padding and read back only by a game with the PS2 set.

#include <stddef.h>
#include <stdint.h>
#include <string>
#include <unordered_map>
#include <vector>

// a name known by its index in one of the two sets (PC's or the running
// game's): a model's (by id) or an IPL slot's (by slot); names compared in
// upper case, as CKeyGen's keys are
class SaveNameTable {
public:
  void Clear();
  void Set(int32_t index, const std::string &name);
  // the index of a name, or -1
  int32_t Find(const std::string &name) const;
  // the name at an index, or ""
  const std::string &Name(int32_t index) const;
  size_t Size() const { return names.size(); }

private:
  std::vector<std::string> names;
  std::unordered_map<std::string, int32_t> indices;
};

// a building or a dummy of the text IPLs: its model's name and its position in
// 1/8 m (the text IPLs' positions, which both sets write with the same digits)
struct SaveIdentity {
  std::string model;
  int32_t x, y, z;

  static SaveIdentity Make(const std::string &model, float x, float y, float z);
  std::string Key() const;
};

// the identities of a pool's static entities, by pool index
class SaveIdentityTable {
public:
  void Clear();
  void Set(int32_t index, const SaveIdentity &identity);
  // the index of an identity, or -1; a position up to 1/2 m off is taken
  // when there's no exact one, the nearest of the same model
  int32_t Find(const SaveIdentity &identity) const;
  // false when the index has no static entity
  bool Get(int32_t index, SaveIdentity *pIdentity) const;
  size_t Size() const { return valid.size(); }

private:
  std::vector<SaveIdentity> identities;
  std::vector<bool> valid;
  std::unordered_map<std::string, int32_t> exact;
  std::unordered_multimap<std::string, int32_t> byModel;
};

// both sets' tables: PC's (pc*) and the running game's (run*)
struct SaveTranslationTables {
  SaveNameTable pcModels, runModels;
  SaveNameTable pcIpls, runIpls;
  SaveIdentityTable pcBuildings, runBuildings;
  SaveIdentityTable pcDummies, runDummies;

  // the running game's index of something saved in PC's form, and back; -1
  // when the other set has no equal
  int32_t ModelToPc(int32_t index) const;
  int32_t ModelFromPc(int32_t index) const;
  int32_t IplToPc(int32_t index) const;
  int32_t IplFromPc(int32_t index) const;
  int32_t BuildingToPc(int32_t index) const;
  int32_t BuildingFromPc(int32_t index) const;
  int32_t DummyToPc(int32_t index) const;
  int32_t DummyFromPc(int32_t index) const;

  // PC's side from assets/data/pc-map.txt (tools/ps2-tables.py: its model,
  // ipl, building and dummy lines); each model's draw distance, by its name in
  // upper case, into pDistances when given. False when it has no model
  bool LoadPcMap(const char *pText, size_t size,
                 std::unordered_map<std::string, float> *pDistances);
};

// the extension record: the running game's values that PC's form left out, by
// block, kind and slot
struct SaveExtensionEntry {
  uint8_t block;
  uint8_t kind;
  int32_t slot;
  std::vector<uint8_t> data;
  // #6065: which entries are kept first when the record doesn't fit the save's
  // padding (lower first; SaveExtension::Priority). Not written
  uint8_t priority = 0;
};

class SaveExtension {
public:
  // its kinds (the blocks' own)
  enum Kind : uint8_t {
    OBJECT = 1,    // POOLS: an object (pool index, model, CObjectSaveStructure)
    PICKUP = 2,    // PICKUPS: a pickup's CPickupSerialize
    BRAIN = 3,     // SCRIPTS: an object brain's model (int16)
    SWAP = 4,      // SCRIPTS: a building swap (type, index, new, old: int32s)
    INVISIBLE = 5, // SCRIPTS: an invisibility setting (type, index: int32s)
    STREAMING = 6, // STREAMING: a resource's flags (uint8)
    IPL = 7,       // IPLS: a slot's loaded flag (uint8)
    // #6065: what's past PC's sizes (the limits), in any build. Builds before
    // #6065 decode the record but ask only for their kinds above, so these
    // are passed over
    PICKUP_EXTRA = 8,     // PICKUPS: a pickup past PC's 620 (CPickupSerialize)
    PICKUP_COLLECTED = 9, // PICKUPS: a collected pickup's id past PC's 620
                          // (int32), at its place in the list
    BLIP_TRACE = 10,      // RADAR: a trace past PC's 175, or one of PC's
                          // naming what PC's form can't (a pickup past 620,
                          // an entry exit past 400): sRadarTraceSerialize,
                          // its entry exit as the pool index + 1
    BLIP_HANDLE = 11,     // SIMPLE_VARIABLES (the waypoint) and GANGWARS (the
                          // attack's blip): a blip's handle past PC's 175
                          // (int32)
    CARGEN_EXTRA = 12,    // CARGENERATORS: a generator past PC's 500
                          // (CCarGenerator)
    ENTRYEXIT_EXTRA = 13, // ENTRYEXIT: an entry exit past PC's 400, or one of
                          // PC's linked past them: its flags (uint16) and
                          // link (int16)
    ENTRYEXIT_STACK = 14, // ENTRYEXIT: the stack when an entry of it is past
                          // PC's 400: each entry's index (int16)
    GARAGE_EXTRA = 15,    // GARAGES: a garage past PC's 50 (CSaveGarage)
    STUNTJUMP_EXTRA = 16, // STUNTJUMPS: a jump past PC's 256 (CStuntJump)
    ZONE_INFO_EXTRA = 17, // ZONES: a zone info past PC's 380: the InfoLabel
                          // of a zone it's for (8 bytes) and its CZoneInfo
    ZONE_INFO_INDEX = 18, // ZONES: one of PC's 380 zones whose info is past
                          // PC's 380: the info's index (int16)
    ZONE_GANGWAR = 19,    // GANGWARS: a war over a zone or zone info past
                          // PC's 380: its State, State2, zone info and zone
                          // (int32s)
    // #6065: a mod's models, by name (SaveModContent.h)
    MODEL_NAME = 20,      // any block: the name of a slot's model, which PC's
                          // form holds as PC's look-alike or as none
    PICKUP_MODEL = 21,    // PICKUPS: a pickup of PC's 620 whose model PC's
                          // form can't hold, none there (CPickupSerialize)
    STREAMING_NAMED = 22, // STREAMING: a loaded resource past PC's ids: its
                          // flags (uint8), then its image entry's name
    IPL_NAMED = 23,       // IPLS: a loaded and ignored IPL slot past PC's 256:
                          // its name
    COLOURS = 24,         // any block: a slot's car colours (bytes) when one
                          // is past PC's 128, which PC's form holds as the
                          // nearest of PC's
    OBJECT_MODEL = 25,    // POOLS: a mission object whose model PC's form
                          // can't hold, none there: its pool handle (int32)
                          // and CObjectSaveStructure
    SWAP_MODEL = 26,      // SCRIPTS: a building swap to or from such a
                          // model, none in PC's form: type, index, new, old
                          // (int32s)
    ANIMGROUP_MODEL = 27, // SCRIPTS: an animation group attached to such a
                          // ped, none in PC's form
                          // (anim_group_attached_to_char)
  };
  // #6065: the order whole entries are kept in when the record doesn't fit
  // (docs/saves.md, "The save record")
  enum Priority : uint8_t {
    PRIORITY_PS2 = 0,        // the PS2 asset set's (#5949)
    PRIORITY_NAMES = 1,      // mod models' names, and what's kept unplaced
    PRIORITY_CORRECTS = 2,   // what corrects PC's slots (a real colour, model)
    PRIORITY_HARD = 3,       // extras hard to make again (garages' cars...)
    PRIORITY_MADE_AGAIN = 4, // extras that come back by themselves (blips)
    PRIORITY_DROPPED = 5,    // the game's dropped money and weapons
  };

  void Clear();
  void Add(uint8_t block, uint8_t kind, int32_t slot, const void *pData,
           size_t size, uint8_t priority = PRIORITY_PS2);
  const SaveExtensionEntry *Find(uint8_t block, uint8_t kind,
                                 int32_t slot) const;
  const std::vector<SaveExtensionEntry> &Entries() const { return entries; }
  bool Empty() const { return entries.empty(); }

  // the record as it's written at the end of the save's padding: the entries,
  // then the trailer (the entries' size, the CRC-32 of the save's first block,
  // the tag), which ends right before the save's checksum. stamp is the CRC-32
  // of the save's SIMPLE_VARIABLES structure (with the time of the save), so a
  // save written again by any other build (PC's, main's) leaves a record that
  // no longer fits it, which is then ignored
  std::vector<uint8_t> Encode(uint32_t stamp) const;
  // #6065: the same, at most maxSize bytes in all: whole entries by priority
  // (then in the order they were added), the rest left out and counted by kind
  // in pDropped (256 counts) when given. Nothing (no trailer either) when
  // there's no entry, or when not even the trailer fits
  std::vector<uint8_t> Encode(uint32_t stamp, size_t maxSize,
                              uint32_t *pDropped) const;
  // the record at the end of pFile (size bytes, the checksum's 4 last), if
  // there's one and it fits stamp; false (and no entries) otherwise
  bool Decode(const uint8_t *pFile, size_t size, uint32_t stamp);

  static uint32_t Crc32(const void *pData, size_t size);

private:
  std::vector<SaveExtensionEntry> entries;
};

// the tag at the record's end
#define SAVE_EXTENSION_TAG "PS2X"
// its trailer: the entries' size, the stamp, the tag
#define SAVE_EXTENSION_TRAILER_SIZE 12
