// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../Core/dma.h"
#include "../Maths/Maths.h"
#include "../Maths/Vector.h"

using TSpecialPlate = struct {
  int32 nCarIndex;
  char szNumPlate[9]; // the plate's text and its 0: VehicleModelInfo.h's
                      // CARPLATE_TEXT_LENGTH + 1 (#4452)
};

class CSpecialPlateHandler {
public:
  enum {
    MAX_SPECIAL_PLATES = 15,
  };
  TSpecialPlate m_aSpecialPlates[MAX_SPECIAL_PLATES];
  int32 m_nSpecialPlates;
  void Init();
  void Add(int32 nCarIndex, char *szNumPlate);
  int32 Find(int32 nIndex, char *str);
  // libGTASA's DWARF declares this (cargen.h:48); no libGTASA unit defines it
  bool IsFull();
  bool IsEmpty() { return m_nSpecialPlates == 0; }
  void Remove(int32 nIndex);
};

// CCarGenerator's coordinates are stored in eighths of a unit, its heading in
// 256ths of a turn. Real names unknown: Android has the literals
#define CARGEN_COORD_SCALE 8.0f // real name unknown
#define CARGEN_ROT_STEPS 256.0f // real name unknown
// GenerateCount for a generator that never runs out, and car_remap1/2 for none
// (the model's own colours). Real names unknown: Android has the literals
#define CARGEN_GENERATE_FOREVER 0xffff // real name unknown
#define CARGEN_NO_REMAP 0xff           // real name unknown
// DoInternalProcessing's limits: the parked cars there may be at night (22:00
// to 6:59) and by day, and the longest random car (bounding box, in units) a
// generator with no model of its own makes. Real names unknown: Android has the
// literals
#define CARGEN_NIGHT_START_HOUR 21 // real name unknown: after this hour
#define CARGEN_NIGHT_END_HOUR 7    // real name unknown: before this hour
#define CARGEN_MAX_PARKED_CARS_AT_NIGHT 10 // real name unknown
#define CARGEN_MAX_PARKED_CARS_BY_DAY 5    // real name unknown
#define CARGEN_MAX_RANDOM_CAR_LENGTH 8.0f  // real name unknown
// a z at or below this is none given: the generator finds the ground. Real name
// unknown: Android has the literal
#define CARGEN_NO_Z (-100.0f) // real name unknown
// NextGen's delays, in milliseconds: the next try after a blocked or new
// generator's, and the wait once the player has taken its car. Real names
// unknown: Android has the literals
#define CARGEN_RETRY_TIME 4               // real name unknown
#define CARGEN_PLAYER_TOOK_CAR_TIME 60000 // real name unknown
// CheckIfWithinRangeOfAnyPlayers: the height difference past which a generator
// is out of range, the range of a visible boat's and of any other's, and how
// far inside that range a low-priority one doesn't generate (all scaled by
// TheCamera.GenerationDistMultiplier but the first). Real names unknown:
// Android has the literals
#define CARGEN_MAX_HEIGHT_DIFF 50.0f     // real name unknown
#define CARGEN_BOAT_RANGE 240.0f         // real name unknown
#define CARGEN_RANGE 160.0f              // real name unknown
#define CARGEN_LOW_PRIORITY_MARGIN 20.0f // real name unknown
// new (#5824): the vehicle pool slots a parked car past PC's range leaves free
// (CheckIfWithinRangeOfAnyPlayers)
#define CARGEN_SPAWN_MIN_FREE_SLOTS 30
// DoInternalProcessing: a tractor or combine by day drives off along the
// nearest road node within this distance, at this cruise speed;
// CheckForBlockage looks at this many objects; CreateCarGenerator takes the
// vehicle models from MODEL_LANDSTAL to this one, past the last (the 630 of
// VehicleModelInfo.h's VEHICLE_REMAP_SEARCH_LAST_MODEL). Real names unknown:
// Android has the literals
#define CARGEN_FARM_VEHICLE_NODE_RANGE 20.0f // real name unknown
#define CARGEN_FARM_VEHICLE_CRUISE_SPEED 7   // real name unknown
#define CARGEN_MAX_BLOCKING_OBJECTS 8        // real name unknown
#define CARGEN_LAST_VEHICLE_MODEL 630        // real name unknown
// CheckForBlockage's room around each vehicle's collision box, in units: the
// fix of #5743's own
#define CARGEN_BLOCKING_BOX_MARGIN 0.25f

class CCarGenerator {
  friend class CTheCarGenerators;
  friend class CSaveLayoutCheck; // saved whole: its layout is PC's
                                 // (SaveLayout.cpp)

