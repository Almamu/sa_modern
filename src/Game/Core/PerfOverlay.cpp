#include "PerfOverlay.h"

// Not PC's (#6075): the performance overlay (PerfOverlay.h). docs/settings.md's
// PerfOverlay row says what each figure is.
//
// The times are CTimer's performance counter (GetPerformanceCycles). The
// frame's is from one BeginFrame to the next; the main thread's is from
// BeginFrame to the end of its work (EndMainWork, before the swap), less its
// waits on the render queue's thread in the frame. The render queue's thread's
// is the time it wasn't asleep or in the swap, and the GPU's is the renderer's
// timestamps, read a frame or more after they were written, never waited for
// (renderer_stats.h).
//
// The text is made four times a second (PERF_OVERLAY_REFRESH_MS), from the
// frames since the last time; the graph has every frame's time. The pools and
// lists are counted then too, and only at Detailed: some are counted by
// walking them.
//
// stagetimes: at Detailed (or for the bench's hook) the frame is cut into its
// render stages (PortRenderStage) at the places Main.cpp's Idle, RenderScene
// and RenderEffects, CRenderer's loops and CVisibilityPlugins' sorted lists
// call SetStage and SetEntityStage. Each stage's time on the main thread is
// the counter's time in it, so the stages add up to the frame; each mark is
// also the renderer's (PortRendererStageMark): the render queue's thread
// times its own stretches of the stage, and the renderer's GPU timestamps
// (renderer_stats.h) its stretches on the GPU, read a few frames later. The
// table is made twice a second (PERF_OVERLAY_STAGE_WINDOW_MS) from the frames
// since the last time. Off, a stage's call is one test of ms_bStagesOn.

#include <stdio.h>
#include <string.h>

#include "../Buildings/Building.h" // the pools' types, for their sizes
#include "../Collision/ColModel.h"
#include "../Effects/fxManager.h"
#include "../FrontEnd/Frontend.h"
#include "../Objects/CutsceneObject.h"
#include "../Peds/PedIntelligence.h"
#include "../Peds/copped.h"
#include "../Renderer/Coronas.h"
#include "../Renderer/ShadowMap.h"
#include "../Renderer/Shadows.h"
#include "../Renderer/font.h"
#include "../Renderer/sprite2d.h"
#include "../RwStuff/RenderState.h"
#include "../RwStuff/VisibilityPlugins.h"
#include "../Text/text.h"
#include "../Vehicles/Heli.h" // the vehicle pool's size on the 32-bit builds
#include "../Weapons/explosion.h"
#include "../skeleton/platform.h" // psGetMemoryInfo
#include "../skeleton/skeleton.h"
#include "Dummy.h"
#include "EntryInfoNode.h"
#include "Fire.h"
#include "Pools.h"
#include "PtrList.h"
#include "Renderer.h"
#include "Timer.h"
#include "UserSettings.h"
#include "controllerconfig.h"

// the text's refresh, in milliseconds
#define PERF_OVERLAY_REFRESH_MS 250.0f

// the panel's layout on PC's stretched 640 x 448 screen, from the right edge's
// middle (CSprite2d::SetHudAnchor), in the HUD's units: the margin from the
// screen's edge, the columns' widths and the gap between them, the numbers'
// columns of the second, a line's height, the text's scale, the graph's height
// and its top (50 ms), and the panel's middle, a little below the screen's
// (clear of the wanted stars above and the vehicle's name below)
#define PERF_OVERLAY_MARGIN 8.0f
#define PERF_OVERLAY_COLUMN_WIDTH 152.0f
#define PERF_OVERLAY_POOLS_WIDTH 190.0f
#define PERF_OVERLAY_NUMBER_WIDTH 34.0f
#define PERF_OVERLAY_COLUMN_GAP 6.0f
#define PERF_OVERLAY_PADDING 3.0f
#define PERF_OVERLAY_LINE_HEIGHT 7.0f
#define PERF_OVERLAY_TEXT_SCALE_X 0.2f
#define PERF_OVERLAY_TEXT_SCALE_Y 0.44f
#define PERF_OVERLAY_GRAPH_HEIGHT 22.0f
#define PERF_OVERLAY_GRAPH_TOP_MS 50.0f
#define PERF_OVERLAY_MIDDLE_Y 232.0f
// stagetimes: the stages' table's window, its numbers' columns, and the
// entity marks a frame (StageOfEntity's), below the renderers' room for the
// frame's marks (PORT_STAGE_MARKS) with some for the frame's own stages
#define PERF_OVERLAY_STAGE_WINDOW_MS 500.0f
#define PERF_OVERLAY_STAGE_NUMBER_WIDTH 27.0f
#define PERF_OVERLAY_ENTITY_MARKS (PORT_STAGE_MARKS - 64)
// the quads: the two panels, the graph's bars and its two lines
#define PERF_OVERLAY_MAX_QUADS (2 + PERF_OVERLAY_GRAPH_FRAMES + 2)

int8 CPerfOverlay::ms_nLevel = -1;
uint32 CPerfOverlay::ms_aBindingKeys[2] = {rsF9, USER_SETTINGS_KEY_NONE};
uint32 CPerfOverlay::ms_aBindingOrder[2] = {1, 0};
float CPerfOverlay::ms_afGraphMs[PERF_OVERLAY_GRAPH_FRAMES];
int32 CPerfOverlay::ms_nGraphNext;
int32 CPerfOverlay::ms_nGraphCount;
bool CPerfOverlay::ms_bFrameTimed;
bool CPerfOverlay::ms_bFrameStarted;
uint32 CPerfOverlay::ms_nMainCycles;
uint64 CPerfOverlay::ms_nMainWaitAtStart;
uint64 CPerfOverlay::ms_nShadowStart;
uint64 CPerfOverlay::ms_nFrameStart;
uint32 CPerfOverlay::ms_nShadowCycles;
CPerfOverlayWindow CPerfOverlay::ms_Window;
bool CPerfOverlay::ms_bWindowStarted;
float CPerfOverlay::ms_afSlowestOfWindow[PERF_OVERLAY_SLOWEST_WINDOWS];
int32 CPerfOverlay::ms_nSlowestNext;
CPerfOverlayFigures CPerfOverlay::ms_Figures;
bool CPerfOverlay::ms_bFiguresMade;
CPerfOverlayUse CPerfOverlay::ms_aRows[NUM_PERF_ROWS];
bool CPerfOverlay::ms_bRowsCounted;
CPerfOverlayStreaming CPerfOverlay::ms_Streaming;
PsMemoryInfo CPerfOverlay::ms_Memory;
uint64 CPerfOverlay::ms_nVideoUsed;
uint64 CPerfOverlay::ms_nVideoTotal;
bool CPerfOverlay::ms_bMemoryRead;
RwIm2DVertex CPerfOverlay::ms_aQuadVertices[PERF_OVERLAY_MAX_QUADS * 4];
RwImVertexIndex CPerfOverlay::ms_aQuadIndices[PERF_OVERLAY_MAX_QUADS * 6];
int32 CPerfOverlay::ms_nNumQuads;
bool CPerfOverlay::ms_bMeasuring;
bool CPerfOverlay::ms_bStagesOn;
bool CPerfOverlay::ms_bStagesForBench;
int32 CPerfOverlay::ms_nStage;
int32 CPerfOverlay::ms_nLoopStage;
uint64 CPerfOverlay::ms_nStageStart;
uint64 CPerfOverlay::ms_nStageDrawsStart;
int32 CPerfOverlay::ms_nEntityMarks;
uint64 CPerfOverlay::ms_anStageCycles[PORT_NUM_STAGES];
uint64 CPerfOverlay::ms_anStageDraws[PORT_NUM_STAGES];
uint64 CPerfOverlay::ms_anLastStageCycles[PORT_NUM_STAGES];
uint64 CPerfOverlay::ms_anLastStageDraws[PORT_NUM_STAGES];
uint64 CPerfOverlay::ms_anWindowStageCycles[PORT_NUM_STAGES];
uint64 CPerfOverlay::ms_anWindowStageDraws[PORT_NUM_STAGES];
int32 CPerfOverlay::ms_nStageWindowFrames;
float CPerfOverlay::ms_fStageWindowMs;
PortRendererStats CPerfOverlay::ms_StageWindowStats;
bool CPerfOverlay::ms_bStageWindowStarted;
CPerfOverlayStages CPerfOverlay::ms_Stages;

