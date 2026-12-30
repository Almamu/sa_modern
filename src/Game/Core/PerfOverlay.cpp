#include "PerfOverlay.h"

// Not PC's (#6075): the performance overlay (PerfOverlay.h). docs/settings.md's
// PerfOverlay row says what each figure is.
//
// The times. The frame's is from one Idle to the next. The main thread's is
// Idle's own work, to the swap (EndMainWork), less its waits on the render
// queue's thread. The render queue's thread's is the time it wasn't asleep or
// in the swap. The GPU's is the renderer's (renderer_stats.h): timestamps read
// a frame or more after they were written, never waited for.
//
// The text is made four times a second (REFRESH_MS), from the frames since the
// last time; the graph has every frame's time. The pools and lists are counted
// then too, and only at Detailed: some are counted by walking them.

#include <stdio.h>
#include <string.h>
#include <windows.h>

#if defined(_WIN32)
#include <psapi.h>
#elif defined(__APPLE__)
#include <mach/mach.h>
#elif defined(__linux__)
#include <unistd.h>
#endif

#include <rwcore.h>

#include "../../../port/linux/platform/renderer_stats.h"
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
#include "../Renderer/Streaming.h"
#include "../Renderer/font.h"
#include "../Renderer/sprite2d.h"
#include "../RwStuff/VisibilityPlugins.h"
#include "../Text/text.h"
#include "../Vehicles/Heli.h" // the vehicle pool's size on the 32-bit builds
#include "../Weapons/explosion.h"
#include "../skeleton/skeleton.h"
#include "Dummy.h"
#include "EntryInfoNode.h"
#include "Fire.h"
#include "Pools.h"
#include "PtrList.h"
#include "Renderer.h"
#include "UserSettings.h"
#include "controllerconfig.h"

LONG ReadRegistryValue(const char *name, void *data, DWORD *type, DWORD size);
LONG WriteRegistryString(const char *name, const char *value);

