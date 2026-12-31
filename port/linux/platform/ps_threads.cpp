// The ports' threads, locks and sleep (skeleton/platform.h's psThread...,
// psMutex... and psSleep, #6143): osw.cpp's are Win32's CreateThread, critical
// sections and Sleep; these are pthreads that behave as those did. They used to
// go through win32.cpp's forms of the Win32 calls, which nothing else in the
// ports called. Tested by tests/ps_handles.cpp (ctest).
#include "Game/skeleton/platform.h"

#include "platform.h" // PortWaitNote: the hang watchdog's notes (#4843)

#include <errno.h>
#include <pthread.h>
#include <set>
#include <stdint.h>
#include <time.h>

// A thread is a detached pthread, so its stack is freed when it ends, as
// Windows frees a thread's stack when it ends whether or not its handle is
// closed. Until #4427 (audA) it was joinable and only closing the handle
// detached it: a thread whose handle the game never closes (the user track
// scan's, CAEUserRadioTrackManager::startUtraxThread, one per scan) kept its
// 8 MB stack mapped for good. The object is the thread's and the handle's, as
// Windows' thread object is: it's deleted when both have let it go (refs), and
// psThreadWait waits for `finished`.
struct PsThread {
  pthread_t thread;
  PsThreadFunction function;
  void *data;
  pthread_mutex_t lock;
  pthread_cond_t resumed;
  pthread_cond_t ended; // signalled when the thread has ended
  int suspendCount;
  bool started;
  bool finished; // the thread's function has returned (or the thread was
                 // cancelled)
  int refs;      // the handle's and the running thread's, under lock
  PsThread(PsThreadFunction function, void *data, bool suspended)
      : thread(), function(function), data(data),
        suspendCount(suspended ? 1 : 0), started(false), finished(false),
        refs(2) {
    pthread_mutex_init(&lock, nullptr);
    pthread_cond_init(&resumed, nullptr);
    pthread_cond_init(&ended, nullptr);
  }
  ~PsThread() {
    pthread_cond_destroy(&ended);
    pthread_cond_destroy(&resumed);
    pthread_mutex_destroy(&lock);
  }
};

// a recursive mutex (Win32's critical sections are)
struct PsMutex {
  pthread_mutex_t mutex;
};

namespace {

// The handles not yet closed: Windows fails CloseHandle given a handle that
// isn't one (NULL, a closed one) where a pointer can't tell, so each thread's
// handle is listed until psThreadClose. Made on first use: a static
// constructor elsewhere may make a thread before this unit's own have run
pthread_mutex_t liveLock = PTHREAD_MUTEX_INITIALIZER;
std::set<const PsThread *> &LiveThreads() {
  static std::set<const PsThread *> *live = new std::set<const PsThread *>;
  return *live;
}

// the thread psThreadCreate started this one as, for psThreadSuspend's
// cooperative stop (psSleep)
__thread PsThread *currentThread;

// a reference let go (the handle's by psThreadClose, the thread's as it ends):
// the last one deletes the object
void ReleaseThread(PsThread *thread) {
  pthread_mutex_lock(&thread->lock);
  bool last = --thread->refs == 0;
  pthread_mutex_unlock(&thread->lock);
  if (last)
    delete thread;
}

void UnlockMutex(void *mutex) {
  pthread_mutex_unlock(static_cast<pthread_mutex_t *>(mutex));
}

// A suspended thread stops at its next psSleep: POSIX has no way to stop
// another thread where it is. The game's one psThreadSuspend
// (CAEStreamThread::Pause) is on its stream thread, whose loop sleeps every
// pass (AEStreamThread.cpp)
void WaitWhileSuspended() {
  PsThread *thread = currentThread;
  if (!thread)
    return;
  pthread_mutex_lock(&thread->lock);
  if (thread->suspendCount > 0)
    PortWaitNote("psThreadResume (suspended by psThreadSuspend)", thread);
  // the wait is a cancellation point (psThreadTerminate), which comes back
  // holding the lock: it's let go there, for ThreadEnded to take
  pthread_cleanup_push(UnlockMutex, &thread->lock);
  while (thread->suspendCount > 0)
    pthread_cond_wait(&thread->resumed, &thread->lock);
  pthread_cleanup_pop(1);
  PortWaitNote(nullptr);
}

// the thread's end, returned or cancelled (psThreadTerminate): psThreadWait's
// waits end, and the thread lets its object go
void ThreadEnded(void *parameter) {
  PsThread *thread = static_cast<PsThread *>(parameter);
  pthread_mutex_lock(&thread->lock);
  thread->finished = true;
  pthread_cond_broadcast(&thread->ended);
  pthread_mutex_unlock(&thread->lock);
  currentThread = nullptr;
  ReleaseThread(thread);
}

void *ThreadMain(void *parameter) {
  PsThread *thread = static_cast<PsThread *>(parameter);
  void *result;
  currentThread = thread;
  pthread_cleanup_push(ThreadEnded, thread);
  WaitWhileSuspended();
  result = reinterpret_cast<void *>(
      static_cast<uintptr_t>(thread->function(thread->data)));
  pthread_cleanup_pop(1);
  return result;
}

} // namespace