// sa.ini's values of [Display] PerfOverlay, the levels' order
const char *const LevelNames[NUM_PERF_OVERLAY_LEVELS] = {"off", "simple",
                                                         "detailed"};

// the rows' labels (sa_data_files' POV_ texts)
const char *const RowLabels[NUM_PERF_ROWS] = {
    "POV_PED", "POV_VEH", "POV_OBJ", "POV_BLD", "POV_DUM", "POV_PNS", "POV_PND",
    "POV_EIN", "POV_CLM", "POV_TSK", "POV_EVT", "POV_PIN", "POV_VIS", "POV_VLD",
    "POV_INV", "POV_AEN", "POV_AUW", "POV_ABT", "POV_ADL", "POV_COR", "POV_SST",
    "POV_STS", "POV_PSH", "POV_PBN", "POV_FXP", "POV_FXM", "POV_EXP", "POV_FIR",
};

// stagetimes: the stages' labels (sa_data_files' POV_G texts),
// PortRenderStage's order
const char *const StageLabels[PORT_NUM_STAGES] = {
    "POV_GUP", "POV_GSM", "POV_GSK", "POV_GWD", "POV_GLD", "POV_GPV", "POV_GAL",
    "POV_GWT", "POV_GSH", "POV_GFX", "POV_GPO", "POV_GHD", "POV_GOV", "POV_GPR",
};

const CRGBA PanelColour(0, 0, 0, 150);
const CRGBA LabelColour(190, 190, 190, 255);
const CRGBA ValueColour(255, 255, 255, 255);
const CRGBA HeadingColour(255, 190, 70, 255);
const CRGBA WarnColour(255, 220, 60, 255);
const CRGBA FullColour(255, 80, 60, 255);
const CRGBA GoodColour(90, 210, 90, 255);

// a difference of two of the renderer's totals; 0 if it went back (a torn
// read of a 64-bit total on a 32-bit build)
uint64 CPerfOverlay::Since(uint64 now, uint64 before) {
  return now >= before ? now - before : 0;
}

template <typename T>
void CPerfOverlay::CountPool(CPerfOverlayUse &row, T &pool) {
  row.m_nUsed = pool.GetNoOfUsedSpaces();
  row.m_nSize = pool.GetSize();
}

// an ASCII string as the font's text, in one of two buffers: a line prints
// two at most (its label and its value)
char *CPerfOverlay::Gxt(const char *ascii, int32 slot) {
  static char buffers[2][128];
  AsciiToGxtChar(ascii, buffers[slot]);
  return buffers[slot];
}

// a figure in milliseconds, or "-"
void CPerfOverlay::Ms(char *out, size_t size, float ms) {
  if (ms < 0.0f)
    snprintf(out, size, "-");
  else
    snprintf(out, size, "%.1f ms", ms);
}

// a count of a frame: whole, or in thousands or millions
void CPerfOverlay::Count(char *out, size_t size, float n) {
  if (n >= 1e6f)
    snprintf(out, size, "%.2f M", n / 1e6f);
  else if (n >= 1e4f)
    snprintf(out, size, "%.1f K", n / 1e3f);
  else
    snprintf(out, size, "%.0f", n);
}

void CPerfOverlay::MB(char *out, size_t size, double mb) {
  if (mb < 0.0)
    snprintf(out, size, "-");
  else if (mb >= 1024.0)
    snprintf(out, size, "%.2f GB", mb / 1024.0);
  else
    snprintf(out, size, "%.0f MB", mb);
}

// a frame's colour by its time: 60 fps and faster, 30 and faster, slower
const CRGBA &CPerfOverlay::FrameColour(float ms) {
  return ms <= 1000.0f / 59.0f   ? GoodColour
         : ms <= 1000.0f / 29.0f ? WarnColour
                                 : FullColour;
}

// a use's colour: yellow from 80% of its size, red from 95% (or full)
const CRGBA &CPerfOverlay::UseColour(int32 used, int32 size) {
  return size && used * 100 >= size * 95   ? FullColour
         : size && used * 100 >= size * 80 ? WarnColour
                                           : ValueColour;
}

float CPerfOverlay::CyclesToMs(uint32 cycles) {
  return (float)cycles / (float)CTimer::GetCyclesPerMillisecond();
}

void CPerfOverlay::Print(float x, float y, char *text, const CRGBA &colour,
                         bool right) {
  if (ms_bMeasuring)
    return;
  CFont::SetOrientation(right ? FO_RIGHT : FO_LEFT);
  CFont::SetColor(colour);
  CFont::PrintString(x, y, text);
}

// a label (a GXT text's key, or ASCII text where key is null) at the column's
// left and its value at its right
void CPerfOverlay::Row(float left, float right, float &y, const char *key,
                       const char *ascii, const char *value,
                       const CRGBA &colour) {
  if (!ms_bMeasuring) {
    Print(left, y, key ? TheText.Get(key) : Gxt(ascii, 0), LabelColour, false);
    if (value)
      Print(right, y, Gxt(value, 1), colour, true);
  }
  y += SCALE_HUD_Y(PERF_OVERLAY_LINE_HEIGHT);
}

void CPerfOverlay::Heading(float left, float right, float &y, const char *key,
                           const char *value) {
  y += SCALE_HUD_Y(PERF_OVERLAY_LINE_HEIGHT * 0.3f);
  if (!ms_bMeasuring) {
    Print(left, y, TheText.Get(key), HeadingColour, false);
    if (value)
      Print(right, y, Gxt(value, 1), HeadingColour, true);
  }
  y += SCALE_HUD_Y(PERF_OVERLAY_LINE_HEIGHT);
}

int32 CPerfOverlay::GetLevel() {
  if (ms_nLevel < 0) {
    char value[32];
    ms_nLevel = PERF_OVERLAY_OFF;
    memset(value, 0, sizeof(value));
    if (!CUserSettings::GetNamed("PerfOverlay", value, sizeof(value) - 1))
      CUserSettings::SetNamed("PerfOverlay", LevelNames[PERF_OVERLAY_OFF]);
    else {
      bool known = false;
      for (int32 i = 0; i < NUM_PERF_OVERLAY_LEVELS; i++) {
        if (stricmp(value, LevelNames[i]) == 0) {
          ms_nLevel = (int8)i;
          known = true;
        }
      }
      if (!known) {
        fprintf(stderr,
                "sa.ini: [Display] PerfOverlay=%s isn't off, simple or "
                "detailed; the default is used\n",
                value);
        CUserSettings::SetNamed("PerfOverlay", LevelNames[PERF_OVERLAY_OFF]);
      }
    }
  }
  return ms_nLevel;
}

