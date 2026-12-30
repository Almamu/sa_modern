// The streaming memory budget's sizes (#6066): StreamingBudget.h
#include "StreamingBudget.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#elif defined(__APPLE__)
#include <mach/mach.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#else
#include <fcntl.h>
#include <sys/utsname.h>
#include <unistd.h>
#endif

#if defined(_WIN32)
bool StreamingBudgetQueryMemory(CSystemMemory *pMemory) {
  MEMORYSTATUSEX status;
  memset(pMemory, 0, sizeof(*pMemory));
  status.dwLength = sizeof(status);
  if (!GlobalMemoryStatusEx(&status))
    return false;
  pMemory->totalPhysical = (int64_t)status.ullTotalPhys;
  pMemory->availablePhysical = (int64_t)status.ullAvailPhys;
  if (sizeof(void *) == 4) {
    pMemory->totalAddress = (int64_t)status.ullTotalVirtual;
    pMemory->availableAddress = (int64_t)status.ullAvailVirtual;
  }
  return true;
}
#elif defined(__APPLE__)
bool StreamingBudgetQueryMemory(CSystemMemory *pMemory) {
  uint64_t total = 0;
  size_t size = sizeof(total);
  vm_statistics64_data_t statistics;
  mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
  vm_size_t page = 0;

  memset(pMemory, 0, sizeof(*pMemory));
  if (sysctlbyname("hw.memsize", &total, &size, nullptr, 0) == 0)
    pMemory->totalPhysical = (int64_t)total;
  if (host_page_size(mach_host_self(), &page) == KERN_SUCCESS &&
      host_statistics64(mach_host_self(), HOST_VM_INFO64,
                        (host_info64_t)&statistics, &count) == KERN_SUCCESS)
    // what the system gives back without swapping: the free pages, and the
    // inactive, speculative and purgeable ones it drops first
    pMemory->availablePhysical =
        (int64_t)(statistics.free_count + statistics.inactive_count +
                  statistics.speculative_count + statistics.purgeable_count) *
        (int64_t)page;
  return pMemory->totalPhysical != 0 || pMemory->availablePhysical != 0;
}
#else
// a line of /proc/meminfo, in bytes; 0 without it
static int64_t MemInfoValue(const char *pText, const char *pName) {
  const char *pLine = strstr(pText, pName);
  if (pLine == nullptr)
    return 0;
  return strtoll(pLine + strlen(pName), nullptr, 10) * 1024;
}

// a /proc file's start, read with the system's own calls (the ports' fopen
// looks the game's files up whatever their case)
static bool ReadProcFile(const char *pPath, char *pText, size_t size) {
  int file = open(pPath, O_RDONLY);
  if (file < 0)
    return false;
  ssize_t length = read(file, pText, size - 1);
  close(file);
  if (length <= 0)
    return false;
  pText[length] = '\0';
  return true;
}

bool StreamingBudgetQueryMemory(CSystemMemory *pMemory) {
  char text[4096];
  memset(pMemory, 0, sizeof(*pMemory));

  if (ReadProcFile("/proc/meminfo", text, sizeof(text))) {
    pMemory->totalPhysical = MemInfoValue(text, "MemTotal:");
    pMemory->availablePhysical = MemInfoValue(text, "MemAvailable:");
  }

  if (sizeof(void *) == 4) {
    // an i386 process has 4 GB under a 64-bit kernel, 3 GB under a 32-bit
    // one; what it has mapped is statm's first figure, in pages
    struct utsname name;
    bool wideKernel =
        uname(&name) == 0 && (strcmp(name.machine, "x86_64") == 0 ||
                              strcmp(name.machine, "aarch64") == 0);
    pMemory->totalAddress =
        (wideKernel ? 4096ll : 3072ll) * STREAMING_BUDGET_MB;
    if (ReadProcFile("/proc/self/statm", text, sizeof(text))) {
      int64_t mapped =
          (int64_t)strtoll(text, nullptr, 10) * sysconf(_SC_PAGESIZE);
      pMemory->availableAddress =
          pMemory->totalAddress > mapped ? pMemory->totalAddress - mapped : 1;
    }
  }
  return pMemory->totalPhysical != 0 || pMemory->availablePhysical != 0;
}
#endif

// a number of the text and nothing else after it (spaces aside); false for
// anything else
static bool ParseNumber(const char *pText, long *pValue) {
  char *pEnd;
  if (pText == nullptr || *pText == '\0')
    return false;
  *pValue = strtol(pText, &pEnd, 10);
  while (*pEnd == ' ' || *pEnd == '\t')
    pEnd++;
  return pEnd != pText && *pEnd == '\0';
}