namespace {

// ---- the setting and its key ----

const char *const LevelNames[NUM_PERF_OVERLAY_LEVELS] = {"off", "simple",
                                                         "detailed"};
int8 ChosenLevel = -1; // sa.ini's, read once
// the keyboard keys that cycle it (Key: and Key2:)
unsigned BindingKeys[2] = {rsF9, USER_SETTINGS_KEY_NONE};
unsigned BindingOrder[2] = {1, 0};

// ---- the clock ----

unsigned long long NowNs() {
  static LARGE_INTEGER frequency;
  LARGE_INTEGER now;
  if (!frequency.QuadPart)
    QueryPerformanceFrequency(&frequency);
  QueryPerformanceCounter(&now);
  return (unsigned long long)(now.QuadPart / frequency.QuadPart) *
             1000000000ull +
         (unsigned long long)(now.QuadPart % frequency.QuadPart) *
             1000000000ull / (unsigned long long)frequency.QuadPart;
}

// a difference of two of the renderer's totals; 0 if it went back (a torn
// read of a 64-bit total on a 32-bit build)
unsigned long long Since(unsigned long long now, unsigned long long before) {
  return now >= before ? now - before : 0;
}

// ---- what's measured ----

const int32 GRAPH_FRAMES = 120;
const unsigned long long REFRESH_MS = 250;
const int32 SLOWEST_WINDOWS = 4; // the slowest frame of the last second

float GraphMs[GRAPH_FRAMES]; // the frames' times, oldest first from GraphNext
int32 GraphNext, GraphCount;

unsigned long long FrameStart, MainWaitAtStart, MainNsThisFrame;
bool FrameTimed;
unsigned long long ShadowStart, ShadowNs;

// the frames since the text was made
struct Window {
  unsigned long long start;
  int32 frames;
  double frameMs, mainMs, shadowCpuMs;
  float slowestMs;
  int32 mainFrames;
  PortRendererStats stats;
};
Window Current;
float SlowestOfWindow[SLOWEST_WINDOWS];
int32 SlowestNext;
bool WindowStarted;
int32 WantedApplied = -1; // PortRendererStatsWanted's last

// the text's figures; a negative one is shown as "-": not measured
struct Shown {
  float fps, frameMs, slowestMs, mainMs, renderMs, gpuMs;
  // the renderer's, a frame
  float draws, triangles, instancedDraws, instances;
  float casters, shadowCpuMs, shadowGpuMs;
  float pipelinesPerSecond, cacheHitPercent;
  const char *renderer;
};
Shown Figures;
bool FiguresMade;

// the pools and lists: used now, the most since the level was chosen, the size
enum {
  ROW_PEDS,
  ROW_VEHICLES,
  ROW_OBJECTS,
  ROW_BUILDINGS,
  ROW_DUMMIES,
  ROW_PTR_SINGLE,
  ROW_PTR_DOUBLE,
  ROW_ENTRY_INFO,
  ROW_COL_MODELS,
  ROW_TASKS,
  ROW_EVENTS,
  ROW_PED_INTELLIGENCE,
  ROW_VISIBLE,
  ROW_VISIBLE_LODS,
  ROW_INVISIBLE,
  ROW_ALPHA_ENTITIES,
  ROW_ALPHA_UNDERWATER,
  ROW_ALPHA_BOATS,
  ROW_ALPHA_DRAW_LAST,
  ROW_CORONAS,
  ROW_STORED_SHADOWS,
  ROW_STATIC_SHADOWS,
  ROW_PERMANENT_SHADOWS,
  ROW_POLY_BUNCHES,
  ROW_FX_PARTICLES,
  ROW_FX_MEMORY,
  ROW_EXPLOSIONS,
  ROW_FIRES,
  NUM_ROWS,
};
// the rows' labels (sa_data_files' POV_ texts)
const char *const RowLabels[NUM_ROWS] = {
    "POV_PED", "POV_VEH", "POV_OBJ", "POV_BLD", "POV_DUM", "POV_PNS", "POV_PND",
    "POV_EIN", "POV_CLM", "POV_TSK", "POV_EVT", "POV_PIN", "POV_VIS", "POV_VLD",
    "POV_INV", "POV_AEN", "POV_AUW", "POV_ABT", "POV_ADL", "POV_COR", "POV_SST",
    "POV_STS", "POV_PSH", "POV_PBN", "POV_FXP", "POV_FXM", "POV_EXP", "POV_FIR",
};
struct Use {
  int32 used, peak, size;
};
Use Rows[NUM_ROWS];
bool RowsCounted;

// the streaming's (CStreaming::GetStats, #6066): now, and the rates between
// the last two counts (negative before there are two)
struct Streaming {
  CStreamingStats now, before;
  unsigned long long nowNs, beforeNs;
  bool counted;
  float evictionsPerSecond, thrashPerSecond, waitsPerSecond, waitMsPerSecond;
};
Streaming StreamingNow;

// the process's memory, in MB; negative where it isn't known
double ResidentMB = -1.0, AddressUsedMB = -1.0, AddressSizeMB = -1.0;

template <typename T> void CountPool(Use &row, T &pool) {
  row.used = pool.GetNoOfUsedSpaces();
  row.size = pool.GetSize();
}

void CountRows() {
  CountPool(Rows[ROW_PEDS], CPools::GetPedPool());
  CountPool(Rows[ROW_VEHICLES], CPools::GetVehiclePool());
  CountPool(Rows[ROW_OBJECTS], CPools::GetObjectPool());
  CountPool(Rows[ROW_BUILDINGS], CPools::GetBuildingPool());
  CountPool(Rows[ROW_DUMMIES], CPools::GetDummyPool());
  CountPool(Rows[ROW_PTR_SINGLE], CPools::GetPtrNodeSingleLinkPool());
  CountPool(Rows[ROW_PTR_DOUBLE], CPools::GetPtrNodeDoubleLinkPool());
  CountPool(Rows[ROW_ENTRY_INFO], CPools::GetEntryInfoNodePool());
  CountPool(Rows[ROW_COL_MODELS], CPools::GetColModelPool());
  CountPool(Rows[ROW_TASKS], CPools::GetTaskPool());
  CountPool(Rows[ROW_EVENTS], CPools::GetEventPool());
  CountPool(Rows[ROW_PED_INTELLIGENCE], CPools::GetPedIntelligencePool());
  Rows[ROW_VISIBLE].used = CRenderer::GetNoOfVisibleEntities();
  Rows[ROW_VISIBLE].size = MAX_VISIBLE_ENTITY_PTRS;
  Rows[ROW_VISIBLE_LODS].used = CRenderer::GetNoOfVisibleLods();
  Rows[ROW_VISIBLE_LODS].size = MAX_VISIBLE_LOD_PTRS;
  Rows[ROW_INVISIBLE].used = CRenderer::GetNoOfInVisibleEntities();
  Rows[ROW_INVISIBLE].size = MAX_INVISIBLE_ENTITY_PTRS;
  const int32 alphaRows[CVisibilityPlugins::NUM_ALPHA_LISTS] = {
      ROW_ALPHA_ENTITIES, ROW_ALPHA_UNDERWATER, ROW_ALPHA_BOATS,
      ROW_ALPHA_DRAW_LAST};
  for (int32 i = 0; i < CVisibilityPlugins::NUM_ALPHA_LISTS; i++)
    CVisibilityPlugins::GetAlphaListUse(i, &Rows[alphaRows[i]].used,
                                        &Rows[alphaRows[i]].size);
  Rows[ROW_CORONAS].used = CCoronas::NumCoronas;
  Rows[ROW_CORONAS].size = MAX_NUM_CORONAS;
  Rows[ROW_STORED_SHADOWS].used = CShadows::GetNumStoredLastFrame();
  Rows[ROW_STORED_SHADOWS].size = MAX_STORED_SHADOWS;
  Rows[ROW_STATIC_SHADOWS].used = CShadows::GetNumStaticShadows();
  Rows[ROW_STATIC_SHADOWS].size = MAX_STATIC_SHADOWS;
  Rows[ROW_PERMANENT_SHADOWS].used = CShadows::GetNumPermanentShadows();
  Rows[ROW_PERMANENT_SHADOWS].size = MAX_PERMANENT_SHADOWS;
  Rows[ROW_POLY_BUNCHES].used = CShadows::GetNumPolyBunchesUsed();
  Rows[ROW_POLY_BUNCHES].size = MAX_POLYBUNCHES;
  Rows[ROW_FX_PARTICLES].used =
      FX_NUM_EMITTER_PARTICLES - g_fxMan.GetNumFreeParticles();
  Rows[ROW_FX_PARTICLES].size = FX_NUM_EMITTER_PARTICLES;
  // in KB
  Rows[ROW_FX_MEMORY].used = (int32)(g_fxMan.m_fxMemPool.GetUsed() / 1024);
  Rows[ROW_FX_MEMORY].size = (int32)(g_fxMan.m_fxMemPool.GetSize() / 1024);
  Rows[ROW_EXPLOSIONS].used = CExplosion::GetNumActive();
  Rows[ROW_EXPLOSIONS].size = MAX_EXPLOSIONS;
  Rows[ROW_FIRES].used = gFireManager.GetNumOfFires();
  Rows[ROW_FIRES].size = MAX_NUM_FIRES;
  for (int32 i = 0; i < NUM_ROWS; i++) {
    if (!RowsCounted || Rows[i].used > Rows[i].peak)
      Rows[i].peak = Rows[i].used;
  }
  RowsCounted = true;

  Streaming &st = StreamingNow;
  st.before = st.now;
  st.beforeNs = st.nowNs;
  CStreaming::GetStats(&st.now);
  st.nowNs = NowNs();
  const double seconds = Since(st.nowNs, st.beforeNs) / 1e9;
  if (st.counted && seconds > 0.0) {
    st.evictionsPerSecond =
        (float)(Since(st.now.evictionsTotal, st.before.evictionsTotal) /
                seconds);
    st.thrashPerSecond =
        (float)(Since(st.now.thrashTotal, st.before.thrashTotal) / seconds);
    st.waitsPerSecond =
        (float)(Since(st.now.waitsTotal, st.before.waitsTotal) / seconds);
    st.waitMsPerSecond =
        (float)(Since(st.now.waitNsTotal, st.before.waitNsTotal) / 1e6 /
                seconds);
  } else
    st.evictionsPerSecond = st.thrashPerSecond = st.waitsPerSecond =
        st.waitMsPerSecond = -1.0f;
  st.counted = true;
}

void ReadMemory() {
#if defined(_WIN32)
  PROCESS_MEMORY_COUNTERS counters;
  if (K32GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)))
    ResidentMB = (double)counters.WorkingSetSize / 1048576.0;