void CPerfOverlay::SetLevel(int32 level) {
  if (level < 0 || level >= NUM_PERF_OVERLAY_LEVELS)
    level = PERF_OVERLAY_OFF;
  if (level != GetLevel()) {
    // the peaks are the most since this level was chosen; the figures start
    // again
    ms_bRowsCounted = false;
    ms_bFiguresMade = false;
    ms_bWindowStarted = false;
    ms_Streaming.m_bCounted = false;
    ms_nGraphCount = 0;
  }
  ms_nLevel = (int8)level;
  CUserSettings::SetNamed("PerfOverlay", LevelNames[level]);
}

void CPerfOverlay::LoadBinding() {
  std::string text, error;
  if (!CUserSettings::Get("Bindings", "PERF_OVERLAY", &text)) {
    WriteBinding(); // F9
    return;
  }
  unsigned initiator[USER_SETTINGS_NUM_WAYS], order[USER_SETTINGS_NUM_WAYS];
  if (!CUserSettings::ParseBindings(text.c_str(), initiator, order, &error)) {
    fprintf(stderr, "sa.ini: [Bindings] PERF_OVERLAY=%s: %s; F9 is used\n",
            text.c_str(), error.c_str());
    return;
  }
  // the keys only: the mouse's and the pad's buttons are the game's
  for (int32 i = 0; i < 2; i++) {
    ms_aBindingKeys[i] = initiator[KEYBOARD + i];
    ms_aBindingOrder[i] = order[KEYBOARD + i];
  }
}

void CPerfOverlay::WriteBinding() {
  unsigned initiator[USER_SETTINGS_NUM_WAYS] = {ms_aBindingKeys[0],
                                                ms_aBindingKeys[1], 0, 0};
  unsigned order[USER_SETTINGS_NUM_WAYS] = {ms_aBindingOrder[0],
                                            ms_aBindingOrder[1], 0, 0};
  CUserSettings::Set("Bindings", "PERF_OVERLAY",
                     CUserSettings::FormatBindings(initiator, order));
}

void CPerfOverlay::StartWindow() {
  ms_Window.m_nFrames = 0;
  ms_Window.m_fWallMs = ms_Window.m_fFrameMs = ms_Window.m_fMainMs = 0.0f;
  ms_Window.m_fShadowCpuMs = ms_Window.m_fSlowestMs = 0.0f;
  ms_Window.m_nMainFrames = 0;
  PortRendererGetStats(&ms_Window.m_Stats);
}

void CPerfOverlay::BeginFrame() {
  const int32 level = GetLevel();
  // stagetimes: the stages at Detailed, or for the bench's hook
  const bool stages = level == PERF_OVERLAY_DETAILED || ms_bStagesForBench;
  // told every frame: the render queue made again (a new device) starts
  // without it
  PortRendererStatsWanted(stages ? 2 : level != PERF_OVERLAY_OFF ? 1 : 0);
  if (stages) {
    if (ms_bStagesOn)
      EndStageFrame(); // the last frame's
    else {
      // from this frame: the update's stage begins
      ms_nStage = ms_nLoopStage = PORT_STAGE_UPDATE;
      ms_nStageStart = CTimer::GetPerformanceCycles();
      ms_nStageDrawsStart = PortRendererStageMark(PORT_STAGE_UPDATE);
      ms_nEntityMarks = 0;
      memset(ms_anStageCycles, 0, sizeof(ms_anStageCycles));
      memset(ms_anStageDraws, 0, sizeof(ms_anStageDraws));
      ms_bStageWindowStarted = false;
    }
    if (!ms_bStageWindowStarted ||
        ms_fStageWindowMs >= PERF_OVERLAY_STAGE_WINDOW_MS) {
      if (ms_bStageWindowStarted && level == PERF_OVERLAY_DETAILED)
        MakeStageFigures();
      ms_bStageWindowStarted = true;
      ms_nStageWindowFrames = 0;
      ms_fStageWindowMs = 0.0f;
      memset(ms_anWindowStageCycles, 0, sizeof(ms_anWindowStageCycles));
      memset(ms_anWindowStageDraws, 0, sizeof(ms_anWindowStageDraws));
      PortRendererGetStats(&ms_StageWindowStats);
    }
  } else
    ms_Stages.m_bMade = false;
  ms_bStagesOn = stages;
  ms_bFrameTimed = level != PERF_OVERLAY_OFF;
  if (!ms_bFrameTimed) {
    ms_bFrameStarted = false;
    return;
  }
  // the performance counter since the last frame's start
  const uint64 now = CTimer::GetPerformanceCycles();
  const float ms = CyclesToMs((uint32)(now - ms_nFrameStart));
  if (ms_bFrameStarted && ms_bWindowStarted) {
    ms_afGraphMs[ms_nGraphNext] = ms;
    ms_nGraphNext = (ms_nGraphNext + 1) % PERF_OVERLAY_GRAPH_FRAMES;
    if (ms_nGraphCount < PERF_OVERLAY_GRAPH_FRAMES)
      ms_nGraphCount++;
    ms_Window.m_nFrames++;
    ms_Window.m_fWallMs += ms;
    ms_Window.m_fFrameMs += ms;
    if (ms > ms_Window.m_fSlowestMs)
      ms_Window.m_fSlowestMs = ms;
    if (ms_nMainCycles) {
      ms_Window.m_fMainMs += CyclesToMs(ms_nMainCycles);
      ms_Window.m_nMainFrames++;
    }
    ms_Window.m_fShadowCpuMs += CyclesToMs(ms_nShadowCycles);
  }
  ms_nMainCycles = 0;
  ms_nShadowCycles = 0;
  ms_bFrameStarted = true;
  ms_nFrameStart = now;
  if (!ms_bWindowStarted) {
    ms_bWindowStarted = true;
    StartWindow();
  } else if (ms_Window.m_nFrames &&
             ms_Window.m_fWallMs >= PERF_OVERLAY_REFRESH_MS) {
    MakeFigures();
    // the GPU's memory: the renderer's (renderer_stats.h), four times a second
    unsigned long long videoUsed, videoTotal;
    PortRendererGetVideoMemory(&videoUsed, &videoTotal);
    ms_nVideoUsed = videoUsed;
    ms_nVideoTotal = videoTotal;
    if (level == PERF_OVERLAY_DETAILED) {
      CountRows();
      CountStreaming();
      // the process's memory: the platform layer's
      ms_bMemoryRead = psGetMemoryInfo(&ms_Memory) != FALSE;
    }
    StartWindow();
  }
  PortRendererStats stats;
  PortRendererGetStats(&stats);
  ms_nMainWaitAtStart = stats.mainWaitNs;
}

void CPerfOverlay::Process() {
  // the key, during play (the menus take the keyboard)
  if (FrontEndMenuManager.m_bMenuActive)
    return;
  for (int32 i = 0; i < 2; i++) {
    if (ms_aBindingKeys[i] != USER_SETTINGS_KEY_NONE &&
        ControlsManager.GetIsKeyboardKeyJustDown(
            (RsKeyCodes)ms_aBindingKeys[i])) {
      SetLevel((GetLevel() + 1) % NUM_PERF_OVERLAY_LEVELS);
      break;
    }
  }
}

void CPerfOverlay::BeginShadowMap() {
  SetStage(PORT_STAGE_SHADOW_MAP); // stagetimes
  if (ms_bFrameTimed)
    ms_nShadowStart = CTimer::GetPerformanceCycles();
}

