// The macOS port's psGetMemoryInfo (#6066, skeleton/platform.h): the machine's
// memory (hw.memsize) and what it can give without swapping (the Mach host's
// statistics), and the game's resident set (its task's basic info). The macOS
// builds are 64-bit, so no address space
#include "skeleton/platform.h"

#include <mach/mach.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/types.h>

RwBool psGetMemoryInfo(PsMemoryInfo *info) {
  uint64_t total = 0;
  size_t size = sizeof(total);
  vm_statistics64_data_t statistics;
  mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
  vm_size_t page = 0;

  memset(info, 0, sizeof(*info));
  if (sysctlbyname("hw.memsize", &total, &size, nullptr, 0) == 0)
    info->totalPhysical = (RwInt64)total;
  if (host_page_size(mach_host_self(), &page) == KERN_SUCCESS &&
      host_statistics64(mach_host_self(), HOST_VM_INFO64,
                        (host_info64_t)&statistics, &count) == KERN_SUCCESS)
    // the free pages, and the inactive, speculative and purgeable ones the
    // system drops first
    info->availablePhysical =
        (RwInt64)(statistics.free_count + statistics.inactive_count +
                  statistics.speculative_count + statistics.purgeable_count) *
        (RwInt64)page;
  mach_task_basic_info_data_t task;
  mach_msg_type_number_t taskCount = MACH_TASK_BASIC_INFO_COUNT;
  if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&task,
                &taskCount) == KERN_SUCCESS)
    info->processResident = (RwInt64)task.resident_size;
  return info->totalPhysical != 0 || info->availablePhysical != 0;
}
