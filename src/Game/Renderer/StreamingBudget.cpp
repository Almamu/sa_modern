// The streaming memory budget (#6066): StreamingBudget.h
#include "StreamingBudget.h"

#include <stdlib.h>

int32 CStreamingBudget::ms_nMemoryChoice;
bool CStreamingBudget::ms_bMemoryChoiceRead;
int32 CStreamingBudget::ms_nVehicleChoice;
Int64 CStreamingBudget::ms_nTarget;
bool CStreamingBudget::ms_bLettingGo;
uint32 CStreamingBudget::ms_nLetGo;
uint32 CStreamingBudget::ms_nThrash;
uint32 CStreamingBudget::ms_nOvers;
uint64 CStreamingBudget::ms_nLetGoTotal;
uint64 CStreamingBudget::ms_nThrashTotal;
bool CStreamingBudget::ms_bTrace;

void CStreamingBudget::NoteLetGo() {
  ms_nLetGo++;
  ms_nLetGoTotal++;
}

void CStreamingBudget::NoteAskedAgain(int32 sinceLetGo) {
  if (sinceLetGo >= 0 && sinceLetGo < STREAMING_BUDGET_THRASH_MS) {
    ms_nThrash++;
    ms_nThrashTotal++;
  }
}

void CStreamingBudget::StartSecond() { ms_nLetGo = ms_nThrash = ms_nOvers = 0; }

// a number of the text and nothing else after it (spaces aside); false for
// anything else
bool CStreamingBudget::ParseNumber(const char *pText, long *pValue) {
  char *pEnd;
  if (pText == nullptr || *pText == '\0')
    return false;
  *pValue = strtol(pText, &pEnd, 10);
  while (*pEnd == ' ' || *pEnd == '\t')
    pEnd++;
  return pEnd != pText && *pEnd == '\0';
}

bool CStreamingBudget::IsAuto(const char *pText) {
  return pText && (pText[0] == 'a' || pText[0] == 'A') &&
         (pText[1] == 'u' || pText[1] == 'U') &&
         (pText[2] == 't' || pText[2] == 'T') &&
         (pText[3] == 'o' || pText[3] == 'O') && pText[4] == '\0';
}

int32 CStreamingBudget::ParseChoice(const char *pText, bool wide,
                                    bool *pValid) {
  long value;
  long most =
      wide ? STREAMING_BUDGET_FIXED_MOST_64 : STREAMING_BUDGET_FIXED_MOST_32;
  *pValid = true;
  if (IsAuto(pText))
    return 0;
  if (!ParseNumber(pText, &value) || value < STREAMING_BUDGET_FIXED_LEAST ||
      value > STREAMING_BUDGET_FIXED_MOST_64) {
    *pValid = false;
    return 0;
  }
  // a 64-bit build's choice in a 32-bit build's sa.ini (the same file, or a
  // copy) is the most this one takes, not a mistake
  return (int32)(value > most ? most : value);
}

int32 CStreamingBudget::ParseVehicles(const char *pText, bool *pValid) {
  long value;
  *pValid = true;
  if (IsAuto(pText))
    return 0;
  if (!ParseNumber(pText, &value) || value < 22 || value > 212) {
    *pValid = false;
    return 0;
  }
  return (int32)value;
}

Int64 CStreamingBudget::GetHeadroom(const PsMemoryInfo &memory) {
  Int64 headroom = 2048 * STREAMING_BUDGET_MB;
  if (memory.totalPhysical / 8 > headroom)
    headroom = memory.totalPhysical / 8;
  return headroom;
}

// Each byte of IMG data the budget lets in costs about one to two in memory:
// RSS and VRAM together were 1.3 times the budget used on the x86-64 port
// (smem1's measurements on #5708), and Direct3D 9's managed pool keeps a
// second copy of each texture. So the room left is shared out at half
#define STREAMING_BUDGET_COST 2
// the address space a 32-bit build keeps free for everything else (the
// renderer's buffers, the audio, the game's own pools): Auto grows only while
// more than this is free, and gives memory back below
// STREAMING_BUDGET_ADDRESS_SHORT
#define STREAMING_BUDGET_ADDRESS_RESERVE (768 * STREAMING_BUDGET_MB)
#define STREAMING_BUDGET_ADDRESS_SHORT (512 * STREAMING_BUDGET_MB)

