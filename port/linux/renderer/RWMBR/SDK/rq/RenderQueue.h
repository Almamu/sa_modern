// Partial: declarations are added as decompiled units need them.
#pragma once

#include "../../../../platform/renderer_stats.h" // PORT_NUM_STAGES
#include "../../../OSWrapper/OS_BASE/OS/OSMutex.h"
#include "../../../OSWrapper/arch64define.h"
#include "RQEnums.h"
#include <string.h>

// PC: defined in glue/rwmbr_os.cpp: the queue's thread sleeps until hasWork(),
// and the main thread wakes it (#4654)
void PortRenderQueueSleep(bool (*hasWork)());
void PortRenderQueueWake();

// The queue's alignment, a pointer's size: the arm64 original rounds its data
// to 8 bytes, in 64-bit arithmetic
// (`size_t`'s), armv7's to 4. The original's spelling is unconfirmed (no macros
// in the DWARF)
#define RQ_ALIGN_MASK (sizeof(u_native) - 1)

enum RQCommand {
  rqVertexBufferSelect,
  rqVertexBufferCreate,
  rqVertexBufferUpdate,
  rqVertexBufferCPU,
  rqVertexBufferDelete,
  rqIndexBufferSelect,
  rqIndexBufferCreate,
  rqIndexBufferUpdate,
  rqIndexBufferCPU,
  rqIndexBufferDelete,
  rqVertexStateCreate,
  rqVertexStateApply,
  rqVertexStateDelete,
  rqSetVertexDescription,
  rqDrawIndexed,
  rqDrawNonIndexed,
  rqBuildShader,
  rqSelectShader,
  rqDeleteShader,
  rqInitTexture,
  rqTextureMipMode,
  rqTextureWrap,
  rqTextureMip,
  rqTextureAniso,
  rqSelectTexture,
  rqDeleteTexture,
  rqTargetCreate,
  rqTargetSelect,
  rqTargetDelete,
  rqTargetViewport,
  rqTargetClear,
  rqTargetScissor,
  rqEnableDepthRead,
  rqEnableDepthWrite,
  rqEnableBlend,
  rqBlendFunc,
  rqDepthFunc,
  // PC: the stencil test, which PC's stencil shadows set (D3D9's
  // D3DRS_STENCIL*, through RenderWare's stencil render states:
  // driver/mbr/barstate.cpp). Android's game draws no stencil, so its queue has
  // no such commands
  rqEnableStencil,
  rqStencilFunc,
  rqStencilOp,
  rqStencilWriteMask,
  rqSetCull,
  rqDisableCull,
  rqSetAlphaTest,
  rqSetZBias,
  rqSetWindingOrder,
  // PC (GTA_FIXES): the channels draws write (D3D9's D3DRS_COLORWRITEENABLE
  // bits: red 1, green 2, blue 4, alpha 8), for the moon's phases
  // (driver/mbr/barstate.cpp's RwOpenGLSetColorWriteMask)
  rqColorWriteMask,
  // #5749: alpha to coverage, for the translucent edges of the map's textures
  // with multisampling (D3D9's NVIDIA D3DRS_ADAPTIVETESS_Y 'ATOC' through
  // render_null.cpp; driver/mbr/barstate.cpp's RwOpenGLSetAlphaToCoverage)
  rqAlphaToCoverage,
  rqFree,
  rqCopy,
  rqInit,
  rqReadPixels,
  rqSwapBuffers,
  rqDebugMarker,
  rqShutdown,
  rqCleanup,
  rqTextureFromBackBuffer, // PC: the camera's copy into a texture on the GPU
                           // (basprigl.cpp)
  // the port's Render Scale (#5816, bawines2.cpp's PortRenderScaleBeginScene):
  // the frame's 3D scene drawn into a back buffer of the scale (a float) times
  // the video mode's size from rqSceneBegin on, filtered into the video mode's
  // back buffer at rqSceneEnd, where the HUD and the menus are drawn
  rqSceneBegin,
  rqSceneEnd,
  // F12's screenshot (#5829, src/Game/Core/Screenshot.h): queued at the swap,
  // before Render Scale's scene ends, the back buffer as it is then (the
  // scene's while it's open) through the swap's pass, read and given to the
  // writer
  rqScreenshot,
  // PC (perf1, #6005): instancing (RQDraw.cpp's RQInstanceData and
  // RQDrawIndexedInstanced). rqInstanceData's data is a count and that many
  // object matrices (RQMatrix's 16 floats each, as SetMatrixConstant's
  // SCM_ObjectMatrix takes them), which the backend copies where its draws read
  // them (the queue's bytes are released after the command); each
  // rqDrawIndexedInstanced after it, with rqDrawIndexed's data, draws once at
  // each of those matrices with a SHADERFLAG_INSTANCED shader, which reads them
  // as per-instance attributes (RQ_INSTANCE_LOCATION)
  rqInstanceData,
  rqDrawIndexedInstanced,
  // PC (#6075): a GPU timestamp of the performance overlay's (an RQGpuMark),
  // queued only while it's shown; the backends that time the shadow map's
  // passes (GL ES 2, Vulkan) write it, the others skip it
  rqGpuMark,
  // #6241: ReShade (embedded)'s points in the frame (docs/reshade.md), queued
  // only while it's on (bawines2.cpp's PortRenderEffects): rqEffectsDepth where
  // the scene's depth is whole (before the post effects, whose heat haze clears
  // it), rqEffects where the scene ends (after the post effects and the motion
  // blur, before the HUD). The Vulkan, Direct3D 11 and Direct3D 12 backends
  // copy the depth and run the effects there; GL ES 2's and Metal's skip them
  rqEffectsDepth,
  rqEffects,
  RQC_MAX,
};