void CPerfOverlay::EndShadowMap() {
  if (ms_bFrameTimed)
    ms_nShadowCycles +=
        (uint32)(CTimer::GetPerformanceCycles() - ms_nShadowStart);
  // stagetimes: the mirror's reflection, drawn next, is the world's
  SetStage(PORT_STAGE_WORLD);
}

// ---- stagetimes: the render stages ----

// the stretch since the last mark is the stage it entered; loop: a stage of
// the frame's own (SetStage), the one SetEntityStage goes back to
void CPerfOverlay::EnterStage(int32 stage, bool loop) {
  if (stage < 0 || stage >= PORT_NUM_STAGES)
    return;
  if (loop)
    ms_nLoopStage = stage;
  if (stage == ms_nStage)
    return;
  const uint64 now = CTimer::GetPerformanceCycles();
  const uint64 draws = PortRendererStageMark(stage);
  ms_anStageCycles[ms_nStage] += now - ms_nStageStart;
  ms_anStageDraws[ms_nStage] += Since(draws, ms_nStageDrawsStart);
  ms_nStage = stage;
  ms_nStageStart = now;
  ms_nStageDrawsStart = draws;
}

void CPerfOverlay::EnterEntityStage(int32 stage) {
  if (stage < 0)
    stage = ms_nLoopStage;
  if (stage == ms_nStage)
    return;
  // past the frame's room, the entities stay in the loop's stage (the way
  // back to it is always marked)
  if (stage != ms_nLoopStage && ms_nEntityMarks >= PERF_OVERLAY_ENTITY_MARKS)
    return;
  ms_nEntityMarks++;
  EnterStage(stage, false);
}

int32 CPerfOverlay::StageOfEntity(const CEntity *pEntity) {
  return pEntity->GetIsTypePed() || pEntity->GetIsTypeVehicle()
             ? PORT_STAGE_PEDS_VEHICLES
             : -1;
}

// the last frame's stages closed (its present ends here) and added to the
// window's; this frame's update begins
void CPerfOverlay::EndStageFrame() {
  if (ms_nStage != PORT_STAGE_UPDATE)
    EnterStage(PORT_STAGE_UPDATE, true);
  else {
    // a frame that ended in the update (a loading screen's): its stretch closed
    // here all the same, the renderer's mark of the same stage harmless
    const uint64 now = CTimer::GetPerformanceCycles();
    const uint64 draws = PortRendererStageMark(PORT_STAGE_UPDATE);
    ms_anStageCycles[ms_nStage] += now - ms_nStageStart;
    ms_anStageDraws[ms_nStage] += Since(draws, ms_nStageDrawsStart);
    ms_nStageStart = now;
    ms_nStageDrawsStart = draws;
    ms_nLoopStage = PORT_STAGE_UPDATE;
  }
  uint64 cycles = 0;
  for (int32 i = 0; i < PORT_NUM_STAGES; i++) {
    ms_anLastStageCycles[i] = ms_anStageCycles[i];
    ms_anLastStageDraws[i] = ms_anStageDraws[i];
    ms_anWindowStageCycles[i] += ms_anStageCycles[i];
    ms_anWindowStageDraws[i] += ms_anStageDraws[i];
    cycles += ms_anStageCycles[i];
  }
  memset(ms_anStageCycles, 0, sizeof(ms_anStageCycles));
  memset(ms_anStageDraws, 0, sizeof(ms_anStageDraws));
  ms_nEntityMarks = 0;
  ms_nStageWindowFrames++;
  ms_fStageWindowMs +=
      (float)((double)cycles / (double)CTimer::GetCyclesPerMillisecond());
}

void CPerfOverlay::GetLastFrameStages(float *cpuMs, uint32 *draws) {
  for (int32 i = 0; i < PORT_NUM_STAGES; i++) {
    cpuMs[i] = (float)((double)ms_anLastStageCycles[i] /
                       (double)CTimer::GetCyclesPerMillisecond());
    draws[i] = (uint32)ms_anLastStageDraws[i];
  }
}

// the window's stages into the table's: a frame's, on average. The GPU's are
// of the frames it timed in the window (a few frames late, the same number)
void CPerfOverlay::MakeStageFigures() {
  const int32 frames = ms_nStageWindowFrames;
  if (frames <= 0)
    return;
  PortRendererStats stats;
  PortRendererGetStats(&stats);
  const PortRendererStats &before = ms_StageWindowStats;
  CPerfOverlayStages &st = ms_Stages;
  const unsigned gpuFrames = stats.gpuStageFrames - before.gpuStageFrames;
  st.m_bRender = stats.hasRenderThread != 0;
  st.m_bGpu = stats.gpuStageFrames != 0;
  for (int32 i = 0; i < PORT_NUM_STAGES; i++) {
    st.m_afCpuMs[i] =
        (float)((double)ms_anWindowStageCycles[i] /
                (double)CTimer::GetCyclesPerMillisecond() / frames);
    st.m_afDraws[i] = (float)ms_anWindowStageDraws[i] / frames;
    st.m_afRenderMs[i] =
        (float)(Since(stats.renderStageNs[i], before.renderStageNs[i]) / 1e6 /
                frames);
    st.m_afGpuMs[i] =
        gpuFrames ? (float)(Since(stats.gpuStageNs[i], before.gpuStageNs[i]) /
                            1e6 / gpuFrames)
                  : -1.0f;
  }
  st.m_bMade = true;
}

// the table: a stage a line, CPU (the main thread), RT (the render queue's
// thread, where there's one), GPU (where the renderer times the stages) and
// the draws; the most expensive render stage (not the update, which is the
// game's own work, nor the present's wait) in yellow, and
// the frame's totals under them
void CPerfOverlay::DrawStages(float left, float right, float &y) {
  const CPerfOverlayStages &st = ms_Stages;
  Heading(left, right, y, "POV_STG", nullptr);
  const float width = SCALE_HUD_X(PERF_OVERLAY_STAGE_NUMBER_WIDTH);
  // the columns' right edges, from the right: the draws, the GPU, RT, CPU
  const float drawsX = right;
  const float gpuX = st.m_bGpu ? drawsX - width : drawsX;
  const float renderX = st.m_bRender ? gpuX - width : gpuX;
  const float cpuX = renderX - width;
  Print(cpuX, y, Gxt("CPU", 0), LabelColour, true);
  if (st.m_bRender)
    Print(renderX, y, Gxt("RT", 0), LabelColour, true);
  if (st.m_bGpu)
    Print(gpuX, y, Gxt("GPU", 0), LabelColour, true);
  Print(drawsX, y, TheText.Get("POV_SDR"), LabelColour, true);
  y += SCALE_HUD_Y(PERF_OVERLAY_LINE_HEIGHT);

  int32 worst = -1;
  float worstMs = 0.0f, total[3] = {0.0f, 0.0f, 0.0f}, totalDraws = 0.0f;
  for (int32 i = 0; i < PORT_NUM_STAGES; i++) {
    float ms = st.m_afCpuMs[i];
    if (st.m_bRender && st.m_afRenderMs[i] > ms)
      ms = st.m_afRenderMs[i];
    if (st.m_bGpu && st.m_afGpuMs[i] > ms)
      ms = st.m_afGpuMs[i];
    if (i != PORT_STAGE_UPDATE && i != PORT_STAGE_PRESENT && ms > worstMs) {
      worstMs = ms;
      worst = i;
    }
  }
  char text[32];
  for (int32 i = 0; i <= PORT_NUM_STAGES; i++) {
    // the last line: the frame's (the stages' sums)
    const bool sum = i == PORT_NUM_STAGES;
    const CRGBA &colour = i == worst ? WarnColour : ValueColour;
    const float cpu = sum ? total[0] : st.m_afCpuMs[i];
    const float render = sum ? total[1] : st.m_afRenderMs[i];
    const float gpu = sum ? total[2] : st.m_afGpuMs[i];
    const float draws = sum ? totalDraws : st.m_afDraws[i];
    Print(left, y, TheText.Get(sum ? "POV_FRM" : StageLabels[i]),
          i == worst ? WarnColour : LabelColour, false);
    snprintf(text, sizeof(text), "%.2f", cpu);
    Print(cpuX, y, Gxt(text, 0), colour, true);
    if (st.m_bRender) {
      snprintf(text, sizeof(text), "%.2f", render);
      Print(renderX, y, Gxt(text, 0), colour, true);
    }
    if (st.m_bGpu) {
      if (gpu < 0.0f)
        snprintf(text, sizeof(text), "-");
      else
        snprintf(text, sizeof(text), "%.2f", gpu);
      Print(gpuX, y, Gxt(text, 0), colour, true);
    }
    Count(text, sizeof(text), draws);
    Print(drawsX, y, Gxt(text, 0), colour, true);
    if (!sum) {
      total[0] += cpu;
      total[1] += render;
      total[2] += gpu > 0.0f ? gpu : 0.0f;
      totalDraws += draws;
    }
    y += SCALE_HUD_Y(PERF_OVERLAY_LINE_HEIGHT);
  }
}

