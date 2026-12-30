// The Linux port's psGetMemoryInfo (#6066, skeleton/platform.h): the machine's
// memory from /proc/meminfo, and the game's resident set and the i386 build's
// address space from /proc/self/statm. Read with the system's own calls: the
// port's fopen looks the game's files up whatever their case
#include "skeleton/platform.h"

#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/utsname.h>
#include <unistd.h>

// a /proc file's start; false if it can't be read
static bool ReadProcFile(const char *path, char *text, size_t size) {
  int file = open(path, O_RDONLY);
  if (file < 0)
    return false;
  ssize_t length = read(file, text, size - 1);
  close(file);
  if (length <= 0)
    return false;
  text[length] = '\0';
  return true;
}

// a line of /proc/meminfo, in bytes; 0 without it
static RwInt64 MemInfoValue(const char *text, const char *name) {
  const char *line = strstr(text, name);
  if (line == nullptr)
    return 0;
  return strtoll(line + strlen(name), nullptr, 10) * 1024;
}

RwBool psGetMemoryInfo(PsMemoryInfo *info) {
  char text[4096];
  memset(info, 0, sizeof(*info));

  if (ReadProcFile("/proc/meminfo", text, sizeof(text))) {
    info->totalPhysical = MemInfoValue(text, "MemTotal:");
    info->availablePhysical = MemInfoValue(text, "MemAvailable:");
  }

  // statm's figures, in pages: what the process has mapped, then resident
  long long mappedPages = -1, residentPages = -1;
  if (ReadProcFile("/proc/self/statm", text, sizeof(text))) {
    char *end;
    mappedPages = strtoll(text, &end, 10);
    residentPages = strtoll(end, nullptr, 10);
    info->processResident = (RwInt64)residentPages * sysconf(_SC_PAGESIZE);
  }

  if (sizeof(void *) == 4) {
    // an i386 process has 4 GB under a 64-bit kernel, 3 GB under a 32-bit one
    struct utsname name;
    bool wideKernel =
        uname(&name) == 0 && (strcmp(name.machine, "x86_64") == 0 ||
                              strcmp(name.machine, "aarch64") == 0);
    info->totalAddress = (wideKernel ? 4096ll : 3072ll) * 1024 * 1024;
    if (mappedPages >= 0) {
      RwInt64 mapped = (RwInt64)mappedPages * sysconf(_SC_PAGESIZE);
      info->availableAddress =
          info->totalAddress > mapped ? info->totalAddress - mapped : 1;
    }
  }
  return info->totalPhysical != 0 || info->availablePhysical != 0;
}
