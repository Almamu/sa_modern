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

static PsMemoryInfo Machine(Int64 total, Int64 available, Int64 address = 0) {
  PsMemoryInfo memory = {total, available, address ? 4 * GB : 0, address};
  return memory;
}

static void TestChoices() {
  bool8 valid;
  CHECK(CStreamingBudget::ParseChoice("auto", true, &valid) == 0 && valid);
  CHECK(CStreamingBudget::ParseChoice("AUTO", false, &valid) == 0 && valid);
  CHECK(CStreamingBudget::ParseChoice("2048", true, &valid) == 2048 && valid);
  // a 64-bit choice in a 32-bit build is the most it takes
  CHECK(CStreamingBudget::ParseChoice("2048", false, &valid) == 512 && valid);
  CHECK(CStreamingBudget::ParseChoice("49", true, &valid) == 0 && !valid);
  CHECK(CStreamingBudget::ParseChoice("5000", true, &valid) == 0 && !valid);
  CHECK(CStreamingBudget::ParseChoice("lots", true, &valid) == 0 && !valid);
  CHECK(CStreamingBudget::ParseChoice("", true, &valid) == 0 && !valid);
  CHECK(CStreamingBudget::ParseVehicles("auto", &valid) == 0 && valid);
  CHECK(CStreamingBudget::ParseVehicles("150", &valid) == 150 && valid);
  CHECK(CStreamingBudget::ParseVehicles("21", &valid) == 0 && !valid);
  CHECK(CStreamingBudget::GetVehicleModels(512 * MB) == 102);
  CHECK(CStreamingBudget::GetVehicleModels(50 * MB) == 22);
  CHECK(CStreamingBudget::GetVehicleModels(4 * GB) == 212);
}

static void TestAuto() {
  Int64 vanilla = 1100 * MB, pack = 6 * GB;
  PsMemoryInfo big = Machine(32 * GB, 24 * GB);
  PsMemoryInfo small = Machine(4 * GB, 2500 * MB);

  // 1.0's data starts where the old default was; a pack bigger
  CHECK(CStreamingBudget::GetStart(big, vanilla, true) == 512 * MB);
  CHECK(CStreamingBudget::GetStart(big, pack, true) == pack / 5 * 2);
  // never more than every file, nor past 4 GB
  CHECK(CStreamingBudget::GetMost(big, 0, vanilla, true) == vanilla + 64 * MB);
  CHECK(CStreamingBudget::GetMost(big, 0, 20 * GB, true) == 4 * GB);
  // a small machine: (2.5 GB - 2 GB headroom) / 2 is under the least
  CHECK(CStreamingBudget::GetHeadroom(small) == 2 * GB);
  CHECK(CStreamingBudget::GetHeadroom(big) == 4 * GB);
  CHECK(CStreamingBudget::GetStart(small, pack, true) ==
        STREAMING_BUDGET_AUTO_LEAST);

  // starved: grows by a quarter, at least 64 MB, up to the most
  Int64 budget = 1 * GB;
  CHECK(CStreamingBudget::Step(budget, big, budget, pack, true, 20, 0) ==
        budget + budget / 4);
  CHECK(CStreamingBudget::Step(budget, big, budget, pack, true, 0, 1) ==
        budget + budget / 4);
  CHECK(CStreamingBudget::Step(256 * MB, big, 256 * MB, pack, true, 9, 0) ==
        320 * MB);
  // not starved: stays
  CHECK(CStreamingBudget::Step(budget, big, budget, pack, true, 3, 0) ==
        budget);
  CHECK(CStreamingBudget::Step(4 * GB, big, 4 * GB, pack, true, 50, 3) ==
        4 * GB);
  // grown into the headroom it stops: 4500 MB free of a 4096 MB headroom
  // leaves 404 MB, half of it for the budget
  PsMemoryInfo tight = Machine(32 * GB, 4500 * MB);
  CHECK(CStreamingBudget::Step(budget, tight, budget, pack, true, 50, 0) ==
        budget + 202 * MB);
  // short: 2 GB free of a 4 GB headroom gives 2 GB back from what's used
  PsMemoryInfo pressed = Machine(32 * GB, 2 * GB);
  CHECK(CStreamingBudget::GetShortfall(pressed, true) == 2 * GB);
  CHECK(CStreamingBudget::Step(3 * GB, pressed, 3 * GB, pack, true, 50, 0) ==
        1 * GB);
  CHECK(CStreamingBudget::Step(1 * GB, pressed, 1 * GB, pack, true, 0, 0) ==
        STREAMING_BUDGET_AUTO_LEAST);
  // within the band between three quarters of the headroom and all of it:
  // neither
  PsMemoryInfo band = Machine(32 * GB, 3500 * MB);
  CHECK(CStreamingBudget::GetShortfall(band, true) == 0);
  CHECK(CStreamingBudget::Step(budget, band, budget, pack, true, 50, 0) ==
        budget);
}

static void TestAddressSpace() {
  Int64 pack = 6 * GB;
  // a 32-bit build with lots of memory: the address space decides. 1.5 GB
  // free leaves (1.5 GB - 768 MB) / 2 = 384 MB more
  PsMemoryInfo roomy = Machine(32 * GB, 24 * GB, 1536 * MB);
  CHECK(CStreamingBudget::GetMost(roomy, 512 * MB, pack, false) == 896 * MB);
  CHECK(CStreamingBudget::GetMost(Machine(32 * GB, 24 * GB, 3 * GB), 0, pack,
                                  false) == 1 * GB);
  CHECK(CStreamingBudget::GetStart(roomy, pack, false) == 384 * MB);
  // 400 MB of address space left: gives back what the reserve is short of
  PsMemoryInfo cramped = Machine(32 * GB, 24 * GB, 400 * MB);
  CHECK(CStreamingBudget::GetShortfall(cramped, false) == 368 * MB);
  CHECK(CStreamingBudget::Step(900 * MB, cramped, 900 * MB, pack, false, 0,
                               0) == 532 * MB);
  // the same figures mean nothing to a 64-bit build
  CHECK(CStreamingBudget::GetShortfall(cramped, true) == 0);
}

static void TestThisMachine() {
  PsMemoryInfo memory;
  CHECK(psGetMemoryInfo(&memory));
  CHECK(memory.totalPhysical > 0);
  CHECK(memory.availablePhysical > 0 &&
        memory.availablePhysical <= memory.totalPhysical);
  CHECK(memory.processResident > 0);
  if (sizeof(void *) == 4)
    CHECK(memory.availableAddress > 0);
  printf("this machine: %lld MB, %lld MB free, %lld MB of address space "
         "free, %lld MB resident\n",
         (long long)(memory.totalPhysical / MB),
         (long long)(memory.availablePhysical / MB),
         (long long)(memory.availableAddress / MB),
         (long long)(memory.processResident / MB));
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
