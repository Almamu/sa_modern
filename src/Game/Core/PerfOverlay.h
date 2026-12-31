#pragma once

#include "../../../port/linux/platform/renderer_stats.h" // the renderer's figures
#include "../Renderer/Streaming.h"
#include "../skeleton/platform.h" // PsMemoryInfo
#include "dma.h"
#include <rwcore.h>

class CRGBA;
class CEntity;

// Not PC's (#6075): the performance overlay, a panel of the frame's times and
// the game's limits on the right of the screen during play (not in the menus),
// drawn with the game's own font and 2D (CFont, CSprite2d), so on every
// renderer, and placed and sized as the HUD is (HUD Aspect, HUD Scale).
//   Off: nothing drawn, nothing timed.
//   Simple: the frame rate, the frame's time and a graph of the last frames,
//     the main thread's and the render queue's thread's time, and the GPU's
//     where the renderer can time it (timestamps read a frame or more late,
//     never waited for), and the GPU's memory in use of its total.
//   Detailed: and the streaming (its budget, what's loaded, evictions and
//     waits), the process's memory, the renderer's draws, triangles,
//     instancing, shadow map and pipelines, and a second column of the pools
//     and lists: what's used now, the most since the level was chosen, and the
//     size, yellow from 80% and red from 95%; above them (stagetimes) the
//     frame's render stages (PortRenderStage), each one's time on the main
//     thread, the render queue's thread and the GPU, and its draws, over the
//     last half second, the most expensive in yellow.
// Kept in sa.ini ([Display] PerfOverlay), chosen by Display > Other's
// Performance Overlay row, and cycled by [Bindings] PERF_OVERLAY's key (F9).
// The times are CTimer's performance counter; the renderer's
// figures come through the renderer set's PortRendererGetStats.
enum {
  PERF_OVERLAY_OFF,
  PERF_OVERLAY_SIMPLE,
  PERF_OVERLAY_DETAILED,
  NUM_PERF_OVERLAY_LEVELS,
};

#define PERF_OVERLAY_GRAPH_FRAMES 120 // the graph's frames
#define PERF_OVERLAY_SLOWEST_WINDOWS                                           \
  4 // the slowest frame of the last second: four of the text's windows

// the pools and lists the second column shows, in its order
enum ePerfOverlayRow {
  PERF_ROW_PEDS,
  PERF_ROW_VEHICLES,
  PERF_ROW_OBJECTS,
  PERF_ROW_BUILDINGS,
  PERF_ROW_DUMMIES,
  PERF_ROW_PTR_SINGLE,
  PERF_ROW_PTR_DOUBLE,
  PERF_ROW_ENTRY_INFO,
  PERF_ROW_COL_MODELS,
  PERF_ROW_TASKS,
  PERF_ROW_EVENTS,
  PERF_ROW_PED_INTELLIGENCE,
  PERF_ROW_VISIBLE,
  PERF_ROW_VISIBLE_LODS,
  PERF_ROW_INVISIBLE,
  PERF_ROW_ALPHA_ENTITIES,
  PERF_ROW_ALPHA_UNDERWATER,
  PERF_ROW_ALPHA_BOATS,
  PERF_ROW_ALPHA_DRAW_LAST,
  PERF_ROW_CORONAS,
  PERF_ROW_STORED_SHADOWS,
  PERF_ROW_STATIC_SHADOWS,
  PERF_ROW_PERMANENT_SHADOWS,
  PERF_ROW_POLY_BUNCHES,
  PERF_ROW_FX_PARTICLES,
  PERF_ROW_FX_MEMORY,
  PERF_ROW_EXPLOSIONS,
  PERF_ROW_FIRES,
  NUM_PERF_ROWS,
};

// a pool's or list's entries now, the most since the level was chosen, and
// its size
struct CPerfOverlayUse {
  int32 m_nUsed;
  int32 m_nPeak;
  int32 m_nSize;
};

// the frames since the text was last made (a window of REFRESH_MS)
struct CPerfOverlayWindow {
  int32 m_nFrames;
  float m_fWallMs, m_fFrameMs, m_fMainMs, m_fShadowCpuMs, m_fSlowestMs;
  int32 m_nMainFrames;
  PortRendererStats m_Stats; // the renderer's totals at its start
};