  Int16 VisibleModel;
  uint8 car_remap1;
  uint8 car_remap2;
  Int16 nX;
  Int16 nY;
  Int16 nZ;
  UInt8 rot;
  UInt8 ChanceOfCarAlarm;
  UInt8 ChanceOfCarLocked;
  UInt8 bWaitUntilFarFromPlayer : 1;
  UInt8 bHighPriority : 1;
  UInt8 bActive : 1;
  UInt8 bPlayerHasAlreadyOwnedCar : 1;
  UInt8 bIgnorePopulationLimit : 1;
  UInt16 MinDelay;
  UInt16 MaxDelay;
  UInt32 NextGen;
  Int16 LatestCarID;
  UInt16 GenerateCount;
  uint8 m_level;
  uint8 m_used;
  UInt32 CalcNextGen();
  Bool8 CheckForBlockage(int32 CarModel);
  Bool8 CheckIfWithinRangeOfAnyPlayers();

public:
  float GetRot() { return rot * ((2.0f * PI) / CARGEN_ROT_STEPS); }
  // PC's has no while (Radians < 0) loop: 6f2c30 is only the multiply
  // the ports (#4427, ubG): PC's low bits of __ftol2's 64-bit integer (dma.h's
  // ClFtol); a negative heading (down to -64) wraps into the byte, where arm64
  // makes it 0
  void SetRot(float Radians) {
    rot = (UInt8)ClFtol(Radians * (CARGEN_ROT_STEPS / (2.0f * PI)));
  }
  float GetX() { return (nX / CARGEN_COORD_SCALE); }
  float GetY() { return (nY / CARGEN_COORD_SCALE); }
  float GetZ() { return (nZ / CARGEN_COORD_SCALE); }
  void SetX(float Crs) { nX = (Int16)(Crs * CARGEN_COORD_SCALE); }
  void SetY(float Crs) { nY = (Int16)(Crs * CARGEN_COORD_SCALE); }
  void SetZ(float Crs) { nZ = (Int16)(Crs * CARGEN_COORD_SCALE); }
  void Setup(const float ix, const float iy, const float iz,
             const float new_rot, const int visible_model,
             const Int16 remap1_for_car, const Int16 remap2_for_car,
             const Bool8 high_priority, const UInt8 alarm_likelihood,
             const UInt8 locked_likelihood, const UInt16 imin_delay,
             const UInt16 imax_delay, const uint8 level,
             const Bool8 ignore_population_limit);
  void SwitchOff();
  void SwitchOn();
  void GenerateNumber(UInt16 number_of_cars_to_generate) {
    SwitchOn();
    GenerateCount = number_of_cars_to_generate;
  }
  // libGTASA's DWARF declares these (cargen.h:124, :125); no libGTASA unit
  // defines them
  void SetCarModelType(const int);
  Int16 GetCarModelType();
  void Process();
  void DoInternalProcessing();
  void SetPlayerHasAlreadyOwnedCar(bool bSet) {
    bPlayerHasAlreadyOwnedCar = bSet;
  }
  // libGTASA's DWARF declares this (cargen.h:133); no libGTASA unit defines it
  bool IsUsed(uint8);

private:
  // sa_modern's, not PC's (#5743, a fix, cargen.cpp)
  static bool CarGeneratorBoxesOverlap2D(const CColModel &NewColModel,
                                         const CVector &NewPos,
                                         float NewHeading, CEntity *pOther,
                                         const CColModel &OtherColModel,
                                         float Margin);
};

// CTheCarGenerators::CarGeneratorArray's size. Real name unknown: Android has
// the literal. #6065: PC's 500 are NUM_CAR_GENERATORS_SAVED, the generators
// PC's save form holds, taken first as PC took them (CreateCarGenerator); the
// rest only once those are all taken, by anything but the scripts (whose
// generators' indexes the scripts' globals hold, which PC reads within its
// 500), and saved in the record at the save's end (docs/saves.md)
#define NUM_CAR_GENERATORS 2048      // real name unknown
#define NUM_CAR_GENERATORS_SAVED 500 // real name unknown: PC's
// #6065: the m_level of a generator whose IPL slot is past a byte's
// (CTheCarGenerators::ms_anIplSlot has it). Not PC's: real name unknown
#define CARGEN_LEVEL_PAST_PC 255
// CTheCarGenerators::Process runs one in this many generators a frame. Real
// name unknown: Android has the literal
#define CARGEN_PROCESS_STEPS 4 // real name unknown

class CTheCarGenerators {
  friend class CCarGenerator;

  static CCarGenerator CarGeneratorArray[NUM_CAR_GENERATORS];
  static Int32 NumOfCarGenerators;
  // not PC's (#6065): each generator's IPL slot. A CCarGenerator's m_level
  // is a byte of PC's saved structure, so a generator of an IPL past PC's 256
  // slots (MAX_IPLDEFS) has CARGEN_LEVEL_PAST_PC there, and its slot here
  static int32 ms_anIplSlot[NUM_CAR_GENERATORS];

public:
  static UInt8 ProcessCounter;
  static UInt8 GenerateEvenIfPlayerIsCloseCounter;
  static CSpecialPlateHandler m_SpecialPlateHandler;
  static void Init();
  static CCarGenerator *GetCarGenerator(UInt16 Index) {
    return &CarGeneratorArray[Index];
  }
  static Int32
  CreateCarGenerator(const float x, const float y, const float z,
                     const float rot, const int VisMod, const Int16 car_rmap1,
                     const Int16 car_rmap2, const Bool8 high_priority,
                     const UInt8 chance_of_alarm, const UInt8 chance_of_locked,
                     const UInt16 imin_delay, const UInt16 imax_delay,
                     const int32 level, const Bool8 ignore_population_limit);
  // Whether a script's model can be a generator's: -1 (a random car) or a
  // vehicle's (#6181). CREATE_CAR_GENERATOR and its plate form make none for
  // any other
  static bool IsGeneratorModelValid(int32 model);
  static void RemoveCarGenerators(int32 level);
  static void Process();
  static bool Save();
  static bool Load();
  static void AddSpecialPlate(int32 carID, char *strPlate) {
    m_SpecialPlateHandler.Add(carID, strPlate);
  }
};