#if defined(_M_IX86)
  // the 32-bit exe's address space
  MEMORYSTATUSEX status;
  status.dwLength = sizeof(status);
  if (GlobalMemoryStatusEx(&status)) {
    AddressSizeMB = (double)status.ullTotalVirtual / 1048576.0;
    AddressUsedMB =
        (double)(status.ullTotalVirtual - status.ullAvailVirtual) / 1048576.0;
  }
#endif
#elif defined(__APPLE__)
  mach_task_basic_info_data_t info;
  mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
  if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info,
                &count) == KERN_SUCCESS)
    ResidentMB = (double)info.resident_size / 1048576.0;
#elif defined(__linux__)
  // statm: the address space's size and what's resident, in pages
  FILE *statm = fopen("/proc/self/statm", "r");
  if (statm) {
    unsigned long size = 0, resident = 0;
    if (fscanf(statm, "%lu %lu", &size, &resident) == 2) {
      const double page = (double)sysconf(_SC_PAGESIZE) / 1048576.0;
      ResidentMB = resident * page;
#if defined(__i386__)
      AddressUsedMB = size * page;
      AddressSizeMB = 4096.0; // a 32-bit process on a 64-bit kernel
#else
      (void)size;
#endif
    }
    fclose(statm);
  }
#endif
}

