// The streaming memory budget (#6066), not PC's: what sa.ini's [Game]
// StreamingMemory chooses, and with `auto` (the default) how big the budget
// starts, how far it may grow and when it gives memory back, from the
// machine's memory (the platform layer's psGetMemoryInfo) and the size of the
// images' files. CStreamingBudget keeps the budget's state and works out its
// sizes; CStreaming (streaming.cpp, "The streaming memory budget") applies
// them: it keeps ms_memoryUsed and ms_memoryAvailable, lets models go and
// reads sa.ini. Nothing here touches the game, so
// port/linux/tests/streaming_budget.cpp tests it alone. Sizes are bytes of IMG
// data, as ms_memoryUsed counts them (each file's sectors), unless they say
// otherwise. Real names unknown: none of this is PC's
#pragma once

#include "../Core/dma.h"
#include "../skeleton/platform.h" // PsMemoryInfo

#define STREAMING_BUDGET_MB (1024ll * 1024)
// the least Auto goes down to under pressure, and where it starts with 1.0's
// data (PC's 50 MB filled in 20 s; 1.0's longest paths use 183 to 312 MB:
// smem1's measurements on #5708)
#define STREAMING_BUDGET_AUTO_LEAST (256 * STREAMING_BUDGET_MB)
#define STREAMING_BUDGET_AUTO_START (512 * STREAMING_BUDGET_MB)
// the most Auto grows to: 4 GB on the 64-bit builds; 1 GB on the 32-bit ones,
// and there only while their address space has room (below)
#define STREAMING_BUDGET_AUTO_MOST_64 (4096 * STREAMING_BUDGET_MB)
#define STREAMING_BUDGET_AUTO_MOST_32 (1024 * STREAMING_BUDGET_MB)
// a fixed choice: PC's 50 MB to 4 GB (64-bit) or 512 MB (32-bit: the most the
// old StreamingMemoryMB took there)
#define STREAMING_BUDGET_FIXED_LEAST 50
#define STREAMING_BUDGET_FIXED_MOST_64 4096
#define STREAMING_BUDGET_FIXED_MOST_32 512

#define STREAMING_BUDGET_THRASH_MS 5000
#define STREAMING_BUDGET_THRASH_STARVED 8

class CStreamingBudget {
public:
  // sa.ini's StreamingMemory: 0 for `auto`, else the megabytes chosen; and
  // whether it was read yet (Init2 reads it, or the menu's row before the
  // first load)
  static int32 ms_nMemoryChoice;
  static bool ms_bMemoryChoiceRead;
  // sa.ini's StreamingVehicleModels: 0 for `auto` (from the budget), else the
  // count chosen
  static int32 ms_nVehicleChoice;
  // what the budget is going to: CStreaming::ms_memoryAvailable is it, or above
  // it while it steps down
  static Int64 ms_nTarget;
  // while CStreaming::MakeSpaceFor or UpdateMemoryBudget lets files go to keep
  // within the budget: RemoveModel notes when (CStreamingInfo's letGoAt) and
  // counts them
  static bool ms_bLettingGo;
  // this second's files let go for the budget, files asked for again within
  // STREAMING_BUDGET_THRASH_MS of that, and MakeSpaceFor's calls that found
  // nothing to let go; and the first two since the start (CStreaming::GetStats)
  static uint32 ms_nLetGo, ms_nThrash, ms_nOvers;
  static uint64 ms_nLetGoTotal, ms_nThrashTotal;
  // $GTASA_STREAMING_TRACE: a line a second of the budget and those counts
  static bool ms_bTrace;

  // a 64-bit build (the 32-bit builds' fixed choices and Auto are smaller)
  static bool IsWide() { return sizeof(void *) == 8; }
  // a file let go (RemoveModel, while ms_bLettingGo), and one asked for again
  // that was, `sinceLetGo` ms before (RequestModel)
  static void NoteLetGo();
  static void NoteAskedAgain(int32 sinceLetGo);
  // the second's counts done with (UpdateMemoryBudget)
  static void StartSecond();

  // sa.ini's StreamingMemory: 0 for `auto`, else the megabytes chosen, within
  // the fixed range of this build (32-bit or not). `*pValid` false for a value
  // it can't read, which is taken as `auto`
  static int32 ParseChoice(const char *pText, bool wide, bool *pValid);
  // sa.ini's StreamingVehicleModels: 0 for `auto` (from the budget), else the
  // count, 22 to 212. `*pValid` as above
  static int32 ParseVehicles(const char *pText, bool *pValid);
  // the memory the OS and the other programs keep (Auto doesn't grow into it):
  // 2 GB, or an eighth of the machine's memory if that's more
  static Int64 GetHeadroom(const PsMemoryInfo &memory);
  // the most Auto may grow to now, with `used` loaded, for data files of
  // `data` bytes in all (it never needs more than every file)
  static Int64 GetMost(const PsMemoryInfo &memory, Int64 used, Int64 data,
                       bool wide);
  // Auto's first budget: an image set bigger than 1.0's starts bigger, as its
  // files are (two fifths of it, at least STREAMING_BUDGET_AUTO_START)
  static Int64 GetStart(const PsMemoryInfo &memory, Int64 data, bool wide);
  // how much memory the machine is short of: more than a quarter of the
  // headroom gone, or a 32-bit build's address space down to 512 MB. 0 when it
  // isn't
  static Int64 GetShortfall(const PsMemoryInfo &memory, bool wide);
  // Auto's budget after a second in which `thrash` loads were of files it let
  // go less than STREAMING_BUDGET_THRASH_MS before and `overs` times nothing
  // could be let go while over it: smaller when the machine is short, bigger
  // by a quarter (at least 64 MB) when the streaming was starved and there's
  // room
  static Int64 Step(Int64 budget, const PsMemoryInfo &memory, Int64 used,
                    Int64 data, bool wide, uint32 thrash, uint32 overs);
  // the vehicle models kept loaded for a budget: one per 5 MB (102 at 512 MB,
  // where it was 100), 22 (PC's) to 212 (every one)
  static int32 GetVehicleModels(Int64 budget);

private:
  // StreamingBudget.cpp's: a number, or "auto", in sa.ini's text
  static bool ParseNumber(const char *pText, long *pValue);
  static bool IsAuto(const char *pText);
};