void CPerfOverlay::EndMainWork() {
  SetStage(PORT_STAGE_PRESENT); // stagetimes: the swap and the frame's wait
  if (!ms_bFrameTimed || !ms_bFrameStarted)
    return;
  PortRendererStats stats;
  PortRendererGetStats(&stats);
  // the frame's cycles since its start, less the waits on the render queue's
  // thread (nanoseconds)
  const uint32 busy = (uint32)(CTimer::GetPerformanceCycles() - ms_nFrameStart);
  const uint32 waited = (uint32)(Since(stats.mainWaitNs, ms_nMainWaitAtStart) *
                                 CTimer::GetCyclesPerMillisecond() / 1000000);
  ms_nMainCycles = busy > waited ? busy - waited : 1;
}

// the window's figures into the text's
void CPerfOverlay::MakeFigures() {
  PortRendererStats stats;
  PortRendererGetStats(&stats);
  const PortRendererStats &before = ms_Window.m_Stats;
  const int32 frames = ms_Window.m_nFrames;
  const float wallMs = ms_Window.m_fWallMs;
  CPerfOverlayFigures &f = ms_Figures;
  f.m_pRenderer = stats.renderer;
  f.m_fFps = wallMs > 0.0f ? frames * 1000.0f / wallMs : 0.0f;
  f.m_fFrameMs = ms_Window.m_fFrameMs / frames;
  ms_afSlowestOfWindow[ms_nSlowestNext] = ms_Window.m_fSlowestMs;
  ms_nSlowestNext = (ms_nSlowestNext + 1) % PERF_OVERLAY_SLOWEST_WINDOWS;
  f.m_fSlowestMs = 0.0f;
  for (int32 i = 0; i < PERF_OVERLAY_SLOWEST_WINDOWS; i++)
    if (ms_afSlowestOfWindow[i] > f.m_fSlowestMs)
      f.m_fSlowestMs = ms_afSlowestOfWindow[i];
  f.m_fMainMs = ms_Window.m_nMainFrames
                    ? ms_Window.m_fMainMs / ms_Window.m_nMainFrames
                    : -1.0f;
  if (stats.hasRenderThread) {
    const float asleep =
        (float)((Since(stats.renderIdleNs, before.renderIdleNs) +
                 Since(stats.renderSwapNs, before.renderSwapNs)) /
                1e6);
    f.m_fRenderMs = (wallMs > asleep ? wallMs - asleep : 0.0f) / frames;
  } else
    f.m_fRenderMs = -1.0f;
  if (stats.gpuFrames && stats.gpuFrames != before.gpuFrames)
    f.m_fGpuMs = (float)(stats.gpuFrameNs / 1e6);
  else if (!stats.gpuFrames || !ms_bFiguresMade)
    f.m_fGpuMs = -1.0f;
  f.m_fDraws = (float)Since(stats.draws, before.draws) / frames;
  f.m_fTriangles = (float)Since(stats.triangles, before.triangles) / frames;
  f.m_fInstancedDraws =
      (float)Since(stats.instancedDraws, before.instancedDraws) / frames;
  f.m_fInstances = (float)Since(stats.instances, before.instances) / frames;
  f.m_fCasters = (float)CShadowMap::GetNumCasters();
  f.m_fShadowCpuMs =
      CShadowMap::IsOn() ? ms_Window.m_fShadowCpuMs / frames : -1.0f;
  f.m_fShadowGpuMs = CShadowMap::IsOn() && stats.gpuShadowFrames
                         ? (float)(stats.gpuShadowNs / 1e6)
                         : -1.0f;
  if (stats.hasPipelines) {
    const uint64 lookups = Since(stats.pipelineLookups, before.pipelineLookups);
    const uint64 misses = Since(stats.pipelineMisses, before.pipelineMisses);
    f.m_fPipelinesPerSecond =
        wallMs > 0.0f ? (float)(misses * 1000.0 / wallMs) : 0.0f;
    f.m_fCacheHitPercent =
        lookups ? (float)(100.0 * (lookups - misses) / lookups) : 100.0f;
  } else
    f.m_fPipelinesPerSecond = f.m_fCacheHitPercent = -1.0f;
  ms_bFiguresMade = true;
}