// the window's figures into the text's
void MakeFigures(unsigned long long now) {
  PortRendererStats stats;
  PortRendererGetStats(&stats);
  const PortRendererStats &before = Current.stats;
  const int32 frames = Current.frames;
  const double wallMs = Since(now, Current.start) / 1e6;
  Shown &f = Figures;
  f.renderer = stats.renderer;
  f.fps = wallMs > 0.0 ? (float)(frames * 1000.0 / wallMs) : 0.0f;
  f.frameMs = (float)(Current.frameMs / frames);
  SlowestOfWindow[SlowestNext] = Current.slowestMs;
  SlowestNext = (SlowestNext + 1) % SLOWEST_WINDOWS;
  f.slowestMs = 0.0f;
  for (int32 i = 0; i < SLOWEST_WINDOWS; i++)
    if (SlowestOfWindow[i] > f.slowestMs)
      f.slowestMs = SlowestOfWindow[i];
  f.mainMs =
      Current.mainFrames ? (float)(Current.mainMs / Current.mainFrames) : -1.0f;
  if (stats.hasRenderThread) {
    const double asleep = Since(stats.renderIdleNs, before.renderIdleNs) / 1e6 +
                          Since(stats.renderSwapNs, before.renderSwapNs) / 1e6;
    f.renderMs = (float)((wallMs > asleep ? wallMs - asleep : 0.0) / frames);
  } else
    f.renderMs = -1.0f;
  f.gpuMs = stats.gpuFrames && stats.gpuFrames != before.gpuFrames
                ? (float)(stats.gpuFrameNs / 1e6)
                : (stats.gpuFrames && FiguresMade ? Figures.gpuMs : -1.0f);
  f.draws = (float)Since(stats.draws, before.draws) / frames;
  f.triangles = (float)Since(stats.triangles, before.triangles) / frames;
  f.instancedDraws =
      (float)Since(stats.instancedDraws, before.instancedDraws) / frames;
  f.instances = (float)Since(stats.instances, before.instances) / frames;
  f.casters = (float)CShadowMap::GetNumCasters();
  f.shadowCpuMs =
      CShadowMap::IsOn() ? (float)(Current.shadowCpuMs / frames) : -1.0f;
  f.shadowGpuMs = CShadowMap::IsOn() && stats.gpuShadowFrames
                      ? (float)(stats.gpuShadowNs / 1e6)
                      : -1.0f;
  if (stats.hasPipelines) {
    const unsigned long long lookups =
        Since(stats.pipelineLookups, before.pipelineLookups);
    const unsigned long long misses =
        Since(stats.pipelineMisses, before.pipelineMisses);
    f.pipelinesPerSecond =
        wallMs > 0.0 ? (float)(misses * 1000.0 / wallMs) : 0.0f;
    f.cacheHitPercent =
        lookups ? (float)(100.0 * (lookups - misses) / lookups) : 100.0f;
  } else
    f.pipelinesPerSecond = f.cacheHitPercent = -1.0f;
  FiguresMade = true;
  Current.stats = stats;
}

void StartWindow(unsigned long long now) {
  Current.start = now;
  Current.frames = 0;
  Current.frameMs = Current.mainMs = Current.shadowCpuMs = 0.0;
  Current.mainFrames = 0;
  Current.slowestMs = 0.0f;
}

// ---- drawing ----

// the panel's layout on PC's stretched 640 x 448 screen, from the right edge's
// middle (CSprite2d::SetHudAnchor), in the HUD's units: the columns' width and
// the gap between them, the margin from the screen's edge, a line's height,
// the text's scale, and the graph's height and its top (50 ms)
const float MARGIN = 8.0f;
const float COLUMN_WIDTH = 152.0f;
const float POOLS_WIDTH = 190.0f; // the second column's
const float NUMBER_WIDTH = 34.0f; // its numbers' columns
const float COLUMN_GAP = 6.0f;
const float PADDING = 3.0f;
const float LINE_HEIGHT = 7.0f;
const float TEXT_SCALE_X = 0.2f;
const float TEXT_SCALE_Y = 0.44f;
const float GRAPH_HEIGHT = 22.0f;
const float GRAPH_TOP_MS = 50.0f;
// the panel's middle, a little below the screen's: clear of the wanted stars
// above and the vehicle's name below
const float MIDDLE_Y = 232.0f;

const CRGBA BACKGROUND(0, 0, 0, 150);
const CRGBA LABEL(190, 190, 190, 255);
const CRGBA VALUE(255, 255, 255, 255);
const CRGBA HEADING(255, 190, 70, 255);
const CRGBA WARN(255, 220, 60, 255);
const CRGBA FULL(255, 80, 60, 255);
const CRGBA GOOD(90, 210, 90, 255);

// the quads (the panels, the graph's bars and lines) drawn at once, as a
// triangle list, before the text
const int32 MAX_QUADS = 2 + GRAPH_FRAMES + 2;
RwIm2DVertex QuadVertices[MAX_QUADS * 4];
RwImVertexIndex QuadIndices[MAX_QUADS * 6];
int32 NumQuads;

// a rectangle in screen pixels (inside the HUD's transform)
void AddQuad(float left, float top, float right, float bottom,
             const CRGBA &colour) {
  if (NumQuads >= MAX_QUADS)
    return;
  const float x[4] = {left, right, right, left};
  const float y[4] = {bottom, bottom, top, top};
  RwIm2DVertex *v = &QuadVertices[NumQuads * 4];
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
  CSprite2d::AddTrilistIndices(&QuadIndices[NumQuads * 6],
                               (RwImVertexIndex)(NumQuads * 4));
  NumQuads++;
}

void DrawQuads() {
  if (!NumQuads)
    return;
  RwRenderStateSet(rwRENDERSTATETEXTURERASTER, (void *)nullptr);
  RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
  RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, QuadVertices, NumQuads * 4,
                               QuadIndices, NumQuads * 6);
  RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)FALSE);
  NumQuads = 0;
}

// a column's text, printed line by line from its top
struct Column {
  float left, right, y;
};

char TextBuffer[128];

char *Gxt(const char *ascii) {
  AsciiToGxtChar(ascii, TextBuffer);
  return TextBuffer;
}