static bool IsAuto(const char *pText) {
  return pText && (pText[0] == 'a' || pText[0] == 'A') &&
         (pText[1] == 'u' || pText[1] == 'U') &&
         (pText[2] == 't' || pText[2] == 'T') &&
         (pText[3] == 'o' || pText[3] == 'O') && pText[4] == '\0';
}

int32_t StreamingBudgetParseChoice(const char *pText, bool wide, bool *pValid) {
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
  return (int32_t)(value > most ? most : value);
}

int32_t StreamingBudgetParseVehicles(const char *pText, bool *pValid) {
  long value;
  *pValid = true;
  if (IsAuto(pText))
    return 0;
  if (!ParseNumber(pText, &value) || value < 22 || value > 212) {
    *pValid = false;
    return 0;
  }
  return (int32_t)value;
}

int64_t StreamingBudgetHeadroom(const CSystemMemory &memory) {
  int64_t headroom = 2048 * STREAMING_BUDGET_MB;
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

int64_t StreamingBudgetMost(const CSystemMemory &memory, int64_t used,
                            int64_t data, bool wide) {
  int64_t most =
      wide ? STREAMING_BUDGET_AUTO_MOST_64 : STREAMING_BUDGET_AUTO_MOST_32;
  // every file loaded at once, and a little over for the stand-ins and the
  // sectors' rounding
  if (data > 0 && data + 64 * STREAMING_BUDGET_MB < most)
    most = data + 64 * STREAMING_BUDGET_MB;
  if (memory.availablePhysical > 0) {
    int64_t room = memory.availablePhysical - StreamingBudgetHeadroom(memory);
    int64_t fits = used + (room > 0 ? room : 0) / STREAMING_BUDGET_COST;
    if (fits < most)
      most = fits;
  }
  if (!wide && memory.availableAddress > 0) {
    int64_t room = memory.availableAddress - STREAMING_BUDGET_ADDRESS_RESERVE;
    int64_t fits = used + (room > 0 ? room : 0) / STREAMING_BUDGET_COST;
    if (fits < most)
      most = fits;
  }
  return most > STREAMING_BUDGET_AUTO_LEAST ? most
                                            : STREAMING_BUDGET_AUTO_LEAST;
}

int64_t StreamingBudgetStart(const CSystemMemory &memory, int64_t data,
                             bool wide) {
  int64_t start = data / 5 * 2;
  int64_t most = StreamingBudgetMost(memory, 0, data, wide);
  if (start < STREAMING_BUDGET_AUTO_START)
    start = STREAMING_BUDGET_AUTO_START;
  return start < most ? start : most;
}

int64_t StreamingBudgetShortfall(const CSystemMemory &memory, bool wide) {
  int64_t shortfall = 0;
  if (memory.availablePhysical > 0) {
    int64_t headroom = StreamingBudgetHeadroom(memory);
    if (memory.availablePhysical < headroom / 4 * 3)
      shortfall = headroom - memory.availablePhysical;
  }
  if (!wide && memory.availableAddress > 0 &&
      memory.availableAddress < STREAMING_BUDGET_ADDRESS_SHORT) {
    int64_t address =
        STREAMING_BUDGET_ADDRESS_RESERVE - memory.availableAddress;
    if (address > shortfall)
      shortfall = address;
  }
  return shortfall;
}

int64_t StreamingBudgetStep(int64_t budget, const CSystemMemory &memory,
                            int64_t used, int64_t data, bool wide,
                            uint32_t thrash, uint32_t overs) {
  int64_t shortfall = StreamingBudgetShortfall(memory, wide);
  if (shortfall > 0) {
    // each byte let go gives back at least one (STREAMING_BUDGET_COST)
    int64_t smaller = used - shortfall;
    if (smaller > budget)
      smaller = budget;
    return smaller > STREAMING_BUDGET_AUTO_LEAST ? smaller
                                                 : STREAMING_BUDGET_AUTO_LEAST;
  }
  if (thrash >= STREAMING_BUDGET_THRASH_STARVED || overs > 0) {
    int64_t most = StreamingBudgetMost(memory, used, data, wide);
    int64_t step = budget / 4;
    if (step < 64 * STREAMING_BUDGET_MB)
      step = 64 * STREAMING_BUDGET_MB;
    if (budget < most)
      return budget + step < most ? budget + step : most;
  }
  return budget;
}

int32_t StreamingBudgetVehicleModels(int64_t budget) {
  int64_t models = budget / (5 * STREAMING_BUDGET_MB);
  if (models < 22)
    models = 22;
  if (models > 212)
    models = 212;
  return (int32_t)models;
}