void CPerfOverlay::CountRows() {
  CPerfOverlayUse *rows = ms_aRows;
  CountPool(rows[PERF_ROW_PEDS], CPools::GetPedPool());
  CountPool(rows[PERF_ROW_VEHICLES], CPools::GetVehiclePool());
  CountPool(rows[PERF_ROW_OBJECTS], CPools::GetObjectPool());
  CountPool(rows[PERF_ROW_BUILDINGS], CPools::GetBuildingPool());
  CountPool(rows[PERF_ROW_DUMMIES], CPools::GetDummyPool());
  CountPool(rows[PERF_ROW_PTR_SINGLE], CPools::GetPtrNodeSingleLinkPool());
  CountPool(rows[PERF_ROW_PTR_DOUBLE], CPools::GetPtrNodeDoubleLinkPool());
  CountPool(rows[PERF_ROW_ENTRY_INFO], CPools::GetEntryInfoNodePool());
  CountPool(rows[PERF_ROW_COL_MODELS], CPools::GetColModelPool());
  CountPool(rows[PERF_ROW_TASKS], CPools::GetTaskPool());
  CountPool(rows[PERF_ROW_EVENTS], CPools::GetEventPool());
  CountPool(rows[PERF_ROW_PED_INTELLIGENCE], CPools::GetPedIntelligencePool());
  rows[PERF_ROW_VISIBLE].m_nUsed = CRenderer::GetNoOfVisibleEntities();
  rows[PERF_ROW_VISIBLE].m_nSize = MAX_VISIBLE_ENTITY_PTRS;
  rows[PERF_ROW_VISIBLE_LODS].m_nUsed = CRenderer::GetNoOfVisibleLods();
  rows[PERF_ROW_VISIBLE_LODS].m_nSize = MAX_VISIBLE_LOD_PTRS;
  rows[PERF_ROW_INVISIBLE].m_nUsed = CRenderer::GetNoOfInVisibleEntities();
  rows[PERF_ROW_INVISIBLE].m_nSize = MAX_INVISIBLE_ENTITY_PTRS;
  const int32 alphaRows[CVisibilityPlugins::NUM_ALPHA_LISTS] = {
      PERF_ROW_ALPHA_ENTITIES, PERF_ROW_ALPHA_UNDERWATER, PERF_ROW_ALPHA_BOATS,
      PERF_ROW_ALPHA_DRAW_LAST};
  for (int32 i = 0; i < CVisibilityPlugins::NUM_ALPHA_LISTS; i++)
    CVisibilityPlugins::GetAlphaListUse(i, &rows[alphaRows[i]].m_nUsed,
                                        &rows[alphaRows[i]].m_nSize);
  rows[PERF_ROW_CORONAS].m_nUsed = CCoronas::NumCoronas;
  rows[PERF_ROW_CORONAS].m_nSize = MAX_NUM_CORONAS;
  rows[PERF_ROW_STORED_SHADOWS].m_nUsed = CShadows::GetNumStoredLastFrame();
  rows[PERF_ROW_STORED_SHADOWS].m_nSize = MAX_STORED_SHADOWS;
  rows[PERF_ROW_STATIC_SHADOWS].m_nUsed = CShadows::GetNumStaticShadows();
  rows[PERF_ROW_STATIC_SHADOWS].m_nSize = MAX_STATIC_SHADOWS;
  rows[PERF_ROW_PERMANENT_SHADOWS].m_nUsed = CShadows::GetNumPermanentShadows();
  rows[PERF_ROW_PERMANENT_SHADOWS].m_nSize = MAX_PERMANENT_SHADOWS;
  rows[PERF_ROW_POLY_BUNCHES].m_nUsed = CShadows::GetNumPolyBunchesUsed();
  rows[PERF_ROW_POLY_BUNCHES].m_nSize = MAX_POLYBUNCHES;
  // #6063: the blocks taken so far (FX_MAX_EMITTER_PARTICLES at most)
  rows[PERF_ROW_FX_PARTICLES].m_nUsed =
      g_fxMan.GetNumParticles() - g_fxMan.GetNumFreeParticles();
  rows[PERF_ROW_FX_PARTICLES].m_nSize = g_fxMan.GetNumParticles();
  // in KB
  rows[PERF_ROW_FX_MEMORY].m_nUsed =
      (int32)(g_fxMan.m_fxMemPool.GetUsed() / 1024);
  rows[PERF_ROW_FX_MEMORY].m_nSize =
      (int32)(g_fxMan.m_fxMemPool.GetSize() / 1024);
  rows[PERF_ROW_EXPLOSIONS].m_nUsed = CExplosion::GetNumActive();
  rows[PERF_ROW_EXPLOSIONS].m_nSize = MAX_EXPLOSIONS;
  rows[PERF_ROW_FIRES].m_nUsed = gFireManager.GetNumOfFires();
  rows[PERF_ROW_FIRES].m_nSize = MAX_NUM_FIRES;
  for (int32 i = 0; i < NUM_PERF_ROWS; i++) {
    if (!ms_bRowsCounted || rows[i].m_nUsed > rows[i].m_nPeak)
      rows[i].m_nPeak = rows[i].m_nUsed;
  }
  ms_bRowsCounted = true;
}

// the streaming's figures, and its rates since the last count (the window's
// length between them)
void CPerfOverlay::CountStreaming() {
  CPerfOverlayStreaming &st = ms_Streaming;
  st.m_Before = st.m_Now;
  CStreaming::GetStats(&st.m_Now);
  const float seconds = ms_Window.m_fWallMs / 1000.0f;
  if (st.m_bCounted && seconds > 0.0f) {
    st.m_fEvictionsPerSecond = (float)Since(st.m_Now.m_nEvictionsTotal,
                                            st.m_Before.m_nEvictionsTotal) /
                               seconds;
    st.m_fThrashPerSecond =
        (float)Since(st.m_Now.m_nThrashTotal, st.m_Before.m_nThrashTotal) /
        seconds;
    st.m_fWaitsPerSecond =
        (float)Since(st.m_Now.m_nWaitsTotal, st.m_Before.m_nWaitsTotal) /
        seconds;
    st.m_fWaitMsPerSecond =
        (float)(Since(st.m_Now.m_nWaitNsTotal, st.m_Before.m_nWaitNsTotal) /
                1e6) /
        seconds;
  } else
    st.m_fEvictionsPerSecond = st.m_fThrashPerSecond = st.m_fWaitsPerSecond =
        st.m_fWaitMsPerSecond = -1.0f;
  st.m_bCounted = true;
}

// a rectangle in screen pixels (inside the HUD's transform)
void CPerfOverlay::AddQuad(float left, float top, float right, float bottom,
                           const CRGBA &colour) {
  if (ms_nNumQuads >= PERF_OVERLAY_MAX_QUADS)
    return;
  const float x[4] = {left, right, right, left};
  const float y[4] = {bottom, bottom, top, top};
  RwIm2DVertex *v = &ms_aQuadVertices[ms_nNumQuads * 4];
  for (int32 i = 0; i < 4; i++) {
    RwIm2DVertexSetScreenX(&v[i], CSprite2d::ScreenX(x[i]));
    RwIm2DVertexSetScreenY(&v[i], CSprite2d::ScreenY(y[i]));
    RwIm2DVertexSetScreenZ(&v[i], CSprite2d::NearScreenZ);
    RwIm2DVertexSetRecipCameraZ(&v[i], CSprite2d::RecipNearClip);
    RwIm2DVertexSetU(&v[i], 0.0f, CSprite2d::RecipNearClip);
    RwIm2DVertexSetV(&v[i], 0.0f, CSprite2d::RecipNearClip);
    RwIm2DVertexSetIntRGBA(&v[i], colour.red, colour.green, colour.blue,
                           colour.alpha);
  }
  CSprite2d::AddTrilistIndices(&ms_aQuadIndices[ms_nNumQuads * 6],
                               (RwImVertexIndex)(ms_nNumQuads * 4));
  ms_nNumQuads++;
}

void CPerfOverlay::DrawQuads() {
  if (!ms_nNumQuads)
    return;
  RwRenderStateSet(rwRENDERSTATETEXTURERASTER, nullptr);
  RwRenderStateSetValue(rwRENDERSTATEVERTEXALPHAENABLE, TRUE);
  RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, ms_aQuadVertices,
                               ms_nNumQuads * 4, ms_aQuadIndices,
                               ms_nNumQuads * 6);
  RwRenderStateSetValue(rwRENDERSTATEVERTEXALPHAENABLE, FALSE);
  ms_nNumQuads = 0;
}

void CPerfOverlay::DrawGraph(float left, float right, float top) {
  const float bottom = top + SCALE_HUD_Y(PERF_OVERLAY_GRAPH_HEIGHT);
  const float width = (right - left) / PERF_OVERLAY_GRAPH_FRAMES;
  const float scale =
      SCALE_HUD_Y(PERF_OVERLAY_GRAPH_HEIGHT) / PERF_OVERLAY_GRAPH_TOP_MS;
  for (int32 i = 0; i < ms_nGraphCount; i++) {
    const float ms = ms_afGraphMs[(ms_nGraphNext - ms_nGraphCount + i +
                                   PERF_OVERLAY_GRAPH_FRAMES) %
                                  PERF_OVERLAY_GRAPH_FRAMES];
    const float height =
        (ms < PERF_OVERLAY_GRAPH_TOP_MS ? ms : PERF_OVERLAY_GRAPH_TOP_MS) *
        scale;
    const float x = right - (ms_nGraphCount - i) * width;
    AddQuad(x, bottom - height, x + width * 0.8f, bottom, FrameColour(ms));
  }
  // 60 and 30 fps
  const float lines[2] = {1000.0f / 60.0f, 1000.0f / 30.0f};
  for (int32 i = 0; i < 2; i++) {
    const float y = bottom - lines[i] * scale;
    AddQuad(left, y, right, y + SCALE_HUD_Y(0.5f), CRGBA(255, 255, 255, 90));
  }
}