void Print(float x, float y, char *text, const CRGBA &colour, bool right) {
  CFont::SetOrientation(right ? FO_RIGHT : FO_LEFT);
  CFont::SetColor(colour);
  CFont::PrintString(x, y, text);
}

// a label (a GXT text's key, or text in ASCII when label is null) and its value
// at the column's right
void Row(Column &c, const char *key, const char *ascii, const char *value,
         const CRGBA &colour = VALUE) {
  const float y = c.y;
  if (key)
    Print(c.left, y, TheText.Get(key), LABEL, false);
  else
    Print(c.left, y, Gxt(ascii), LABEL, false);
  if (value)
    Print(c.right, y, Gxt(value), colour, true);
  c.y += SCALE_HUD_Y(LINE_HEIGHT);
}

void Heading(Column &c, const char *key, const char *value = nullptr) {
  c.y += SCALE_HUD_Y(LINE_HEIGHT * 0.3f);
  Print(c.left, c.y, TheText.Get(key), HEADING, false);
  if (value)
    Print(c.right, c.y, Gxt(value), HEADING, true);
  c.y += SCALE_HUD_Y(LINE_HEIGHT);
}

// a figure in milliseconds, or "-"
void Ms(char *out, size_t size, float ms) {
  if (ms < 0.0f)
    snprintf(out, size, "-");
  else
    snprintf(out, size, "%.1f ms", ms);
}

// a count of a frame: whole, or in thousands or millions
void Count(char *out, size_t size, float n) {
  if (n >= 1e6f)
    snprintf(out, size, "%.2f M", n / 1e6f);
  else if (n >= 1e4f)
    snprintf(out, size, "%.1f K", n / 1e3f);
  else
    snprintf(out, size, "%.0f", n);
}

void MB(char *out, size_t size, double mb) {
  if (mb < 0.0)
    snprintf(out, size, "-");
  else if (mb >= 1024.0)
    snprintf(out, size, "%.2f GB", mb / 1024.0);
  else
    snprintf(out, size, "%.0f MB", mb);
}

// a bar's colour by its frame's time: 60 fps and faster, 30 and faster, slower
const CRGBA &FrameColour(float ms) {
  return ms <= 1000.0f / 59.0f ? GOOD : ms <= 1000.0f / 29.0f ? WARN : FULL;
}

const int32 SIMPLE_LINES = 6;    // FPS, frame, slowest, the three threads
const int32 DETAILED_LINES = 24; // and the streaming, memory and renderer
const int32 POOL_LINES = 1 + 1 + NUM_ROWS; // heading, the columns, the rows

float LinesHeight(int32 lines, int32 headings) {
  return SCALE_HUD_Y(lines * LINE_HEIGHT + headings * LINE_HEIGHT * 0.3f +
                     2.0f * PADDING);
}

void DrawGraph(float left, float right, float top) {
  const float bottom = top + SCALE_HUD_Y(GRAPH_HEIGHT);
  const float width = (right - left) / GRAPH_FRAMES;
  const float scale = SCALE_HUD_Y(GRAPH_HEIGHT) / GRAPH_TOP_MS;
  for (int32 i = 0; i < GraphCount; i++) {
    const float ms =
        GraphMs[(GraphNext - GraphCount + i + GRAPH_FRAMES) % GRAPH_FRAMES];
    const float height = (ms < GRAPH_TOP_MS ? ms : GRAPH_TOP_MS) * scale;
    const float x = right - (GraphCount - i) * width;
    AddQuad(x, bottom - height, x + width * 0.8f, bottom, FrameColour(ms));
  }
  // 60 and 30 fps
  const float lines[2] = {1000.0f / 60.0f, 1000.0f / 30.0f};
  for (int32 i = 0; i < 2; i++) {
    const float y = bottom - lines[i] * scale;
    AddQuad(left, y, right, y + SCALE_HUD_Y(0.5f), CRGBA(255, 255, 255, 90));
  }
}

void DrawPools(Column &c) {
  Heading(c, "POV_POL");
  // the columns' headings: used, peak, size
  const float peakX = c.right - SCALE_HUD_X(NUMBER_WIDTH);
  const float usedX = c.right - SCALE_HUD_X(2.0f * NUMBER_WIDTH);
  Print(usedX, c.y, TheText.Get("POV_USE"), LABEL, true);
  Print(peakX, c.y, TheText.Get("POV_PEA"), LABEL, true);
  Print(c.right, c.y, TheText.Get("POV_MAX"), LABEL, true);
  c.y += SCALE_HUD_Y(LINE_HEIGHT);
  for (int32 i = 0; i < NUM_ROWS; i++) {
    const Use &row = Rows[i];
    // yellow from 80% of the size, red from 95% (or full)
    const CRGBA &colour = row.size && row.peak * 100 >= row.size * 95   ? FULL
                          : row.size && row.peak * 100 >= row.size * 80 ? WARN
                                                                        : VALUE;
    const CRGBA &now = row.size && row.used * 100 >= row.size * 95   ? FULL
                       : row.size && row.used * 100 >= row.size * 80 ? WARN
                                                                     : VALUE;
    Print(c.left, c.y, TheText.Get(RowLabels[i]), LABEL, false);
    char text[32];
    snprintf(text, sizeof(text), "%d", (int)row.used);
    Print(usedX, c.y, Gxt(text), now, true);
    snprintf(text, sizeof(text), "%d", (int)row.peak);
    Print(peakX, c.y, Gxt(text), colour, true);
    snprintf(text, sizeof(text), "%d", (int)row.size);
    Print(c.right, c.y, Gxt(text), LABEL, true);
    c.y += SCALE_HUD_Y(LINE_HEIGHT);
  }
}

