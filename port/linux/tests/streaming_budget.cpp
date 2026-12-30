// The streaming memory budget's sizes (#6066;
// src/Game/Renderer/StreamingBudget.cpp as it is): sa.ini's choices read,
// Auto's first budget, how far it grows and when it gives memory back, on
// made-up machines; and this machine's figures read at all.
#include "../../../src/Game/Renderer/StreamingBudget.h"

#include <stdio.h>

static int failures;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition);  \
      failures++;                                                              \
    }                                                                          \
  } while (0)

#define MB STREAMING_BUDGET_MB
#define GB (1024 * MB)

static CSystemMemory Machine(int64_t total, int64_t available,
                             int64_t address = 0) {
  CSystemMemory memory = {total, available, address ? 4 * GB : 0, address};
  return memory;
}

static void TestChoices() {
  bool valid;
  CHECK(StreamingBudgetParseChoice("auto", true, &valid) == 0 && valid);
  CHECK(StreamingBudgetParseChoice("AUTO", false, &valid) == 0 && valid);
  CHECK(StreamingBudgetParseChoice("2048", true, &valid) == 2048 && valid);
  // a 64-bit choice in a 32-bit build is the most it takes
  CHECK(StreamingBudgetParseChoice("2048", false, &valid) == 512 && valid);
  CHECK(StreamingBudgetParseChoice("49", true, &valid) == 0 && !valid);
  CHECK(StreamingBudgetParseChoice("5000", true, &valid) == 0 && !valid);
  CHECK(StreamingBudgetParseChoice("lots", true, &valid) == 0 && !valid);
  CHECK(StreamingBudgetParseChoice("", true, &valid) == 0 && !valid);
  CHECK(StreamingBudgetParseVehicles("auto", &valid) == 0 && valid);
  CHECK(StreamingBudgetParseVehicles("150", &valid) == 150 && valid);
  CHECK(StreamingBudgetParseVehicles("21", &valid) == 0 && !valid);
  CHECK(StreamingBudgetVehicleModels(512 * MB) == 102);
  CHECK(StreamingBudgetVehicleModels(50 * MB) == 22);
  CHECK(StreamingBudgetVehicleModels(4 * GB) == 212);
}

static void TestAuto() {
  int64_t vanilla = 1100 * MB, pack = 6 * GB;
  CSystemMemory big = Machine(32 * GB, 24 * GB);
  CSystemMemory small = Machine(4 * GB, 2500 * MB);

  // 1.0's data starts where the old default was; a pack bigger
  CHECK(StreamingBudgetStart(big, vanilla, true) == 512 * MB);
  CHECK(StreamingBudgetStart(big, pack, true) == pack / 5 * 2);
  // never more than every file, nor past 4 GB
  CHECK(StreamingBudgetMost(big, 0, vanilla, true) == vanilla + 64 * MB);
  CHECK(StreamingBudgetMost(big, 0, 20 * GB, true) == 4 * GB);
  // a small machine: (2.5 GB - 2 GB headroom) / 2 is under the least
  CHECK(StreamingBudgetHeadroom(small) == 2 * GB);
  CHECK(StreamingBudgetHeadroom(big) == 4 * GB);
  CHECK(StreamingBudgetStart(small, pack, true) == STREAMING_BUDGET_AUTO_LEAST);

  // starved: grows by a quarter, at least 64 MB, up to the most
  int64_t budget = 1 * GB;
  CHECK(StreamingBudgetStep(budget, big, budget, pack, true, 20, 0) ==
        budget + budget / 4);
  CHECK(StreamingBudgetStep(budget, big, budget, pack, true, 0, 1) ==
        budget + budget / 4);
  CHECK(StreamingBudgetStep(256 * MB, big, 256 * MB, pack, true, 9, 0) ==
        320 * MB);
  // not starved: stays
  CHECK(StreamingBudgetStep(budget, big, budget, pack, true, 3, 0) == budget);
  CHECK(StreamingBudgetStep(4 * GB, big, 4 * GB, pack, true, 50, 3) == 4 * GB);
  // grown into the headroom it stops: 4500 MB free of a 4096 MB headroom
  // leaves 404 MB, half of it for the budget
  CSystemMemory tight = Machine(32 * GB, 4500 * MB);
  CHECK(StreamingBudgetStep(budget, tight, budget, pack, true, 50, 0) ==
        budget + 202 * MB);
  // short: 2 GB free of a 4 GB headroom gives 2 GB back from what's used
  CSystemMemory pressed = Machine(32 * GB, 2 * GB);
  CHECK(StreamingBudgetShortfall(pressed, true) == 2 * GB);
  CHECK(StreamingBudgetStep(3 * GB, pressed, 3 * GB, pack, true, 50, 0) ==
        1 * GB);
  CHECK(StreamingBudgetStep(1 * GB, pressed, 1 * GB, pack, true, 0, 0) ==
        STREAMING_BUDGET_AUTO_LEAST);
  // within the band between three quarters of the headroom and all of it:
  // neither
  CSystemMemory band = Machine(32 * GB, 3500 * MB);
  CHECK(StreamingBudgetShortfall(band, true) == 0);
  CHECK(StreamingBudgetStep(budget, band, budget, pack, true, 50, 0) == budget);
}

static void TestAddressSpace() {
  int64_t pack = 6 * GB;
  // a 32-bit build with lots of memory: the address space decides. 1.5 GB
  // free leaves (1.5 GB - 768 MB) / 2 = 384 MB more
  CSystemMemory roomy = Machine(32 * GB, 24 * GB, 1536 * MB);
  CHECK(StreamingBudgetMost(roomy, 512 * MB, pack, false) == 896 * MB);
  CHECK(StreamingBudgetMost(Machine(32 * GB, 24 * GB, 3 * GB), 0, pack,
                            false) == 1 * GB);
  CHECK(StreamingBudgetStart(roomy, pack, false) == 384 * MB);
  // 400 MB of address space left: gives back what the reserve is short of
  CSystemMemory cramped = Machine(32 * GB, 24 * GB, 400 * MB);
  CHECK(StreamingBudgetShortfall(cramped, false) == 368 * MB);
  CHECK(StreamingBudgetStep(900 * MB, cramped, 900 * MB, pack, false, 0, 0) ==
        532 * MB);
  // the same figures mean nothing to a 64-bit build
  CHECK(StreamingBudgetShortfall(cramped, true) == 0);
}

static void TestThisMachine() {
  CSystemMemory memory;
  CHECK(StreamingBudgetQueryMemory(&memory));
  CHECK(memory.totalPhysical > 0);
  CHECK(memory.availablePhysical > 0 &&
        memory.availablePhysical <= memory.totalPhysical);
  if (sizeof(void *) == 4)
    CHECK(memory.availableAddress > 0);
  printf("this machine: %lld MB, %lld MB free, %lld MB of address space "
         "free\n",
         (long long)(memory.totalPhysical / MB),
         (long long)(memory.availablePhysical / MB),
         (long long)(memory.availableAddress / MB));
}

int main() {
  TestChoices();
  TestAuto();
  TestAddressSpace();
  TestThisMachine();
  if (failures)
    fprintf(stderr, "%d failed\n", failures);
  return failures != 0;
}