void CPerfOverlay::DrawPools(float left, float right, float &y) {
  Heading(left, right, y, "POV_POL", nullptr);
  // the columns' headings: used, peak, size
  const float peakX = right - SCALE_HUD_X(PERF_OVERLAY_NUMBER_WIDTH);
  const float usedX = right - SCALE_HUD_X(2.0f * PERF_OVERLAY_NUMBER_WIDTH);
  Print(usedX, y, TheText.Get("POV_USE"), LabelColour, true);
  Print(peakX, y, TheText.Get("POV_PEA"), LabelColour, true);
  Print(right, y, TheText.Get("POV_MAX"), LabelColour, true);
  y += SCALE_HUD_Y(PERF_OVERLAY_LINE_HEIGHT);
  for (int32 i = 0; i < NUM_PERF_ROWS; i++) {
    const CPerfOverlayUse &row = ms_aRows[i];
    char text[32];
    Print(left, y, TheText.Get(RowLabels[i]), LabelColour, false);
    snprintf(text, sizeof(text), "%d", (int)row.m_nUsed);
    Print(usedX, y, Gxt(text, 0), UseColour(row.m_nUsed, row.m_nSize), true);
    snprintf(text, sizeof(text), "%d", (int)row.m_nPeak);
    Print(peakX, y, Gxt(text, 0), UseColour(row.m_nPeak, row.m_nSize), true);
    snprintf(text, sizeof(text), "%d", (int)row.m_nSize);
    Print(right, y, Gxt(text, 0), LabelColour, true);
    y += SCALE_HUD_Y(PERF_OVERLAY_LINE_HEIGHT);
  }
}

void CPerfOverlay::DrawMain(float left, float right, float &y, bool detailed) {
  const CPerfOverlayFigures &f = ms_Figures;
  char text[64];
  // the frame rate, the graph under it (Draw's), and the frame's times
  snprintf(text, sizeof(text), "%.0f", f.m_fFps);
  Row(left, right, y, nullptr, "FPS", text, FrameColour(f.m_fFrameMs));
  y += SCALE_HUD_Y(PERF_OVERLAY_GRAPH_HEIGHT + 2.0f);
  Ms(text, sizeof(text), f.m_fFrameMs);
  Row(left, right, y, "POV_FRM", nullptr, text, ValueColour);
  Ms(text, sizeof(text), f.m_fSlowestMs);
  Row(left, right, y, "POV_SLW", nullptr, text, FrameColour(f.m_fSlowestMs));
  Ms(text, sizeof(text), f.m_fMainMs);
  Row(left, right, y, "POV_CPU", nullptr, text, ValueColour);
  Ms(text, sizeof(text), f.m_fRenderMs);
  Row(left, right, y, "POV_RTH", nullptr, text, ValueColour);
  Ms(text, sizeof(text), f.m_fGpuMs);
  Row(left, right, y, nullptr, "GPU", text, ValueColour);
  // the GPU's memory in use of its total, "-" for what the renderer can't
  // tell
  {
    char used[24], total[24];
    MB(used, sizeof(used),
       ms_nVideoUsed ? (double)ms_nVideoUsed / 1048576.0 : -1.0);
    MB(total, sizeof(total),
       ms_nVideoTotal ? (double)ms_nVideoTotal / 1048576.0 : -1.0);
    if (!ms_nVideoUsed && !ms_nVideoTotal)
      snprintf(text, sizeof(text), "-");
    else
      snprintf(text, sizeof(text), "%s / %s", used, total);
    Row(left, right, y, nullptr, "VRAM", text,
        ms_nVideoUsed && ms_nVideoTotal
            ? UseColour((int32)(ms_nVideoUsed / 1048576),
                        (int32)(ms_nVideoTotal / 1048576))
            : ValueColour);
  }
  if (!detailed)
    return;

  // the streaming (CStreaming::GetStats, #6066): the budget (Auto's, or
  // sa.ini's StreamingMemory), what's loaded of it, the files asked for, and a
  // second's evictions, evictions asked for again soon after, and waits
  const CPerfOverlayStreaming &st = ms_Streaming;
  Heading(left, right, y, "POV_STR", nullptr);
  char mb[24];
  MB(mb, sizeof(mb), (double)st.m_Now.m_nBudgetBytes / 1048576.0);
  if (st.m_Now.m_bAutoBudget) {
    // "Auto, 1.50 GB": the label's text, then the budget
    char autoText[64];
    snprintf(autoText, sizeof(autoText), ", %s", mb);
    const float rowY = y;
    Row(left, right, y, "POV_BUD", nullptr, autoText, ValueColour);
    Print(right - CFont::GetStringWidth(Gxt(autoText, 1), true, false), rowY,
          TheText.Get("POV_AUT"), ValueColour, true);
  } else
    Row(left, right, y, "POV_BUD", nullptr, mb, ValueColour);
  const int32 percent =
      st.m_Now.m_nBudgetBytes > 0
          ? (int32)(100 * st.m_Now.m_nUsedBytes / st.m_Now.m_nBudgetBytes)
          : 0;
  MB(mb, sizeof(mb), (double)st.m_Now.m_nUsedBytes / 1048576.0);
  snprintf(text, sizeof(text), "%s (%d%%)", mb, (int)percent);
  Row(left, right, y, "POV_USD", nullptr, text, UseColour(percent, 100));
  snprintf(text, sizeof(text), "%d", (int)st.m_Now.m_nRequestsInFlight);
  Row(left, right, y, "POV_REQ", nullptr, text, ValueColour);
  if (st.m_fEvictionsPerSecond >= 0.0f) {
    snprintf(text, sizeof(text), "%.1f/s", st.m_fEvictionsPerSecond);
    Row(left, right, y, "POV_EVI", nullptr, text, ValueColour);
    snprintf(text, sizeof(text), "%.1f/s", st.m_fThrashPerSecond);
    Row(left, right, y, "POV_THR", nullptr, text,
        st.m_fThrashPerSecond > 0.0f ? WarnColour : ValueColour);
    snprintf(text, sizeof(text), "%.1f/s, %.1f ms", st.m_fWaitsPerSecond,
             st.m_fWaitMsPerSecond);
    Row(left, right, y, "POV_WAI", nullptr, text, ValueColour);
  } else {
    Row(left, right, y, "POV_EVI", nullptr, "-", ValueColour);
    Row(left, right, y, "POV_THR", nullptr, "-", ValueColour);
    Row(left, right, y, "POV_WAI", nullptr, "-", ValueColour);
  }

  // the process's memory (the platform layer's psGetMemoryInfo): what's
  // resident, and on a 32-bit build the address space used of its size
  Heading(left, right, y, "POV_MEM", nullptr);
  MB(text, sizeof(text),
     ms_bMemoryRead && ms_Memory.processResident > 0
         ? (double)ms_Memory.processResident / 1048576.0
         : -1.0);
  Row(left, right, y, "POV_RSS", nullptr, text, ValueColour);
  if (ms_bMemoryRead && ms_Memory.totalAddress > 0) {
    const RwInt64 used = ms_Memory.totalAddress - ms_Memory.availableAddress;
    char usedText[24], sizeText[24];
    MB(usedText, sizeof(usedText), (double)used / 1048576.0);
    MB(sizeText, sizeof(sizeText), (double)ms_Memory.totalAddress / 1048576.0);
    snprintf(text, sizeof(text), "%s / %s", usedText, sizeText);
    Row(left, right, y, "POV_ADR", nullptr, text,
        UseColour((int32)(used / 1048576),
                  (int32)(ms_Memory.totalAddress / 1048576)));
  }

  Heading(left, right, y, "POV_REN", f.m_pRenderer);
  Count(text, sizeof(text), f.m_fDraws);
  Row(left, right, y, "POV_DRW", nullptr, text, ValueColour);
  Count(text, sizeof(text), f.m_fTriangles);
  Row(left, right, y, "POV_TRI", nullptr, text, ValueColour);
  Count(text, sizeof(text), f.m_fInstancedDraws);
  Row(left, right, y, "POV_INS", nullptr, text, ValueColour);
  Count(text, sizeof(text), f.m_fInstances);
  Row(left, right, y, "POV_COP", nullptr, text, ValueColour);
  if (f.m_fShadowCpuMs >= 0.0f) {
    Count(text, sizeof(text), f.m_fCasters);
    Row(left, right, y, "POV_SHC", nullptr, text, ValueColour);
    // the main thread's time and the GPU's: "4.8 / 1.2 ms"
    char gpu[24];
    if (f.m_fShadowGpuMs < 0.0f)
      snprintf(gpu, sizeof(gpu), "-");
    else
      snprintf(gpu, sizeof(gpu), "%.1f", f.m_fShadowGpuMs);
    snprintf(text, sizeof(text), "%.1f / %s ms", f.m_fShadowCpuMs, gpu);
    Row(left, right, y, "POV_SHT", nullptr, text, ValueColour);
  } else
    Row(left, right, y, "POV_SHC", nullptr, "-", ValueColour);
  if (f.m_fPipelinesPerSecond >= 0.0f) {
    snprintf(text, sizeof(text), "%.1f/s", f.m_fPipelinesPerSecond);
    Row(left, right, y, "POV_PIP", nullptr, text, ValueColour);
    snprintf(text, sizeof(text), "%.1f%%", f.m_fCacheHitPercent);
    Row(left, right, y, "POV_PCH", nullptr, text, ValueColour);
  } else {
    Row(left, right, y, "POV_PIP", nullptr, "-", ValueColour);
    Row(left, right, y, "POV_PCH", nullptr, "-", ValueColour);
  }
}