// the text's figures; a negative one is shown as "-": not measured
struct CPerfOverlayFigures {
  float m_fFps, m_fFrameMs, m_fSlowestMs, m_fMainMs, m_fRenderMs, m_fGpuMs;
  // the renderer's, a frame
  float m_fDraws, m_fTriangles, m_fInstancedDraws, m_fInstances;
  float m_fCasters, m_fShadowCpuMs, m_fShadowGpuMs;
  float m_fPipelinesPerSecond, m_fCacheHitPercent;
  const char *m_pRenderer;
};

// stagetimes: the render stages' figures, a frame's over the last half
// second; m_bRender, m_bGpu: the render queue's thread's and the GPU's are
// there (a renderer with that thread, one that can time the stages)
struct CPerfOverlayStages {
  float m_afCpuMs[PORT_NUM_STAGES], m_afRenderMs[PORT_NUM_STAGES],
      m_afGpuMs[PORT_NUM_STAGES], m_afDraws[PORT_NUM_STAGES];
  bool m_bRender, m_bGpu, m_bMade;
};

// the streaming's (CStreaming::GetStats, #6066): now, the count before, and
// a second's rates between them (negative before there are two)
struct CPerfOverlayStreaming {
  CStreamingStats m_Now, m_Before;
  float m_fSecondsBetween;
  bool m_bCounted;
  float m_fEvictionsPerSecond, m_fThrashPerSecond, m_fWaitsPerSecond,
      m_fWaitMsPerSecond;
};

class CPerfOverlay {
public:
  static int32 GetLevel();
  static void SetLevel(int32 level); // kept in sa.ini at once
  // the key ([Bindings] PERF_OVERLAY): read (F9, written, when sa.ini hasn't
  // the line) by LoadSavedControls, written back with the controls
  static void LoadBinding();
  static void WriteBinding();
  // Idle's: the frame's start, after CGame::Process (the key), around
  // CShadowMap::Update, the end of the main thread's work for the frame (before
  // the swap), and the overlay itself, the frame's last 2D during play
  static void BeginFrame();
  static void Process();
  static void BeginShadowMap();
  static void EndShadowMap();
  static void EndMainWork();
  static void Draw();

  // stagetimes: the frame enters a render stage (a PortRenderStage), while
  // the stages are timed (the detailed overlay, or the bench's hook), else
  // nothing but this test. SetStage's are the frame's own stages, in their
  // order; SetEntityStage's are inside a loop of them, for an entity that's
  // another stage's (a ped among the buildings, a vehicle in the see-through
  // list): back to the loop's own stage (the last SetStage's) with stage -1.
  // A frame's entity marks stop at PERF_OVERLAY_ENTITY_MARKS, but for the
  // ones back to the loop's stage, and its entities are then the loop's
  static bool StagesOn() { return ms_bStagesOn; }
  static void SetStage(int32 stage) {
    if (ms_bStagesOn)
      EnterStage(stage, true);
  }
  static void SetEntityStage(int32 stage) {
    if (ms_bStagesOn)
      EnterEntityStage(stage);
  }
  // the stage of an entity of a loop: the peds' and vehicles', or the loop's
  static int32 StageOfEntity(const CEntity *pEntity);
  // the bench's hook (port/linux/tools/scene-hook.patch): the stages timed
  // with the overlay off too, and the last frame's on the main thread (ms)
  // and its draws
  static void SetStagesWanted(bool wanted) { ms_bStagesForBench = wanted; }
  static void GetLastFrameStages(float *cpuMs, uint32 *draws);

private:
  static int8 ms_nLevel;            // sa.ini's, read once; -1 before
  static uint32 ms_aBindingKeys[2]; // the keyboard keys (Key:, Key2:)
  static uint32 ms_aBindingOrder[2];