using RQCommandFunction = void (*)(char *&);

// PC (#5786): the queue is a ring. Android's was a 1 MB buffer the main thread
// filled from the start: when it was full (Flush, from PrepareFor or
// ApplyQueued's last 1 KB) the main thread waited until the queue's thread had
// run all of it, and both threads took commandMutex at every command (heavy
// frames: 8-9 such waits and 2,000-3,700 locks a frame). Now the main thread
// (the only producer) publishes mainPointer with a release store, the queue's
// thread (the only consumer) publishes releasePointer, below which it needs
// nothing, the same way, and the main thread writes into what was released: at
// the queue's end it leaves RQ_WRAP and goes on from the start. It waits only
// when the queue's thread is a whole queue behind (Reserve). Flush and Finish
// keep their meanings: Flush runs everything, makes the client-side buffers
// safe and starts the queue over (readbacks, the renderer's close), Finish runs
// everything (each frame's end)
#define RQ_WRAP 0xffffffffu
// what ApplyQueued keeps free after it, for the commands queued without a
// PrepareFor (Android's: 1 KB, to the end)
#define RQ_FREE_AFTER_APPLY 0x4000u
// the room left at the end, for RQ_WRAP
#define RQ_END_ROOM 64u

// PC (#6075): the performance overlay's figures (platform/renderer_stats.h,
// bawines2.cpp's PortRendererGetStats), the queue's (RenderQueue::stats).
// Totals since the start. wanted is set while the overlay is shown: the main
// thread's waits and the queue's thread's sleeps are timed, and the backends
// write their GPU timestamps, only then
struct RQStats {
  bool wanted = false;
  // the main thread's: the draws queued (RQDraw.cpp), and the copies the next
  // instanced draw makes (RQInstanceData's count)
  unsigned long long draws = 0, triangles = 0, instancedDraws = 0,
                     instances = 0;
  unsigned nextInstances = 0;
  // the main thread's waits on the queue's thread, and that thread's sleeps.
  // The totals other threads read are aligned to 8 bytes, as an i386 build's
  // lock-free 64-bit atomics need (a struct's member is aligned to 4 there)
  unsigned long long mainWaitNs = 0;
  alignas(8) unsigned long long idleNs = 0;
  // the queue's thread's (a backend's): the pipelines a draw looked for in
  // its cache, and those that weren't there
  alignas(8) unsigned long long pipelineLookups = 0;
  alignas(8) unsigned long long pipelineMisses = 0;
  // a backend's (any thread): the frames whose GPU time came in, and the last
  // one's; and the same for the shadow map's caster passes in a frame
  unsigned gpuFrames = 0, gpuShadowFrames = 0;
  alignas(8) unsigned long long gpuFrameNs = 0;
  alignas(8) unsigned long long gpuShadowNs = 0;