void DrawMain(Column &c, bool detailed) {
  const Shown &f = Figures;
  char text[64];
  // the frame rate and the graph
  snprintf(text, sizeof(text), "%.0f", f.fps);
  Row(c, nullptr, "FPS", text, FrameColour(f.frameMs));
  c.y += SCALE_HUD_Y(GRAPH_HEIGHT + 2.0f); // the graph (Draw's)
  Ms(text, sizeof(text), f.frameMs);
  Row(c, "POV_FRM", nullptr, text);
  Ms(text, sizeof(text), f.slowestMs);
  Row(c, "POV_SLW", nullptr, text, FrameColour(f.slowestMs));
  Ms(text, sizeof(text), f.mainMs);
  Row(c, "POV_CPU", nullptr, text);
  Ms(text, sizeof(text), f.renderMs);
  Row(c, "POV_RTH", nullptr, text);
  Ms(text, sizeof(text), f.gpuMs);
  Row(c, nullptr, "GPU", text);
  if (!detailed)
    return;

  // the streaming (CStreaming::GetStats, #6066): the budget (Auto's, or
  // sa.ini's StreamingMemory), what's loaded of it, the files asked for, and a
  // second's evictions, evictions asked for again soon after, and waits
  const Streaming &st = StreamingNow;
  Heading(c, "POV_STR");
  char mb[24];
  MB(mb, sizeof(mb), (double)st.now.budgetBytes / 1048576.0);
  if (st.now.autoBudget) {
    // "Auto, 1.50 GB": the label's text, then the budget
    char autoText[64];
    snprintf(autoText, sizeof(autoText), ", %s", mb);
    const float y = c.y;
    Row(c, "POV_BUD", nullptr, autoText);
    Print(c.right - CFont::GetStringWidth(Gxt(autoText), true, false), y,
          TheText.Get("POV_AUT"), VALUE, true);
  } else
    Row(c, "POV_BUD", nullptr, mb);
  {
    const double used = (double)st.now.usedBytes / 1048576.0;
    const double percent =
        st.now.budgetBytes > 0
            ? 100.0 * (double)st.now.usedBytes / (double)st.now.budgetBytes
            : 0.0;
    MB(mb, sizeof(mb), used);
    snprintf(text, sizeof(text), "%s (%.0f%%)", mb, percent);
    Row(c, "POV_USD", nullptr, text,
        percent >= 95.0   ? FULL
        : percent >= 80.0 ? WARN
                          : VALUE);
  }
  snprintf(text, sizeof(text), "%d", (int)st.now.requestsInFlight);
  Row(c, "POV_REQ", nullptr, text);
  if (st.evictionsPerSecond >= 0.0f) {
    snprintf(text, sizeof(text), "%.1f/s", st.evictionsPerSecond);
    Row(c, "POV_EVI", nullptr, text);
    snprintf(text, sizeof(text), "%.1f/s", st.thrashPerSecond);
    Row(c, "POV_THR", nullptr, text, st.thrashPerSecond > 0.0f ? WARN : VALUE);
    snprintf(text, sizeof(text), "%.1f/s, %.1f ms", st.waitsPerSecond,
             st.waitMsPerSecond);
    Row(c, "POV_WAI", nullptr, text);
  } else {
    Row(c, "POV_EVI", nullptr, "-");
    Row(c, "POV_THR", nullptr, "-");
    Row(c, "POV_WAI", nullptr, "-");
  }

  Heading(c, "POV_MEM");
  MB(text, sizeof(text), ResidentMB);
  Row(c, "POV_RSS", nullptr, text);
  if (AddressSizeMB > 0.0) {
    char used[24], size[24];
    MB(used, sizeof(used), AddressUsedMB);
    MB(size, sizeof(size), AddressSizeMB);
    snprintf(text, sizeof(text), "%s / %s", used, size);
    Row(c, "POV_ADR", nullptr, text);
  }

  Heading(c, "POV_REN", f.renderer);
  Count(text, sizeof(text), f.draws);
  Row(c, "POV_DRW", nullptr, text);
  Count(text, sizeof(text), f.triangles);
  Row(c, "POV_TRI", nullptr, text);
  Count(text, sizeof(text), f.instancedDraws);
  Row(c, "POV_INS", nullptr, text);
  Count(text, sizeof(text), f.instances);
  Row(c, "POV_COP", nullptr, text);
  if (f.shadowCpuMs >= 0.0f) {
    Count(text, sizeof(text), f.casters);
    Row(c, "POV_SHC", nullptr, text);
    // the main thread's time and the GPU's: "4.8 / 1.2 ms"
    char gpu[24];
    if (f.shadowGpuMs < 0.0f)
      snprintf(gpu, sizeof(gpu), "-");
    else
      snprintf(gpu, sizeof(gpu), "%.1f", f.shadowGpuMs);
    snprintf(text, sizeof(text), "%.1f / %s ms", f.shadowCpuMs, gpu);
    Row(c, "POV_SHT", nullptr, text);
  } else
    Row(c, "POV_SHC", nullptr, "-");
  if (f.pipelinesPerSecond >= 0.0f) {
    snprintf(text, sizeof(text), "%.1f/s", f.pipelinesPerSecond);
    Row(c, "POV_PIP", nullptr, text);
    snprintf(text, sizeof(text), "%.1f%%", f.cacheHitPercent);
    Row(c, "POV_PCH", nullptr, text);
  } else {
    Row(c, "POV_PIP", nullptr, "-");
    Row(c, "POV_PCH", nullptr, "-");
  }
}

} // namespace

