# Performance monitor and logs (`experimental/more-performance`)

Optional, off by default. When neither `GTASA_PERF_LOG` nor
`GTASA_PERF_OVERLAY` is set, `PerfMonitorEnabled` stays 0 and the hooks only
branch on it.

## Starting a run

From PowerShell, before starting the game:

```powershell
$env:GTASA_PERF_LOG = "$env:TEMP\sa_perf.jsonl"
$env:GTASA_PERF_LOG_FRAMES = "1"   # also writes sa_perf.jsonl.frames.csv
$env:GTASA_PERF_OVERLAY = "1"      # in-game panel (optional)
& "C:\path\to\gta_sa.exe"
```

- `GTASA_PERF_LOG=<path>` writes one JSONL line per summary interval (default
  1000 ms, `GTASA_PERF_INTERVAL_MS` changes it) plus `start`, `event` and
  `summary` lines. `GTASA_PERF_LOG=1` picks `perf_YYYYMMDD_HHMMSS.jsonl` in
  the current folder.
- `GTASA_PERF_LOG_FRAMES=1` also writes `<log>.frames.csv`, one row per frame.
- `GTASA_PERF_OVERLAY=1` draws a panel in-game with FPS/frame times, phases,
  draw/state counters, render scale, memory and a rolling frame-time graph. It
  can be used with or without a log file.
- `PerfMonitorShutdown` runs at `rsTERMINATE` and writes the final partial
  interval and the overall `summary` line.

## What is measured

- Frame time: wall-clock time between consecutive frame starts (includes
  frame-limit wait, present and loading stalls), work time, wait time, average,
  min, max, p50, p95, p99, and per-second FPS.
- Phases: `process` (`CGame::Process`), `scene` (render-list construction
  through Render Scale end), `menu` (`drawMenu`), `hud` (`Render2dStuff` and
  after-fade 2D), `present` (`RwCameraEndUpdate` + `RsCameraShowRaster`) and
  `other`.
- D3D9 counters: draw calls, primitives, vertices, indices, Draw*UP calls;
  render/texture-stage/sampler sets, texture binds, vertex/pixel shader binds,
  shader constant uploads, transforms, stream sources, index buffers, vertex
  declarations, FVF sets, render-target/depth-stencil switches and clears.
  `culled_meshes` counts per-mesh frustum culls in the D3D9 world-sector/atomic
  renderers and `culled_entities` counts large entity boxes culled in
  `CEntity::GetIsOnScreen`; both are per-frame averages in each sample.
- Every sample line breaks draws down by category (`draw_categories`: `world`,
  `atomic`, `building`, `car`, `im2d`, `im3d`, `vs`, `alpha_edges`) and counts
  material uploads (`material_sets`, per frame). The `summary` line repeats the
  overall category averages and lists the twelve `D3DRENDERSTATETYPE` ids
  changed most often per frame (`top_render_states`, as `[id, per_frame]`
  pairs).
- Context: resolution, render scale, renderer name on Windows, game state,
  menu/cutscene/area flags, working set and private memory (Windows/Linux).
- `event` lines record game/menu/cutscene/area state changes and explicit
  markers from future optimizations.

## Dashboard

Open `tools/perf-dashboard.html` in a browser (works offline, no dependencies).
Drop a run's `.jsonl` and optionally its `.frames.csv` into Run A; drop a
second run into Run B to compare baseline and candidate. It shows summary cards
with deltas, a timeline for every sample metric, a frame-time histogram from
the optional CSV, the slowest frames, and events.

## Why the JSONL/CSV split

The JSONL is cheap to keep for long sessions (one line a second) and drives the
timeline and summary. The optional per-frame CSV is only needed when a run
needs exact frame percentiles, histograms or slow-frame inspection.
