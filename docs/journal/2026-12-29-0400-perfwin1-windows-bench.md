# 2026-12-29: perfwin1, the benchmark on Windows (#6005)

**Done**: `tools/bench.py run --ssh` runs the benchmark's scenes on a Windows PC over ssh, with `tools/bench-run.ps1`
on the PC. The scene hook (`port/linux/tools/scene-hook.patch`) builds and measures in the Windows exes too.
- **The run on the PC:**
  - the hooked exe started as a scheduled task in the logged-in session, the user folder and the renderers' caches
    in the run's own folder (`$GTASA_SCENE_USERDIR`, `$GTASA_USER_DIR`);
  - the hook's markers waited for with time limits, never a second try, the game stopped by its PID;
  - each GPU's 3D load (by adapter LUID) and the CPU's clock sampled through WMI;
  - frames.txt and the log copied back, read by the same report as the Linux port's.
- **The hook on Windows:**
  - Idle's stamps by QueryPerformanceCounter and the main thread's CPU by QueryThreadCycleTime; the CD stream's
    waits are 0, as PC's CdStream has no counters;
  - the GPU each run is on named in the log;
  - `$GTASA_SCENE_D3D9_COUNT`: D3D9's device calls a frame, and how many set what was already set;
  - `--wpr`: Windows' own CPU profile of the measured part, for xperf or WPA.
- **The measurements:**
  - on the user's laptop (GTX 1050 and HD 630), at the user's sa.ini and the laptop's 1920x1080;
  - main before perf1's #6006-#6010 against main after, for D3D9, OpenGL and Vulkan on both GPUs, 252 runs;
  - the numbers and the D3D9 profile are on #6005.

**Learned**:
- **d3d9.dll's per-device method table:** it's on the heap, one per device, and the runtime rewrites it once after
  CreateDevice. Stand-ins put in it at creation counted nothing until the hook put them back every frame.
- **Localised counters:** Windows' performance counter names follow the system's language (Spanish on the laptop),
  so `Get-Counter`'s English paths fail. WMI's `Win32_PerfFormattedData_*` classes aren't translated. Their
  formatted values read 0 at every other look a second apart, so the zeros are left out.
- **The OpenGL and Vulkan caches:** without `$GTASA_USER_DIR`, the renderers' caches go to
  `%LOCALAPPDATA%\gtasa-pc`, outside the test folder. The run now sets it.
- **The launcher:** a missing exe left wscript's error box on the PC's screen for every run. The run script now
  refuses an exe that isn't there, gives up when no game starts within 30 s, and closes its own launcher.
