#pragma once

#include "dma.h"

// Not PC's (#6075): the performance overlay, a panel of the frame's times and
// the game's limits on the right of the screen during play (not in the menus),
// drawn with the game's own font and 2D (CFont, CSprite2d), so on every
// renderer, and placed and sized as the HUD is (HUD Aspect, HUD Scale).
//   Off: nothing drawn, nothing timed.
//   Simple: the frame rate, the frame's time and a graph of the last frames,
//     the main thread's and the render queue's thread's time, and the GPU's
//     where the renderer can time it (timestamps read a frame or more late,
//     never waited for).
//   Detailed: and the streaming (its budget, requests, evictions and waits),
//     the process's memory, the renderer's draws, triangles, instancing,
//     shadow map and pipelines, and a second column of the pools and lists:
//     what's used now, the most since the level was chosen, and the size,
//     yellow from 80% and red from 95%.
// Kept in sa.ini ([Display] PerfOverlay), chosen by Display > Other's
// Performance Overlay row, and cycled by [Bindings] PERF_OVERLAY's key (F9).
enum {
  PERF_OVERLAY_OFF,
  PERF_OVERLAY_SIMPLE,
  PERF_OVERLAY_DETAILED,
  NUM_PERF_OVERLAY_LEVELS,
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
};