  // stagetimes: the stages are timed too (the detailed overlay, the bench).
  // The queue's thread's: the stage its last mark entered, when, and its
  // sleeps' total then; each stage's time on it (less its sleeps) and on the
  // GPU, and the frames the GPU's are of
  bool stagesWanted = false;
  unsigned runStage = 0;
  unsigned long long runStageAt = 0, runIdleAt = 0;
  alignas(8) unsigned long long renderStageNs[PORT_NUM_STAGES] = {};
  alignas(8) unsigned long long gpuStageNs[PORT_NUM_STAGES] = {};
  unsigned gpuStageFrames = 0;

  bool Wanted() { return __atomic_load_n(&wanted, __ATOMIC_RELAXED); }
  bool StagesWanted() {
    return __atomic_load_n(&stagesWanted, __ATOMIC_RELAXED);
  }
  void Draw(RQDrawMode mode, unsigned int count, bool instanced);
  void PipelineLookup(bool found);
  void GpuFrame(unsigned long long frameNs);
  void GpuShadow(unsigned long long shadowNs);
  void StageRun(unsigned stage);
};

// stagetimes: a frame's stage marks in a backend's GPU timer (#6075's ring of
// the frame's timestamps, one ring a backend). Besides the frame's start and
// end the backend writes a timestamp at each mark (mark i, entering
// stages[i]); RQStatsGpuStages adds each stretch, from the frame's start
// (in the stage the queue's thread was in then: first) through the marks to
// its end, to its stage. Marks past PORT_STAGE_MARKS are left out
struct RQStageFrame {
  bool timed = false;
  unsigned count = 0;
  unsigned char first = 0;
  unsigned char stages[PORT_STAGE_MARKS] = {};

  // the frame's start: whether its stages are timed (the frame is, and the
  // stages are wanted)
  bool Begin(bool frameTimed);
  // a mark's query (0 to PORT_STAGE_MARKS - 1 after the frame's others), or
  // -1 when the stages aren't timed or there's no room
  int Mark(unsigned stage) {
    if (!timed || count >= PORT_STAGE_MARKS)
      return -1;
    stages[count] = (unsigned char)stage;
    return (int)count++;
  }
};

