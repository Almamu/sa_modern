// The streaming memory budget's sizes (#6066), not PC's: what sa.ini's [Game]
// StreamingMemory chooses, and with `auto` (the default) how big the budget
// starts, how far it may grow and when it gives memory back, from the
// machine's memory and the size of the images' files. CStreaming
// (streaming.cpp, "The streaming memory budget") keeps the counts and calls
// these; nothing here touches the game, so
// port/linux/tests/streaming_budget.cpp tests it alone. Sizes are bytes of IMG
// data, as ms_memoryUsed counts them (each file's sectors), unless they say
// otherwise.
#pragma once

#include <stdint.h>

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

// What the machine has, in bytes; 0 where it isn't known. The address space is
// the process's own, filled only on a 32-bit build
struct CSystemMemory {
  int64_t totalPhysical;
  int64_t availablePhysical;
  int64_t totalAddress;
  int64_t availableAddress;
};

// the platform's figures now: GlobalMemoryStatusEx on Windows, /proc on Linux,
// the Mach host's statistics on macOS. False if none could be read
bool StreamingBudgetQueryMemory(CSystemMemory *pMemory);

// sa.ini's StreamingMemory: 0 for `auto`, else the megabytes chosen, within
// the fixed range of this build (32-bit or not). `*pValid` false for a value
// it can't read, which is taken as `auto`
int32_t StreamingBudgetParseChoice(const char *pText, bool wide, bool *pValid);
// sa.ini's StreamingVehicleModels: 0 for `auto` (from the budget), else the
// count, 22 to 212. `*pValid` as above
int32_t StreamingBudgetParseVehicles(const char *pText, bool *pValid);

// the memory the OS and the other programs keep (Auto doesn't grow into it):
// 2 GB, or an eighth of the machine's memory if that's more
int64_t StreamingBudgetHeadroom(const CSystemMemory &memory);
// the most Auto may grow to now, with `used` loaded, for data files of `data`
// bytes in all (it never needs more than every file)
int64_t StreamingBudgetMost(const CSystemMemory &memory, int64_t used,
                            int64_t data, bool wide);
// Auto's first budget: an image set bigger than 1.0's starts bigger, as its
// files are (two fifths of it, at least STREAMING_BUDGET_AUTO_START)
int64_t StreamingBudgetStart(const CSystemMemory &memory, int64_t data,
                             bool wide);
// how much memory the machine is short of: more than a quarter of the headroom
// gone, or a 32-bit build's address space down to 512 MB. 0 when it isn't
int64_t StreamingBudgetShortfall(const CSystemMemory &memory, bool wide);
// Auto's budget after a second in which `thrash` loads were of files it let go
// less than STREAMING_BUDGET_THRASH_MS before and `overs` times nothing could
// be let go while over it: smaller when the machine is short, bigger by a
// quarter (at least 64 MB) when the streaming was starved and there's room
int64_t StreamingBudgetStep(int64_t budget, const CSystemMemory &memory,
                            int64_t used, int64_t data, bool wide,
                            uint32_t thrash, uint32_t overs);
#define STREAMING_BUDGET_THRASH_MS 5000
#define STREAMING_BUDGET_THRASH_STARVED 8
// the vehicle models kept loaded for a budget: one per 5 MB (102 at 512 MB,
// where it was 100), 22 (PC's) to 212 (every one)
int32_t StreamingBudgetVehicleModels(int64_t budget);
