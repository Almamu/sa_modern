#pragma once

#include <stdint.h>

/* Performance monitor and logger (experimental/more-performance).
   Enabled by GTASA_PERF_LOG=<file.jsonl> and/or GTASA_PERF_OVERLAY=1.
   When neither is set, PerfMonitorEnabled stays 0 and all hooks are cheap. */

enum PerfMonitorPhase {
  PERF_PHASE_PROCESS = 0,
  PERF_PHASE_SCENE,
  PERF_PHASE_MENU,
  PERF_PHASE_HUD,
  PERF_PHASE_PRESENT,
  PERF_PHASE_COUNT
};

enum PerfMonitorStateCounter {
  PERF_STATE_RENDER = 0,
  PERF_STATE_TEXTURE_STAGE,
  PERF_STATE_SAMPLER,
  PERF_STATE_TEXTURE,
  PERF_STATE_VERTEX_SHADER,
  PERF_STATE_PIXEL_SHADER,
  PERF_STATE_VS_CONST,
  PERF_STATE_PS_CONST,
  PERF_STATE_TRANSFORM,
  PERF_STATE_STREAM,
  PERF_STATE_INDICES,
  PERF_STATE_DECLARATION,
  PERF_STATE_FVF,
  PERF_STATE_RENDER_TARGET,
  PERF_STATE_DEPTH_STENCIL,
  PERF_STATE_CLEAR,
  PERF_STATE_COUNT
};

enum PerfMonitorDrawCategory {
  PERF_DRAW_WORLD = 0,
  PERF_DRAW_ATOMIC,
  PERF_DRAW_BUILDING,
  PERF_DRAW_CAR,
  PERF_DRAW_IM2D,
  PERF_DRAW_IM3D,
  PERF_DRAW_VS,
  PERF_DRAW_ALPHA_EDGES,
  PERF_DRAW_COUNT
};

#ifdef __cplusplus
extern "C" {
#endif

extern int PerfMonitorEnabled;

void PerfMonitorBeginFrame(int menu);
void PerfMonitorEndFrame(void);
void PerfMonitorBeginPhase(int phase);
void PerfMonitorEndPhase(int phase);
void PerfMonitorRenderOverlay(void);
void PerfMonitorShutdown(void);

void PerfMonitorCountDraw(uint32_t primitives, uint32_t vertices,
                          uint32_t indices, int indexed, int up);
void PerfMonitorCountDrawKind(int category);
void PerfMonitorCountState(int kind);
void PerfMonitorCountRenderStateId(uint32_t state);
void PerfMonitorCountMaterialSet(void);
void PerfMonitorCountCulledMesh(void);
void PerfMonitorCountCulledEntity(void);
void PerfMonitorSetRenderer(const char *name);
void PerfMonitorEvent(const char *name);

#ifdef __cplusplus
}
#endif