Int64 CStreamingBudget::GetMost(const PsMemoryInfo &memory, Int64 used,
                                Int64 data, bool wide) {
  Int64 most =
      wide ? STREAMING_BUDGET_AUTO_MOST_64 : STREAMING_BUDGET_AUTO_MOST_32;
  // every file loaded at once, and a little over for the stand-ins and the
  // sectors' rounding
  if (data > 0 && data + 64 * STREAMING_BUDGET_MB < most)
    most = data + 64 * STREAMING_BUDGET_MB;
  if (memory.availablePhysical > 0) {
    Int64 room = memory.availablePhysical - GetHeadroom(memory);
    Int64 fits = used + (room > 0 ? room : 0) / STREAMING_BUDGET_COST;
    if (fits < most)
      most = fits;
  }
  if (!wide && memory.availableAddress > 0) {
    Int64 room = memory.availableAddress - STREAMING_BUDGET_ADDRESS_RESERVE;
    Int64 fits = used + (room > 0 ? room : 0) / STREAMING_BUDGET_COST;
    if (fits < most)
      most = fits;
  }
  return most > STREAMING_BUDGET_AUTO_LEAST ? most
                                            : STREAMING_BUDGET_AUTO_LEAST;
}

Int64 CStreamingBudget::GetStart(const PsMemoryInfo &memory, Int64 data,
                                 bool wide) {
  Int64 start = data / 5 * 2;
  Int64 most = GetMost(memory, 0, data, wide);
  if (start < STREAMING_BUDGET_AUTO_START)
    start = STREAMING_BUDGET_AUTO_START;
  return start < most ? start : most;
}

Int64 CStreamingBudget::GetShortfall(const PsMemoryInfo &memory, bool wide) {
  Int64 shortfall = 0;
  if (memory.availablePhysical > 0) {
    Int64 headroom = GetHeadroom(memory);
    if (memory.availablePhysical < headroom / 4 * 3)
      shortfall = headroom - memory.availablePhysical;
  }
  if (!wide && memory.availableAddress > 0 &&
      memory.availableAddress < STREAMING_BUDGET_ADDRESS_SHORT) {
    Int64 address = STREAMING_BUDGET_ADDRESS_RESERVE - memory.availableAddress;
    if (address > shortfall)
      shortfall = address;
  }
  return shortfall;
}

Int64 CStreamingBudget::Step(Int64 budget, const PsMemoryInfo &memory,
                             Int64 used, Int64 data, bool wide, uint32 thrash,
                             uint32 overs) {
  Int64 shortfall = GetShortfall(memory, wide);
  if (shortfall > 0) {
    // each byte let go gives back at least one (STREAMING_BUDGET_COST)
    Int64 smaller = used - shortfall;
    if (smaller > budget)
      smaller = budget;
    return smaller > STREAMING_BUDGET_AUTO_LEAST ? smaller
                                                 : STREAMING_BUDGET_AUTO_LEAST;
  }
  if (thrash >= STREAMING_BUDGET_THRASH_STARVED || overs > 0) {
    Int64 most = GetMost(memory, used, data, wide);
    Int64 step = budget / 4;
    if (step < 64 * STREAMING_BUDGET_MB)
      step = 64 * STREAMING_BUDGET_MB;
    if (budget < most)
      return budget + step < most ? budget + step : most;
  }
  return budget;
}

int32 CStreamingBudget::GetVehicleModels(Int64 budget) {
  Int64 models = budget / (5 * STREAMING_BUDGET_MB);
  if (models < 22)
    models = 22;
  if (models > 212)
    models = 212;
  return (int32)models;
}