int32 CPerfOverlay::GetLevel() {
  if (ChosenLevel < 0) {
    char value[32];
    DWORD type;
    ChosenLevel = PERF_OVERLAY_OFF;
    memset(value, 0, sizeof(value));
    if (ReadRegistryValue("PerfOverlay", value, &type, sizeof(value) - 1) != 0)
      WriteRegistryString("PerfOverlay", LevelNames[PERF_OVERLAY_OFF]);
    else {
      bool known = false;
      for (int32 i = 0; i < NUM_PERF_OVERLAY_LEVELS; i++) {
        if (stricmp(value, LevelNames[i]) == 0) {
          ChosenLevel = (int8)i;
          known = true;
        }
      }
      if (!known) {
        fprintf(stderr,
                "sa.ini: [Display] PerfOverlay=%s isn't off, simple or "
                "detailed; the default is used\n",
                value);
        WriteRegistryString("PerfOverlay", LevelNames[PERF_OVERLAY_OFF]);
      }
    }
  }
  return ChosenLevel;
}

void CPerfOverlay::SetLevel(int32 level) {
  if (level < 0 || level >= NUM_PERF_OVERLAY_LEVELS)
    level = PERF_OVERLAY_OFF;
  if (level != GetLevel()) {
    // the peaks are the most since this level was chosen; the figures start
    // again
    RowsCounted = false;
    FiguresMade = false;
    WindowStarted = false;
    GraphCount = 0;
  }
  ChosenLevel = (int8)level;
  WriteRegistryString("PerfOverlay", LevelNames[level]);
}

void CPerfOverlay::LoadBinding() {
  std::string text, error;
  if (!UserSettingsGet("Bindings", "PERF_OVERLAY", &text)) {
    WriteBinding(); // F9
    return;
  }
  unsigned initiator[USER_SETTINGS_NUM_WAYS], order[USER_SETTINGS_NUM_WAYS];
  if (!ParseBindings(text.c_str(), initiator, order, &error)) {
    fprintf(stderr, "sa.ini: [Bindings] PERF_OVERLAY=%s: %s; F9 is used\n",
            text.c_str(), error.c_str());
    return;
  }
  // the keys only: the mouse's and the pad's buttons are the game's
  for (int32 i = 0; i < 2; i++) {
    BindingKeys[i] = initiator[KEYBOARD + i];
    BindingOrder[i] = order[KEYBOARD + i];
  }
}

void CPerfOverlay::WriteBinding() {
  unsigned initiator[USER_SETTINGS_NUM_WAYS] = {BindingKeys[0], BindingKeys[1],
                                                0, 0};
  unsigned order[USER_SETTINGS_NUM_WAYS] = {BindingOrder[0], BindingOrder[1], 0,
                                            0};
  UserSettingsSet("Bindings", "PERF_OVERLAY", FormatBindings(initiator, order));
}

void CPerfOverlay::BeginFrame() {
  const int32 level = GetLevel();
  if (level != WantedApplied) {
    PortRendererStatsWanted(level != PERF_OVERLAY_OFF);
    WantedApplied = level;
  }
  FrameTimed = level != PERF_OVERLAY_OFF;
  if (!FrameTimed)
    return;
  const unsigned long long now = NowNs();
  PortRendererStats stats;
  PortRendererGetStats(&stats);
  if (FrameStart && WindowStarted) {
    const float ms = (float)(Since(now, FrameStart) / 1e6);
    GraphMs[GraphNext] = ms;
    GraphNext = (GraphNext + 1) % GRAPH_FRAMES;
    if (GraphCount < GRAPH_FRAMES)
      GraphCount++;
    Current.frames++;
    Current.frameMs += ms;
    if (ms > Current.slowestMs)
      Current.slowestMs = ms;
    if (MainNsThisFrame) {
      Current.mainMs += MainNsThisFrame / 1e6;
      Current.mainFrames++;
    }
    Current.shadowCpuMs += ShadowNs / 1e6;
  }
  MainNsThisFrame = 0;
  ShadowNs = 0;
  if (!WindowStarted) {
    WindowStarted = true;
    PortRendererGetStats(&Current.stats);
    StartWindow(now);
  } else if (Current.frames &&
             Since(now, Current.start) >= REFRESH_MS * 1000000ull) {
    MakeFigures(now);
    if (level == PERF_OVERLAY_DETAILED) {
      CountRows();
      ReadMemory();
    }
    StartWindow(now);
  }
  FrameStart = now;
  MainWaitAtStart = stats.mainWaitNs;
}

