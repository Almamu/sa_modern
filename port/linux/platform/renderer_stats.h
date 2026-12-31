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

// stagetimes: the frame's stages the detailed overlay times, in the order the
// table shows them (docs/settings.md's list says what each takes in). A stage
// can be entered more than once a frame (the peds drawn among the buildings):
// its time is every stretch of the frame spent in it
// NOLINTNEXTLINE(modernize-use-using)
typedef enum PortRenderStage {
  PORT_STAGE_UPDATE,        // the game's update and the render lists
  PORT_STAGE_SHADOW_MAP,    // Shadow Quality High's map, every cascade
  PORT_STAGE_SKY,           // the clear, the sky's polygons and the clouds
  PORT_STAGE_WORLD,         // the roads, buildings, objects, plants, mirrors
  PORT_STAGE_LODS,          // the far LOD models
  PORT_STAGE_PEDS_VEHICLES, // the peds and vehicles, with their shine
  PORT_STAGE_ALPHA,         // the sorted see-through list, the alpha edges and
                            // PS2 Visuals' faint alpha entities
  PORT_STAGE_WATER,
  PORT_STAGE_SHADOWS, // the stored, static and stencil shadows
  PORT_STAGE_EFFECTS, // the effects, particles, coronas, rain
  PORT_STAGE_POST,    // the motion and speed blur, CPostEffects (the
                      // colour filter, radiosity...), Render Scale's filter
  PORT_STAGE_HUD,     // the HUD, the menus, the fade and other 2D
  PORT_STAGE_OVERLAY, // the performance overlay itself
  PORT_STAGE_PRESENT, // the screen's last pass (the gamma ramp, FXAA,
                      // Smooth Gradients), the swap, the frame limit's wait
  PORT_NUM_STAGES
} PortRenderStage;

// the most stage marks a frame the renderers time on the GPU (the frame's
// start and end are two more); the game keeps its marks below it
#define PORT_STAGE_MARKS 512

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
  // stagetimes: each stage's time on the render queue's thread (its time in
  // the stage, less its sleeps; with hasRenderThread) and on the GPU, totals
  // since the start; gpuStageFrames: the frames whose stages the GPU timed (0:
  // it can't, or none yet)
  unsigned gpuStageFrames;
  unsigned long long renderStageNs[PORT_NUM_STAGES];
  unsigned long long gpuStageNs[PORT_NUM_STAGES];
} PortRendererStats;

void PortRendererGetStats(PortRendererStats *stats);
// whether the overlay is shown: the GPU's timestamps are written only then.
// 2 (stagetimes): and the stages are timed (the detailed overlay, or the
// bench's hook), PortRendererStageMark's marks written
void PortRendererStatsWanted(int wanted);
// stagetimes: the main thread enters a stage (a PortRenderStage), the
// renderer's mark for it queued; only while the stages are wanted. Returns the
// draws so far (PortRendererStats' draws), for the stage's count
unsigned long long PortRendererStageMark(int stage);
// the GPU's memory in use and its total (the budget the driver gives, else
// its size), in bytes; 0 for what the renderer can't tell. Asked at most a
// few times a second: it never waits on the GPU
void PortRendererGetVideoMemory(unsigned long long *used,
                                unsigned long long *total);

#ifdef __cplusplus
}
#endif