PsThread *psThreadCreate(PsThreadFunction function, void *data,
                         RwBool suspended) {
  PsThread *thread = new PsThread(function, data, suspended != FALSE);
  pthread_attr_t attributes;
  pthread_attr_init(&attributes);
  pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
  int error = pthread_create(&thread->thread, &attributes, ThreadMain, thread);
  pthread_attr_destroy(&attributes);
  if (error != 0) {
    delete thread;
    return nullptr;
  }
  pthread_mutex_lock(&liveLock);
  LiveThreads().insert(thread);
  pthread_mutex_unlock(&liveLock);
  pthread_mutex_lock(&thread->lock);
  thread->started = true;
  pthread_mutex_unlock(&thread->lock);
  return thread;
}

void psThreadResume(PsThread *thread) {
  pthread_mutex_lock(&thread->lock);
  if (thread->suspendCount > 0) {
    --thread->suspendCount;
    if (thread->suspendCount == 0)
      pthread_cond_broadcast(&thread->resumed);
  }
  pthread_mutex_unlock(&thread->lock);
}

// Windows stops the thread where it is; here it stops at its next psSleep
// (WaitWhileSuspended)
void psThreadSuspend(PsThread *thread) {
  pthread_mutex_lock(&thread->lock);
  thread->suspendCount++;
  pthread_mutex_unlock(&thread->lock);
}

RwBool psThreadWait(PsThread *thread, RwUInt32 milliseconds) {
  if (thread == nullptr)
    return TRUE;
  PortWaitNote("a thread's end (psThreadWait)", thread);
  // a wait with a time limit (CAEUserRadioTrackManager::Shutdown's, for a
  // stopped scan) ends after it, as Win32's does
  struct timespec until;
  if (milliseconds != PS_THREAD_WAIT_FOREVER) {
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_sec += milliseconds / 1000;
    until.tv_nsec += (long)(milliseconds % 1000) * 1000000L;
    if (until.tv_nsec >= 1000000000L) {
      until.tv_sec++;
      until.tv_nsec -= 1000000000L;
    }
  }
  pthread_mutex_lock(&thread->lock);
  while (!thread->finished)
    if (milliseconds == PS_THREAD_WAIT_FOREVER)
      pthread_cond_wait(&thread->ended, &thread->lock);
    else if (pthread_cond_timedwait(&thread->ended, &thread->lock, &until) ==
             ETIMEDOUT)
      break;
  bool ended = thread->finished;
  pthread_mutex_unlock(&thread->lock);
  PortWaitNote(nullptr);
  return ended ? TRUE : FALSE;
}

// Windows stops the thread at once; here it's cancelled at its next
// cancellation point (a file call). Only CAEUserRadioTrackManager::CancelScan
// calls it, and nothing calls that
RwBool psThreadTerminate(PsThread *thread) {
  if (!thread)
    return FALSE;
  // a detached thread's id means nothing once it has ended; while `finished` is
  // false under the lock it hasn't
  pthread_mutex_lock(&thread->lock);
  bool cancelled = thread->started && !thread->finished &&
                   pthread_cancel(thread->thread) == 0;
  pthread_mutex_unlock(&thread->lock);
  return cancelled ? TRUE : FALSE;
}

// closed: no longer a handle, and the object goes once the thread has ended
// too. A handle that isn't one (nullptr, a closed one) is let be, as Windows'
// CloseHandle fails it
void psThreadClose(PsThread *thread) {
  pthread_mutex_lock(&liveLock);
  bool live = thread && LiveThreads().erase(thread) != 0;
  pthread_mutex_unlock(&liveLock);
  if (live)
    ReleaseThread(thread);
}

void psSleep(RwUInt32 milliseconds) {
  struct timespec wait = {(time_t)(milliseconds / 1000),
                          (long)(milliseconds % 1000) * 1000000L};
  while (nanosleep(&wait, &wait) == -1 && errno == EINTR) {
  }
  WaitWhileSuspended();
}

PsMutex *psMutexCreate() {
  PsMutex *mutex = new PsMutex;
  pthread_mutexattr_t attributes;
  pthread_mutexattr_init(&attributes);
  pthread_mutexattr_settype(&attributes, PTHREAD_MUTEX_RECURSIVE);
  pthread_mutex_init(&mutex->mutex, &attributes);
  pthread_mutexattr_destroy(&attributes);
  return mutex;
}

void psMutexLock(PsMutex *mutex) {
  // the hang watchdog's note (#4843), only when it must wait
  if (pthread_mutex_trylock(&mutex->mutex) == 0)
    return;
  PortWaitNote("a critical section (psMutexLock)", mutex);
  pthread_mutex_lock(&mutex->mutex);
  PortWaitNote(nullptr);
}

void psMutexUnlock(PsMutex *mutex) { pthread_mutex_unlock(&mutex->mutex); }

void psMutexDestroy(PsMutex *mutex) {
  if (mutex == nullptr)
    return;
  pthread_mutex_destroy(&mutex->mutex);
  delete mutex;
}