struct RenderQueue {
  // PC: RQC_MAX of each (was 50, Android's command count, which the stencil
  // commands outgrow)
  RQCommandFunction commands[RQC_MAX];
  int commandSizes[RQC_MAX];
  const char *commandNames[RQC_MAX];
  bool multiThread;
  RQStats stats; // PC (#6075): the performance overlay's
  char *queueStart;
  char *queueEnd;
  char *renderPointer; // the queue's thread's: its next command
  bool flushQueue;
  bool finishQueue;
  char *mainPointer;     // the main thread's, published: the end of what it has
                         // queued
  char *mainWorkPointer; // the main thread's: where it writes
  RQCommand curQueueingCommand;
  // PC (#5786): the queue's thread's, published: what it no longer reads. Its
  // renderPointer, or the last client-side buffers' commands
  // (rqVertexBufferCPU, rqIndexBufferCPU) before it: their draws read them from
  // the queue until SetSafe copies them out (pinnedVertex, pinnedIndex)
  char *releasePointer;
  // PC (perf1): the main thread's last look at releasePointer (Reserve)
  char *knownRelease;
  char *pinnedVertex;
  char *pinnedIndex;
  // the main thread's wait for room (Reserve): how much, where, and whether it
  // waits
  bool spaceWanted;
  char *spaceAt;
  unsigned int spaceSize;
  RenderQueue();
  ~RenderQueue();
  char *ProcessCommand(char *curPointer);
  bool Process();
  void Reset();
  void Flush();
  void Finish();
  void ApplyQueued() {
    // the commands' bytes reach the queue's thread before the pointer that
    // covers them
    __atomic_store_n(&mainPointer, mainWorkPointer, __ATOMIC_RELEASE);

    if (!multiThread)
      Process();
    else
      PortRenderQueueWake(); // PC: Android's thread polls (#4654)

    // PC (#5786): room for what's queued next (Android's: a Flush in the
    // queue's last 1 KB)
    Reserve(RQ_FREE_AFTER_APPLY);
  }
  void QueueCommand(RQCommand cmd) {
    curQueueingCommand = cmd;
    *(RQCommand *)mainWorkPointer = cmd;
    mainWorkPointer += sizeof(RQCommand);
  }
  void QueueDataAligned(const void *data, unsigned int bytes) {
    mainWorkPointer =
        (char *)(((u_native)mainWorkPointer + RQ_ALIGN_MASK) & ~RQ_ALIGN_MASK);
    memcpy(mainWorkPointer, data, bytes);
    // an if/else: the original's arm64 select tests (bytes & mask) == 0, and
    // the merged add has line 0
    if (bytes & RQ_ALIGN_MASK)
      mainWorkPointer += (bytes + RQ_ALIGN_MASK) & ~RQ_ALIGN_MASK;
    else
      mainWorkPointer += bytes;
  }
  void QueueAlign() {
    mainWorkPointer =
        (char *)(((u_native)mainWorkPointer + RQ_ALIGN_MASK) & ~RQ_ALIGN_MASK);
  }
  // keeps the queue word-aligned: QueueImmCPUData queues byte sizes that aren't
  // multiples of 4 back to back
  void QueueData(const void *data, unsigned int bytes) {
    memcpy(mainWorkPointer, data, bytes);
    mainWorkPointer +=
        (bytes + sizeof(unsigned int) - 1) & ~(sizeof(unsigned int) - 1);
  }
  // PC (#5786): size bytes free at mainWorkPointer, for a command (Android's
  // flushed when the end was nearer)
  void PrepareFor(unsigned int size) { Reserve(size + RQ_ALIGN_MASK); }
  // whether size bytes are free at mainWorkPointer, waiting for the queue's
  // thread to free them when the queue can hold them at all (Android's: whether
  // they were free before the end). False for what's too big for the queue (a
  // large mip's pixels), which its caller hands over by pointer and flushes
  bool HasFree(unsigned int size) {
    if ((size_t)size + RQ_ALIGN_MASK > (size_t)(queueEnd - queueStart) / 2)
      return false;
    Reserve(size + RQ_ALIGN_MASK);
    return true;
  }
  // the main thread's: size bytes free from mainWorkPointer, before the end
  // (RQ_WRAP and the queue's start when they aren't); it waits for the queue's
  // thread when they aren't released yet
  //
  // PC (perf1): against the main thread's copy of releasePointer first
  // (knownRelease), read again only when that copy doesn't show the room. The
  // queue's thread stores releasePointer after every command it runs, so a
  // load of it here, at every command the main thread queued, missed the cache
  // most of the time (RoomAt was 3% of a frame's CPU at Grove Street). The
  // copy only lags: the queue's thread frees more than it says, never less, so
  // what it shows free is free (wrapping, a release before at shows the room
  // to the end, which is more than one after at did)
  void Reserve(unsigned int size) {
    if (RoomAt(mainWorkPointer, size, knownRelease, false))
      return;
    knownRelease = __atomic_load_n(&releasePointer, __ATOMIC_ACQUIRE);
    if (!RoomAt(mainWorkPointer, size, knownRelease, false))
      ReserveSlow(size);
  }
  // whether size bytes at at are free while the queue's thread needs what's
  // from release on (both threads ask): with release at or before at, what's
  // before release and from at to the end is free (wrap: the start's, if
  // release isn't there: at == release would mean an empty queue); else what's
  // between them, short of release
  bool RoomAt(char *at, unsigned int size, char *release, bool wrapping) const {
    if (release <= at)
      return wrapping ? release > queueStart
                      : at + size <= queueEnd - RQ_END_ROOM;
    return at + size < release;
  }
  void ReserveSlow(unsigned int size);
  void ReleaseTo(char *at);
  void AnswerSpace();
  static void Initialize();
  static void Kill();
};