void CPerfOverlay::Process() {
  // the key, during play (the menus take the keyboard)
  if (FrontEndMenuManager.m_bMenuActive)
    return;
  for (int32 i = 0; i < 2; i++) {
    if (BindingKeys[i] != USER_SETTINGS_KEY_NONE &&
        ControlsManager.GetIsKeyboardKeyJustDown((RsKeyCodes)BindingKeys[i])) {
      SetLevel((GetLevel() + 1) % NUM_PERF_OVERLAY_LEVELS);
      break;
    }
  }
}

void CPerfOverlay::BeginShadowMap() {
  if (FrameTimed)
    ShadowStart = NowNs();
}

void CPerfOverlay::EndShadowMap() {
  if (FrameTimed)
    ShadowNs += Since(NowNs(), ShadowStart);
}

void CPerfOverlay::EndMainWork() {
  if (!FrameTimed || !FrameStart)
    return;
  PortRendererStats stats;
  PortRendererGetStats(&stats);
  const unsigned long long busy = Since(NowNs(), FrameStart);
  const unsigned long long waited = Since(stats.mainWaitNs, MainWaitAtStart);
  MainNsThisFrame = busy > waited ? busy - waited : 1;
}

void CPerfOverlay::Draw() {
  const int32 level = GetLevel();
  if (level == PERF_OVERLAY_OFF || !FiguresMade ||
      FrontEndMenuManager.m_bMenuActive)
    return;
  const bool detailed = level == PERF_OVERLAY_DETAILED && RowsCounted;

  // the font's settings put back after: the HUD's are kept for what follows
  // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
  const CFontDetails before = CFont::GetDetails();
  CSprite2d::BeginCentred43();
  CSprite2d::SetHudAnchor(CSprite2d::HUD_ANCHOR_RIGHT,
                          CSprite2d::HUD_ANCHOR_MIDDLE);

  CFont::SetProportional(true);
  CFont::SetBackground(false, false);
  CFont::SetFontStyle(FO_FONT_STYLE_STANDARD);
  CFont::SetScale(SCALE_HUD_X(TEXT_SCALE_X), SCALE_HUD_Y(TEXT_SCALE_Y));
  CFont::SetEdge(0);
  CFont::SetDropShadowPosition(0);
  CFont::SetJustify(false);
  CFont::SetWrapx(SCREEN_WIDTH);
  CFont::SetRightJustifyWrap(0.0f);

  const float middle = SCALE_HUD_Y(MIDDLE_Y);
  const float padding = SCALE_HUD_X(PADDING);

  // the first column at the right edge: the times, and at Detailed the
  // streaming, the memory and the renderer
  Column main;
  main.right = HUD_RIGHT_X(MARGIN) - padding;
  main.left = HUD_RIGHT_X(MARGIN + COLUMN_WIDTH) + padding;
  const int32 lines = (detailed ? DETAILED_LINES : SIMPLE_LINES) -
                      (AddressSizeMB > 0.0 ? 0 : 1);
  const float mainHeight =
      LinesHeight(lines, detailed ? 3 : 0) + SCALE_HUD_Y(GRAPH_HEIGHT + 2.0f);
  const float mainTop = middle - mainHeight / 2;
  main.y = mainTop + SCALE_HUD_Y(PADDING);
  AddQuad(HUD_RIGHT_X(MARGIN + COLUMN_WIDTH), mainTop, HUD_RIGHT_X(MARGIN),
          mainTop + mainHeight, BACKGROUND);

  // the second at Detailed: the pools and lists
  Column pools;
  const float poolsHeight = LinesHeight(POOL_LINES, 1);
  const float poolsTop = middle - poolsHeight / 2;
  if (detailed) {
    const float edge = MARGIN + COLUMN_WIDTH + COLUMN_GAP;
    pools.right = HUD_RIGHT_X(edge) - padding;
    pools.left = HUD_RIGHT_X(edge + POOLS_WIDTH) + padding;
    pools.y = poolsTop + SCALE_HUD_Y(PADDING);
    AddQuad(HUD_RIGHT_X(edge + POOLS_WIDTH), poolsTop, HUD_RIGHT_X(edge),
            poolsTop + poolsHeight, BACKGROUND);
  }

  // the panels and the graph's bars (under the FPS line) are drawn first; the
  // text goes to the font's buffer, drawn over them
  DrawGraph(main.left, main.right, main.y + SCALE_HUD_Y(LINE_HEIGHT));
  DrawQuads();
  DrawMain(main, detailed);
  if (detailed)
    DrawPools(pools);
  RenderFontBuffer();

  CSprite2d::ClearHudAnchor();
  CSprite2d::EndCentred43();
  CFont::SetDetails(before);
}