void CPerfOverlay::Draw() {
  const int32 level = GetLevel();
  if (level == PERF_OVERLAY_OFF || !ms_bFiguresMade ||
      FrontEndMenuManager.m_bMenuActive)
    return;
  const bool detailed = level == PERF_OVERLAY_DETAILED && ms_bRowsCounted;
  const bool stages = detailed && ms_Stages.m_bMade;
  SetStage(PORT_STAGE_OVERLAY); // stagetimes: the overlay's own cost

  // the font's settings put back after: the HUD's are kept for what follows
  // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
  const CFontDetails before = CFont::GetDetails();
  CSprite2d::BeginCentred43();
  CSprite2d::SetHudAnchor(CSprite2d::HUD_ANCHOR_RIGHT,
                          CSprite2d::HUD_ANCHOR_MIDDLE);

  CFont::SetProportional(true);
  CFont::SetBackground(false, false);
  CFont::SetFontStyle(FO_FONT_STYLE_STANDARD);
  CFont::SetScale(SCALE_HUD_X(PERF_OVERLAY_TEXT_SCALE_X),
                  SCALE_HUD_Y(PERF_OVERLAY_TEXT_SCALE_Y));
  CFont::SetEdge(0);
  CFont::SetDropShadowPosition(0);
  CFont::SetJustify(false);
  CFont::SetWrapx(SCREEN_WIDTH);
  CFont::SetRightJustifyWrap(0.0f);

  const float middle = SCALE_HUD_Y(PERF_OVERLAY_MIDDLE_Y);
  const float padding = SCALE_HUD_X(PERF_OVERLAY_PADDING);

  // the first column at the right edge: the times, and at Detailed the
  // streaming and the renderer
  const float mainRight = HUD_RIGHT_X(PERF_OVERLAY_MARGIN);
  const float mainLeft =
      HUD_RIGHT_X(PERF_OVERLAY_MARGIN + PERF_OVERLAY_COLUMN_WIDTH);
  // the columns' heights: their text laid out without printing it, from the
  // padding at the top to the last line's end, then the last line's glyphs
  // past its line (a glyph is taller than the line it's on) and the padding
  // at the bottom
  const float poolsEdge =
      PERF_OVERLAY_MARGIN + PERF_OVERLAY_COLUMN_WIDTH + PERF_OVERLAY_COLUMN_GAP;
  const float poolsRight = HUD_RIGHT_X(poolsEdge);
  const float poolsLeft = HUD_RIGHT_X(poolsEdge + PERF_OVERLAY_POOLS_WIDTH);
  const float lineHeight = SCALE_HUD_Y(PERF_OVERLAY_LINE_HEIGHT);
  const float below =
      (CFont::GetHeight() > lineHeight ? CFont::GetHeight() - lineHeight
                                       : 0.0f) +
      SCALE_HUD_Y(PERF_OVERLAY_PADDING);
  ms_bMeasuring = true;
  float mainHeight = SCALE_HUD_Y(PERF_OVERLAY_PADDING);
  DrawMain(mainLeft + padding, mainRight - padding, mainHeight, detailed);
  float poolsHeight = SCALE_HUD_Y(PERF_OVERLAY_PADDING);
  if (stages)
    DrawStages(poolsLeft + padding, poolsRight - padding, poolsHeight);
  if (detailed)
    DrawPools(poolsLeft + padding, poolsRight - padding, poolsHeight);
  ms_bMeasuring = false;
  mainHeight += below;
  poolsHeight += below;

  const float mainTop = middle - mainHeight / 2;
  float mainY = mainTop + SCALE_HUD_Y(PERF_OVERLAY_PADDING);
  AddQuad(mainLeft, mainTop, mainRight, mainTop + mainHeight, PanelColour);

  // the second at Detailed: the pools and lists
  const float poolsTop = middle - poolsHeight / 2;
  float poolsY = poolsTop + SCALE_HUD_Y(PERF_OVERLAY_PADDING);
  if (detailed)
    AddQuad(poolsLeft, poolsTop, poolsRight, poolsTop + poolsHeight,
            PanelColour);

  // the panels and the graph's bars (under the FPS line) are drawn first; the
  // text goes to the font's buffer, drawn over them
  DrawGraph(mainLeft + padding, mainRight - padding,
            mainY + SCALE_HUD_Y(PERF_OVERLAY_LINE_HEIGHT));
  DrawQuads();
  DrawMain(mainLeft + padding, mainRight - padding, mainY, detailed);
  if (stages)
    DrawStages(poolsLeft + padding, poolsRight - padding, poolsY);
  if (detailed)
    DrawPools(poolsLeft + padding, poolsRight - padding, poolsY);
  RenderFontBuffer();

  CSprite2d::ClearHudAnchor();
  CSprite2d::EndCentred43();
  CFont::SetDetails(before);
}
