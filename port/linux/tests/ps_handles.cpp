// The ports' ps... files and threads (platform/ps_files.cpp, ps_threads.cpp;
// skeleton/platform.h, #6143), as win32_handles.cpp tested their Win32 forms
// before them. A file call given a file that isn't open (nullptr, a failed
// open's, a closed one) fails as Windows' did (#4758: it used to crash;
// CAETrackLoader::ReadTrackHeader reads from a stream whose open failed). The
// game's paths are found without case and with Windows' separators, and a
// folder's search is in name order. The threads' handles, waits and
// cooperative suspension (CheckThreads). Run by ctest.
#include "Game/skeleton/platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// chdir and mkdir are the compat header's (ps_files.cpp's), which resolve the
// game's paths as fopen's are

static int failures;

// the hang watchdog's notes (platform/hang_watchdog.cpp, not linked here)
void PortWaitNote(const char *, const void *) {}

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);          \
      failures++;                                                              \
    }                                                                          \
  } while (0)

static void CheckBadFile(PsFile *file) {
  char buffer[16];
  CHECK(psFileRead(file, buffer, sizeof(buffer)) == 0);
  CHECK(psFileSeek(file, 0, PS_FILE_CURRENT) == PS_FILE_INVALID);
  CHECK(psFileGetSize(file) == PS_FILE_INVALID);
  psFileClose(file); // let be
}

// The values the test's threads share are read and written atomically. Two
// ShortThreads run at once (CheckThreads' `early` and `late`), and their count
// was a plain `+= 1`, one unlocked `incl` on i386, which lost one of the two
// when both came at the same moment: the check that both ran failed now and
// then (#4427, flkA)
static int Load(volatile int *value) {
  return __atomic_load_n(value, __ATOMIC_SEQ_CST);
}

static RwUInt32 ShortThread(void *parameter) {
  psSleep(1);
  __atomic_fetch_add(static_cast<volatile int *>(parameter), 1,
                     __ATOMIC_SEQ_CST);
  return 0;
}

// runs until *parameter is set
static RwUInt32 WaitingThread(void *parameter) {
  while (!Load(static_cast<volatile int *>(parameter)))
    psSleep(1);
  return 0;
}

// counts its turns in counter[0] until counter[1] is set, sleeping each turn
// (AEStreamThread.cpp's MainLoop)
static RwUInt32 CountingThread(void *parameter) {
  volatile int *counter = static_cast<volatile int *>(parameter);
  while (!Load(&counter[1])) {
    __atomic_fetch_add(&counter[0], 1, __ATOMIC_SEQ_CST);
    psSleep(1);
  }
  return 0;
}

// the process's mapped size in KB (/proc/self/status VmSize)
static long MappedKb() {
  long kb = -1;
  char line[128];
  FILE *status = fopen("/proc/self/status", "r");
  while (status && fgets(line, sizeof(line), status))
    if (sscanf(line, "VmSize: %ld", &kb) == 1)
      break;
  if (status)
    fclose(status);
  return kb;
}

// threads (#4427, audA): a thread's stack is freed when it ends, whether or not
// its handle is ever closed, as on Windows; the user track scan never closes
// its thread's handle (CAEUserRadioTrackManager::startUtraxThread), and each
// scan's 8 MB stack stayed mapped. A handle closed before or after its thread
// ends, and waited on, works as Windows' does
static void CheckThreads() {
  volatile int ran = 0;
  long before = MappedKb();
  for (int i = 0; i < 64; i++) {
    // never waited on or closed, as the scan's
    PsThread *thread =
        psThreadCreate(ShortThread, const_cast<int *>(&ran), FALSE);
    CHECK(thread != nullptr);
    while (Load(&ran) < i + 1)
      psSleep(1);
  }
  // each has returned: let them end. A kept stack never goes, so waiting longer
  // on a loaded runner hides no leak
  long grown = MappedKb() - before;
  for (int i = 0; i < 1000 && grown >= 64 * 1024; i++) {
    psSleep(10);
    grown = MappedKb() - before;
  }
  CHECK(Load(&ran) == 64);
  // 64 kept stacks were 512 MB; glibc keeps a few ended threads' stacks for
  // reuse
  CHECK(grown < 64 * 1024);
  if (grown >= 64 * 1024)
    fprintf(stderr, "ps_handles: 64 ended threads left %ld KB mapped\n", grown);

  // closed while it runs, then it ends; closed once it has ended; a closed
  // handle is let be
  PsThread *early = psThreadCreate(ShortThread, const_cast<int *>(&ran), TRUE);
  CHECK(early != nullptr);
  psThreadResume(early);
  psThreadClose(early);
  PsThread *late = psThreadCreate(ShortThread, const_cast<int *>(&ran), FALSE);
  CHECK(psThreadWait(late, PS_THREAD_WAIT_FOREVER));
  // an ended thread stays signalled
  CHECK(psThreadWait(late, PS_THREAD_WAIT_FOREVER));
  psThreadClose(late);
  psThreadClose(late);
  psThreadClose(nullptr);
  CHECK(psThreadWait(nullptr, 0)); // never made: nothing to wait for
  // up to 10 seconds: long for a loaded runner, and a thread that never ends
  // still fails
  for (int i = 0; i < 1000 && Load(&ran) < 66; i++)
    psSleep(10);
  CHECK(Load(&ran) == 66);

  // a wait with a time limit (#4427, lifeB: the game's end waiting for a
  // stopped user track scan) ends after it while the thread runs, and at once
  // when it has ended
  volatile int go = 0;
  PsThread *waiting =
      psThreadCreate(WaitingThread, const_cast<int *>(&go), FALSE);
  CHECK(!psThreadWait(waiting, 50));
  __atomic_store_n(&go, 1, __ATOMIC_SEQ_CST);
  CHECK(psThreadWait(waiting, 5000));
  CHECK(psThreadWait(waiting, 0));
  psThreadClose(waiting);

  // a suspended thread stops at its next psSleep and goes on when resumed
  // (CAEStreamThread::Pause and Resume); made suspended, it doesn't start
  volatile int counter[2] = {0, 0};
  PsThread *counting =
      psThreadCreate(CountingThread, const_cast<int *>(counter), TRUE);
  psSleep(50);
  CHECK(Load(&counter[0]) == 0);
  psThreadResume(counting);
  for (int i = 0; i < 1000 && Load(&counter[0]) < 5; i++)
    psSleep(1);
  CHECK(Load(&counter[0]) >= 5);
  psThreadSuspend(counting);
  psSleep(200); // its turn under way ends at its psSleep
  int stopped = Load(&counter[0]);
  psSleep(50);
  CHECK(Load(&counter[0]) == stopped);
  psThreadResume(counting);
  for (int i = 0; i < 1000 && Load(&counter[0]) < stopped + 5; i++)
    psSleep(1);
  CHECK(Load(&counter[0]) >= stopped + 5);
  __atomic_store_n(&counter[1], 1, __ATOMIC_SEQ_CST);
  CHECK(psThreadWait(counting, 5000));
  psThreadClose(counting);

  // a lock its holder may take again (Win32's critical sections)
  PsMutex *mutex = psMutexCreate();
  psMutexLock(mutex);
  psMutexLock(mutex);
  psMutexUnlock(mutex);
  psMutexUnlock(mutex);
  psMutexDestroy(mutex);
  psMutexDestroy(nullptr);
}