  static float ms_afGraphMs[PERF_OVERLAY_GRAPH_FRAMES];
  static int32 ms_nGraphNext, ms_nGraphCount;
  static bool ms_bFrameTimed;
  static bool ms_bFrameStarted;      // a frame before this one was timed
  static uint32 ms_nMainCycles;      // this frame's work, to EndMainWork
  static uint64 ms_nMainWaitAtStart; // the renderer's total then
  static uint64 ms_nFrameStart, ms_nShadowStart; // the counter then
  static uint32 ms_nShadowCycles;

  static CPerfOverlayWindow ms_Window;
  static bool ms_bWindowStarted;
  static float ms_afSlowestOfWindow[PERF_OVERLAY_SLOWEST_WINDOWS];
  static int32 ms_nSlowestNext;
  static CPerfOverlayFigures ms_Figures;
  static bool ms_bFiguresMade;
  static CPerfOverlayUse ms_aRows[NUM_PERF_ROWS];
  static bool ms_bRowsCounted;
  static CPerfOverlayStreaming ms_Streaming;
  static PsMemoryInfo ms_Memory; // the process's (psGetMemoryInfo)
  static bool ms_bMemoryRead;
  static uint64 ms_nVideoUsed, ms_nVideoTotal; // the GPU's, 0 unknown

  // the panels and the graph's bars, drawn at once before the text
  static RwIm2DVertex ms_aQuadVertices[];
  static RwImVertexIndex ms_aQuadIndices[];
  static int32 ms_nNumQuads;
  // the text laid out without printing it: the panels' heights are the
  // columns' own, measured first (Draw)
  static bool ms_bMeasuring;

  // stagetimes: whether the stages are timed this frame, the bench's ask, the
  // stage the frame is in, its loop's (the last SetStage's), the counter and
  // the renderer's draws when it began, the marks made this frame (the
  // entities'), each stage's counter cycles and draws this frame and in the
  // last, and in the figures' window, its frames and the renderer's totals at
  // its start
  static bool ms_bStagesOn, ms_bStagesForBench;
  static int32 ms_nStage, ms_nLoopStage;
  static uint64 ms_nStageStart, ms_nStageDrawsStart;
  static int32 ms_nEntityMarks;
  static uint64 ms_anStageCycles[PORT_NUM_STAGES];
  static uint64 ms_anStageDraws[PORT_NUM_STAGES];
  static uint64 ms_anLastStageCycles[PORT_NUM_STAGES];
  static uint64 ms_anLastStageDraws[PORT_NUM_STAGES];
  static uint64 ms_anWindowStageCycles[PORT_NUM_STAGES];
  static uint64 ms_anWindowStageDraws[PORT_NUM_STAGES];
  static int32 ms_nStageWindowFrames;
  static float ms_fStageWindowMs;
  static PortRendererStats ms_StageWindowStats;
  static bool ms_bStageWindowStarted;
  static CPerfOverlayStages ms_Stages;

  static void EnterStage(int32 stage, bool loop);
  static void EnterEntityStage(int32 stage);
  static void EndStageFrame();
  static void MakeStageFigures();
  static void DrawStages(float left, float right, float &y);

  static float CyclesToMs(uint32 cycles);
  static void StartWindow();
  static void MakeFigures();
  static void CountRows();
  static void CountStreaming();
  static void AddQuad(float left, float top, float right, float bottom,
                      const CRGBA &colour);
  static void DrawQuads();
  static void Print(float x, float y, char *text, const CRGBA &colour,
                    bool right);
  static void Row(float left, float right, float &y, const char *key,
                  const char *ascii, const char *value, const CRGBA &colour);
  static void Heading(float left, float right, float &y, const char *key,
                      const char *value);
  static void DrawGraph(float left, float right, float top);
  static void DrawMain(float left, float right, float &y, bool detailed);
  static void DrawPools(float left, float right, float &y);

private:
  // PerfOverlay.cpp's helpers: the rows' figures and colours
  static uint64 Since(uint64 now, uint64 before);
  template <typename T> static void CountPool(CPerfOverlayUse &row, T &pool);
  static char *Gxt(const char *ascii, int32 slot);
  static void Ms(char *out, size_t size, float ms);
  static void Count(char *out, size_t size, float n);
  static void MB(char *out, size_t size, double mb);
  static const CRGBA &FrameColour(float ms);
  static const CRGBA &UseColour(int32 used, int32 size);
};
