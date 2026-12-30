#pragma once

// #6075: the performance overlay's (src/Game/Core/PerfOverlay.cpp) figures
// from the renderer in use, through the renderer set's PortRendererGetStats
// (bawines2.cpp's for RWMBR's renderers: GL ES 2, Vulkan, Metal, Direct3D 11
// and 12; d3d9device.c's for PC's Direct3D 9). The counts are totals since the
// start, so the overlay takes their differences over its own window; the GPU's
// times are the last frame measured, read a frame or more after it was drawn,
// never waited for.

#ifdef __cplusplus
extern "C" {
#endif

// a C struct: D3D9's driver (d3d9device.c, a C unit of the Windows exes)
// includes it too
// NOLINTNEXTLINE(modernize-use-using)
typedef struct PortRendererStats {
  // the renderer as the player reads it ("Direct3D 9", "OpenGL", "Vulkan"...)
  const char *renderer;
  // the draws (an instanced draw is one), the triangles they drew (every copy
  // of an instanced draw's), and the instanced draws and their copies
  unsigned long long draws, triangles, instancedDraws, instances;
  // the render queue's thread: its time asleep and in the swap, and the main
  // thread's waits on it (flushes, finishes, room in the queue). 0 in
  // hasRenderThread: none (Direct3D 9 draws on the main thread)
  int hasRenderThread;
  unsigned long long renderIdleNs, renderSwapNs, mainWaitNs;
  // the pipelines a draw looked for in the backend's pipeline cache, and those
  // it didn't find there (made or linked at the draw). 0 in hasPipelines: the
  // renderer has no such cache (GL ES 2, Direct3D 9 and 11)
  int hasPipelines;
  unsigned long long pipelineLookups, pipelineMisses;
  // the GPU's time for the last frame it timed, and how many it has timed (0:
  // none yet, or it can't); the shadow map's caster passes in that frame too
  // (gpuShadowFrames: the frames with them timed)
  unsigned gpuFrames, gpuShadowFrames;
  unsigned long long gpuFrameNs, gpuShadowNs;
} PortRendererStats;

void PortRendererGetStats(PortRendererStats *stats);
// whether the overlay is shown: the GPU's timestamps are written only then
void PortRendererStatsWanted(int wanted);
// the GPU's memory in use and its total (the budget the driver gives, else
// its size), in bytes; 0 for what the renderer can't tell. Asked at most a
// few times a second: it never waits on the GPU
void PortRendererGetVideoMemory(unsigned long long *used,
                                unsigned long long *total);

#ifdef __cplusplus
}
#endif