// defined in RenderQueue.cpp
extern RenderQueue *renderQueue;

// PC (#6075): the overlay's figures from the backends, which run before the
// queue exists too (a backend's device opens, and draws its first frame, as
// RenderWare's driver opens): nothing then
inline bool RQStatsWanted() {
  return renderQueue && renderQueue->stats.Wanted();
}
inline void RQStatsGpuFrame(unsigned long long frameNs) {
  if (renderQueue)
    renderQueue->stats.GpuFrame(frameNs);
}
inline void RQStatsGpuShadow(unsigned long long shadowNs) {
  if (renderQueue)
    renderQueue->stats.GpuShadow(shadowNs);
}
inline bool RQStatsStagesWanted() {
  return renderQueue && renderQueue->stats.StagesWanted();
}
// stagetimes: a frame's stage times from its start's and end's timestamps and
// its marks' (RQStageFrame's count of them), in the backend's ticks of
// nsPerTick nanoseconds; a frame with a stamp out of order is left out
void RQStatsGpuStages(const RQStageFrame &frame, unsigned long long begin,
                      const unsigned long long *marks, unsigned long long end,
                      double nsPerTick);
// stagetimes: rqGpuMark's data for a stage (RQGM_Stage + its PortRenderStage)
// on the queue's thread: its time there counted (RQStats::StageRun); the
// stage, or -1 for the other marks
inline int RQStageOfMark(unsigned mark);
inline void RQStatsPipelineLookup(bool found) {
  if (renderQueue)
    renderQueue->stats.PipelineLookup(found);
}

// defined in RenderQueue.cpp
void RQ_CheckThread();

template <typename T> inline T RQMax(T a, T b) { return a > b ? a : b; }

// defined in RenderQueue.cpp (PC: was es2/RQES2Misc.cpp)
extern "C" bool RQCaps[RQC_MAXCAP];

// defined in RenderQueue.cpp: the backends' swaps add to it, a total since the
// start ($GTASA_PORT_RATE's trace takes its difference)
extern unsigned long long rqRateSwap;
// rqGpuMark's data: which mark
enum RQGpuMark {
  RQGM_ShadowBegin, // a caster pass of the shadow map begins
  RQGM_ShadowEnd,   // and ends
  RQGM_Stage = 16,  // stagetimes: and up, a stage begins (+ PortRenderStage)
};

inline int RQStageOfMark(unsigned mark) {
  if (mark < RQGM_Stage || mark >= RQGM_Stage + PORT_NUM_STAGES)
    return -1;
  const unsigned stage = mark - RQGM_Stage;
  if (renderQueue)
    renderQueue->stats.StageRun(stage);
  return (int)stage;
}

inline bool RQIsPowerOf2(unsigned int val) { return (val & (val - 1)) == 0; }

inline bool RQHasCap(RQCapability cap) { return RQCaps[cap]; }

template <typename T> inline T RQ_PopFromQueue(char *&data) {
  T ret;
  memcpy(&ret, data, sizeof(T));
  data += sizeof(T);
  return ret;
}

template <typename T> inline T RQ_PopFromQueueAligned(char *&data) {
  data = (char *)(((u_native)data + RQ_ALIGN_MASK) & ~RQ_ALIGN_MASK);
  T ret;
  memcpy(&ret, data, sizeof(T));
  data += sizeof(T);
  return ret;
}

template <typename T> inline T RQMin(T a, T b) { return a < b ? a : b; }

template <typename T> inline const T *RQ_GetFromQueue(char *&data) {
  const T *ret = (const T *)data;
  data += sizeof(T);
  return ret;
}

inline const char *RQ_GetDataQueue(char *&data, unsigned int size) {
  const char *ret =
      (const char *)(((u_native)data + RQ_ALIGN_MASK) & ~RQ_ALIGN_MASK);
  if (size & RQ_ALIGN_MASK)
    size = (size + RQ_ALIGN_MASK) & ~RQ_ALIGN_MASK;
  data = (char *)ret + size;
  return ret;
}