int main() {
  char folder[] = "/tmp/ps-handles-XXXXXX";
  if (!mkdtemp(folder) || chdir(folder) != 0) {
    perror("ps_handles: a scratch folder");
    return 1;
  }

  // a failed open: what CAEDataStream::Initialise leaves in m_File, and asks
  // the size of
  PsFile *missing = psFileOpenRead("AUDIO\\STREAMS\\NOFILE");
  CHECK(missing == nullptr);
  CheckBadFile(nullptr);

  // a real file, found without case through a folder in another case, works,
  // and fails as the others once closed
  CHECK(mkdir("Audio", 0755) == 0);
  CHECK(psPathGetType("AUDIO") == PS_PATH_FOLDER);
  FILE *made = fopen("Audio/Test.DAT", "wb");
  CHECK(made && fwrite("abcdef", 1, 6, made) == 6);
  if (made)
    fclose(made);
  CHECK(psPathGetType("audio\\test.dat") == PS_PATH_FILE);
  CHECK(psPathGetType("audio\\none.dat") == PS_PATH_NONE);
  PsFile *file = psFileOpenRead("AUDIO\\TEST.DAT");
  CHECK(file != nullptr);
  CHECK(psFileGetSize(file) == 6);
  CHECK(psFileSeek(file, 2, PS_FILE_BEGIN) == 2);
  char buffer[8] = {0};
  CHECK(psFileRead(file, buffer, sizeof(buffer)) == 4 && buffer[0] == 'c');
  CHECK(psFileSeek(file, -1, PS_FILE_END) == 5);
  CHECK(psFileSeek(file, -2, PS_FILE_CURRENT) == 3);
  CHECK(psFileSeek(file, -10, PS_FILE_BEGIN) == PS_FILE_INVALID);
  psFileClose(file);
  CheckBadFile(file);

  // a search: the folder's names matching without case, "." and ".." among
  // them, in name order without case; a folder said as one
  CHECK(mkdir("audio\\sub", 0755) == 0);
  made = fopen("audio\\b.txt", "wb");
  if (made)
    fclose(made);
  PsFileFound found;
  PsFileFind *find = psFileFindFirst("AUDIO\\*.*", &found);
  CHECK(find != nullptr);
  const char *names[] = {".", "..", "b.txt", "sub", "Test.DAT"};
  const bool folders[] = {true, true, false, true, false};
  for (int i = 0; find && i < 5; i++) {
    CHECK(strcmp(found.name, names[i]) == 0 && !found.folder == !folders[i]);
    CHECK(psFileFindNext(find, &found) == (i < 4));
  }
  if (find)
    psFileFindClose(find);
  find = psFileFindFirst("audio\\*.dat", &found);
  CHECK(find != nullptr && strcmp(found.name, "Test.DAT") == 0);
  CHECK(find && !psFileFindNext(find, &found)); // one file
  if (find)
    psFileFindClose(find);
  CHECK(psFileFindFirst("audio\\*.none", &found) == nullptr);
  CHECK(psFileFindFirst("none\\*.*", &found) == nullptr);

  // a replace puts the file in the other's place; a delete finds it without
  // case
  made = fopen("audio\\new.tmp", "wb");
  CHECK(made && fwrite("xy", 1, 2, made) == 2);
  if (made)
    fclose(made);
  CHECK(psFileReplace("AUDIO\\NEW.TMP", "audio\\b.txt"));
  CHECK(psPathGetType("audio\\new.tmp") == PS_PATH_NONE);
  file = psFileOpenRead("audio\\B.TXT");
  CHECK(psFileGetSize(file) == 2);
  psFileClose(file);

  CheckThreads();

  CHECK(psFileDelete("AUDIO\\test.dat"));
  CHECK(!psFileDelete("AUDIO\\test.dat"));
  CHECK(psFileDelete("audio\\b.txt"));
  rmdir("Audio/sub");
  rmdir("Audio");
  chdir("/");
  rmdir(folder);

  if (failures) {
    fprintf(stderr, "ps_handles: %d failed\n", failures);
    return 1;
  }
  printf("ps_handles: ok\n");
  return 0;
}
