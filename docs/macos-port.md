# The macOS port

The PC game on macOS (Apple Silicon and Intel), as a `.app`, next to the Linux port ([linux-port.md](linux-port.md),
#4427) and the x64 build (#4421). Tracking issue: #4657. The same rules as the Linux port's apply (user, 2026-11-30):

- **The port's code is behind its platform define.** (Until the split of 2026-12-07, `src/` changed only through
  `GTA_PORT` forms, with the original text in the `#else`; sa_modern's `src/` now has those forms without the switch.)
- **PC's own code over thin platform layers**, PC's visuals and behaviour only (no Android visual changes).
- **No game files** in the tree, in CI or in the `.app`: the player points it at their own copy of the PC game.

## Decisions (#4658, user, 2026-11-30)

- **Renderer: Metal** (user, 2026-12-01, #4680), replacing the first choice, ANGLE (RWMBR's GL ES 2 driver on ANGLE's
  GL ES on Metal; #4662 closed as superseded: Homebrew has no ANGLE, and MacPorts' is built on desktop GL, not Metal).
  A Metal backend for RWMBR's render queue, next to its GL ES 2 and Vulkan ones. The [ANGLE](#angle) notes stay as
  the record. Work on macOS started again on 2026-12-04 (user), after the Linux port.
- **Libraries from Homebrew, bundled into the `.app`:** SDL2 (Homebrew's `sdl2`, which is now sdl2-compat on SDL3),
  OpenAL Soft (EFX), FFmpeg, libvorbis/libogg. They're copied into
  `Contents/Frameworks` at build time, so players install nothing. Homebrew has no Intel bottles any more (Intel macOS
  is its Tier 3 since September 2026), so the x86_64 build takes the same libraries from
  `port/macos/tools/build-deps.sh`, which builds them from the upstream tarballs Homebrew's formulas name
  ([CI](#ci)).

### ANGLE

Checked 2026-11-30 (#4661):

- **Homebrew has no ANGLE**: no formula (`angle`, `libangle`) or cask provides libEGL/libGLESv2 for macOS.
- **Google publishes no ANGLE binaries.** Chrome for Testing and Electron, the official builds that carry ANGLE, now
  link it into their framework: Chrome for Testing 158's `chrome-mac-arm64.zip` and Electron 45.5's
  `electron-v45.5.0-darwin-arm64.zip` hold no `libEGL.dylib`/`libGLESv2.dylib`, and the headless shell's two are
  736-byte stubs. There is no official prebuilt to fetch.
- So the CI job builds without the GL ES 2 renderer (the null one, as the headless Linux build) until #4662 settles how
  ANGLE is obtained. The options, for the maintainer: build ANGLE from its official source
  (chromium.googlesource.com/angle/angle, gn with `angle_enable_metal=true`, only libEGL and libGLESv2) in CI with
  the result cached by its commit, and the same on the user's Mac with a script in `port/macos/tools/`; or a
  third-party build (vcpkg's `angle` port, MacPorts), which would need the user's OK as a new source.

## Layout

The Linux port's folder is the shared POSIX layer: **`port/linux/` builds both**, with the Apple-only parts under
`__APPLE__` in the same files, and `port/macos/` has what only the `.app` needs.

- `PLATFORM_LINUX` keeps its name and is defined on macOS too. It names the shared POSIX port layer: `src/`'s eight
  tests of it all mean "a port: no DirectX SDK, the port's device", which holds on macOS. Renaming it to a
  `PLATFORM_POSIX` would touch `src/` for nothing.
- `PLATFORM_MACOS` is defined on macOS as well, for anything Apple-only that a define should name. The platform
  layer's own Apple arms test `__APPLE__`, as system code does.
- `port/macos/`: `bundle.cmake` (the `.app`, included by `port/linux/CMakeLists.txt` on Apple), `Info.plist.in`, and
  `tools/`: `make-icon.py` (the icon, drawn at build time: no image in the tree, none of the game's),
  `bundle-dylibs.py` (the libraries into the `.app`), `make-universal.py` (two `.app`s into one) and
  `start-check.sh` (CI's start with no game files).

### Platform layer

What the shared layer needed for macOS (#4661):

| Linux | macOS |
|---|---|
| unnamed POSIX semaphores (`sem_init`, `sem_timedwait`): Win32 semaphores in `win32.cpp`, RWMBR's `OS_Semaphore` | `sem_init` fails with `ENOSYS` and there's no `sem_timedwait`: `platform/port_semaphore.h`'s `PortSemaphore`, a count under a mutex and condition on Apple, `sem_t` on Linux as before |
| `fopencookie` for text-mode reads (CR LF to LF) | BSD's `funopen`, with the same reader |
| `pthread_setname_np(thread, name)` | names only the calling thread: the render queue's thread names itself |
| `__executable_start` in the stack-check message | not in Mach-O: libSystem's own `__stack_chk_fail` stays |
| `/proc/self/fd/<n>` for a folder path too long for the game's buffers | no `/proc`: a symlink `/tmp/gtasa-<uid>-<hash>` to the folder, made by and for the user |
| `$XDG_DATA_HOME/gtasa-pc`, `~/.local/share/gtasa-pc` | `~/Library/Application Support/gtasa-pc` |

Everything else in `port/linux/platform/` (the Win32 subset, the CD stream on pthreads, settings, DirectInput on SDL,
the crash handler with `backtrace`), `audio/` and `movie/` is POSIX and SDL and builds as it is. The 64-bit forms are
the x86-64 and arm64 Linux builds' (#4659, #4660): macOS is LP64 like Linux, and its arm64 build gets
`-ffp-contract=off` as Linux's does.

### Folders

- **Data folder:** `--data <folder>`, else `$GTASA_DATA`, else the working directory, else the one remembered from the
  last start that found it (`data-folder` in the user folder), else the folder the `.app` is in. A `.app` started from
  the Finder (or `open`) starts in `/` with no arguments: when none of those is the game's, a folder chooser
  (`platform/data_folder_macos.mm`, AppKit's `NSOpenPanel`, #4673) asks for the game's folder until the player picks
  one with `models/gta3.img` and `data/gta.dat` (saying why another isn't) or cancels; the folder chosen is remembered,
  so it's asked once. A start from Terminal in another folder gets the message as before, and so does one with
  `$GTASA_PORT_NO_MESSAGE_BOX` (tests); `$GTASA_PORT_DATA_CHOOSE` stands for the player's pick in tests. The
  remembered folder is shared with Linux.
- **User folder** (saves, `sa.ini`, the settings ([docs/settings.md](settings.md)), Gallery, User Tracks): `$GTASA_USER_DIR`, else
  `~/Library/Application Support/gtasa-pc`.
- An older macOS gives a Finder start a `-psn_...` argument: it's dropped.

## Building

On a Mac with Xcode's command line tools and Homebrew:

```sh
brew install cmake pkgconf sdl2 openal-soft ffmpeg libvorbis libogg shaderc spirv-cross
cmake -S port/linux -B build/macos -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build/macos -j8
build/macos/gtasa-pc.app/Contents/MacOS/gtasa-pc --data "/path/to/GTA San Andreas"
```

CMake finds Homebrew's keg-only OpenAL Soft by itself (`/opt/homebrew/opt/openal-soft` or `/usr/local/opt/...`). The
same switches as on Linux apply: `-DGTASA_PORT_WINDOW=headless`, `-DGTASA_PORT_AUDIO=null`, and so on.

### The .app

`gtasa-pc.app/Contents/MacOS/gtasa-pc`, with `Info.plist` (bundle id `io.github.almamu.gtasa-pc`, high resolution,
category games, `LSMinimumSystemVersion` the deployment target or the build machine's macOS, as Homebrew's bottles are
built for it) and `Resources/gtasa-pc.icns`. After each link `bundle-dylibs.py` copies every library the executable
loads from outside `/usr/lib` and `/System` into `Contents/Frameworks`, recursively, points the load commands at
`@rpath/<name>` (rpath `@executable_path/../Frameworks`), adds sdl2-compat's SDL3 (loaded with `dlopen`, so no load
command names it), and signs each library and the `.app` ad hoc. `-DGTASA_MACOS_BUNDLE_LIBS=OFF` only signs.

### Universal

Homebrew's bottles are the build machine's architecture only, so one build is one architecture
(`CMAKE_OSX_ARCHITECTURES` arm64 or x86_64, the build machine's by default; arm64 is `GTASA_PORT_ARCH` aarch64). The
universal `.app` is two builds joined: `make-universal.py arm64/gtasa-pc.app x86_64/gtasa-pc.app gtasa-pc.app` runs
`lipo` on each Mach-O file and signs the result again.

## On a Mac

The user's Mac (2026-12-04): Apple Silicon (arm64), macOS 27.2.1, Xcode, Homebrew. Agents work only in a test folder
there (a clone of the repo, the builds, a copy of the user's PC game files), with the user folder pointed into it
(`GTASA_USER_DIR`), so nothing is written to `~/Library`.

### What it needed

Homebrew already had `sdl2` (sdl2-compat 2.32.10 on `sdl3` 3.4.22), `libvorbis` and `libogg`. Installed for the port:
`cmake`, `ninja`, `pkgconf`, `openal-soft` (1.25.2, keg-only: CMake finds it) and `ffmpeg` (9.1; the Mac's
`ffmpeg-full` is keg-only and pkg-config doesn't see it), and `spirv-cross` for the Metal backend's shaders (#4680).
(The SDK headers came from the toolchain zip then; since 2026-12-07 nothing does.) Xcode's `metal` compiler isn't installed
(`xcodebuild -downloadComponent MetalToolchain` would fetch it): nothing needs it, as Metal compiles MSL source at run
time.

```sh
cmake -G Ninja -S port/linux -B build/macos -DCMAKE_BUILD_TYPE=RelWithDebInfo   # 514 steps, 11 s on the Mac's 14 cores
cmake --build build/macos
```

### First run (#4674)

With the null renderer (no GL ES on macOS; the [Metal](#metal) backend came next, #4680), arm64, the game's files from the user's PC copy:

- **Headless** (`-DGTASA_PORT_WINDOW=headless`, `GTASA_HEADLESS_FRAMES=3000 GTASA_PORT_PLAY=1`): it loads, goes into
  a new game (state 9), plays 1,800 frames and exits 0, as the Linux arm64 build did under qemu (#4660).
- **SDL2 window** (cocoa): the window failed at first. SDL2's window was always made for a GL ES 2.0 context, which
  macOS hasn't got ("Could not initialize OpenGL / GLES library"), even in the null renderer's build. That build now
  makes a window with no GL context (`GTASA_PORT_RENDERER_NULL`, `platform/window_sdl2.cpp`), on Linux too. Then: the
  selection window draws (its renderer list is empty in a null build), the front end runs (states 0-7), Return on
  "Start Game" and "New Game" (keys through `GTASA_PORT_TEST_PAD`'s FIFO) load the level (state 8) and the game runs
  (state 9) for 60 s, and the window's quit ends it with exit 0. The window is black: nothing draws yet.
- Sound: OpenAL Soft on CoreAudio opened (`ALSOFT_DRIVERS=null` on the headless run); checked properly with #4663.
- Not tried: the x86_64 `.app` (the Mac's Homebrew is arm64 only; CI builds and starts it), the default user folder in
  `~/Library/Application Support` and the `/tmp` alias of a long folder path (they'd write outside the test folder).

## Metal

The renderer (#4680): RWMBR's driver as on Linux, with a third backend for its render queue, `rq/metal`
(`port/linux/renderer/RWMBR/SDK/rq/metal/`, Objective-C++ with ARC), written after `rq/vulkan`: the same commands,
the same structure (device, shaders, state, buffers, textures), the same GL state mappings.

- **One backend, no prefix.** macOS links Metal's set alone (`RQ_SINGLE_BACKEND`): `RQBackend.cpp` leaves out
  its dispatchers and the set keeps the common names (no `RQ_BACKEND_PREFIX`, so `rq/RQBackendNames.h` changes
  nothing and `RQ_BACKEND_MEMBER(Create)` is `Create`). There's no selection window ([Start-up](#start-up)). The driver's other units compile against the Khronos headers
  in `thirdparty/khronos` with no GL library: the one GL call outside `rq/es2`, `DXTTextureSwizzler.cpp`'s upload
  wrapper, is left out (`GTASA_PORT_NO_GL`).
- **Shaders:** the ES2 builder's GLSL, turned into Vulkan GLSL by `rq/vulkan/RQVKGLSL.cpp` (the driver's common code
  since #6018), compiled to SPIR-V by shaderc and to MSL by SPIRV-Cross (Homebrew's `shaderc`, `spirv-cross`), which Metal
  compiles at run time. Xcode's offline `metal` compiler isn't needed. SPIRV-Cross's bindings: the uniforms' block at
  buffer 16 in both stages, the three texture units at texture and sampler 0-2, each attribute its own vertex buffer
  at its `VAT_` index. A new shader takes 50-60 ms on the M4 Pro the first time (shaderc, SPIRV-Cross and Metal's
  compiler); Metal's own cache makes the next start's 10 front-end shaders 50 ms in all. Since #5171 every shader the
  renderer can ask for is compiled in the background as it starts ([Hitches](#hitches-shader-compiles-5171)).
- **Rows:** as `rq/vulkan`, GL's row order is kept: SPIRV-Cross flips each vertex's y (Metal's clip space has y up and
  its first framebuffer row at the top), so viewports and scissors have GL's numbers, GL's counter-clockwise front
  faces are clockwise, and only the swap's pass turns the picture up.
- **Window:** SDL2's window with `SDL_WINDOW_METAL` and `SDL_WINDOW_ALLOW_HIGHDPI`, a Metal view
  (`SDL_Metal_CreateView`) whose `CAMetalLayer` the backend draws (`PortWindowUseMetal`, `PortWindowMetalLayer`).
  The layer's drawable is the window's pixels (1600x1200 for an 800x600 window on the Retina display); the back
  buffer stays the video mode's and the swap scales it with its aspect, through PC's gamma ramp, as on Linux.
- **Frames:** three in flight (a semaphore), each a command buffer and a ring of shared buffers for its vertices,
  indices and uniforms. A buffer's update is a new `MTLBuffer` (the command buffers keep the old alive). A texture's
  mip is written by the CPU when no unfinished frame uses it, else copied by a blit in the frame's commands, so draws
  before and after it see the old and new mip, as GL's do.
- **What Metal lacks:** triangle fans (`RDM_TriFan`, `RDM_Quads` become triangle lists of 16- or 32-bit indices),
  `vkCmdClearAttachments` (glClear inside a pass is a quad of the clear's colour and depth, with stencil replace), a
  scaling blit (the camera's copy of the back buffer is a draw), 24-bit depth (32-bit float with 8-bit stencil), GL's
  packed 16-bit formats in GL's bit order (565, 5551, 4444 are widened to RGBA8), swizzles on render targets (a 565
  target is sampled through a swizzled view). DXT1, 1A, 3 and 5 are BC1-3 (Apple's GPUs sample them on macOS); DXT1
  without alpha samples alpha 1 through a swizzle, as GL's RGB DXT1.
- **2D depth** (#4934, #4940) is the driver's (`baim2dgl.cpp`), so Metal has it as it is. **MSAA** (#4946): the back
  buffer multisampled (1, 2 and 4 samples on the M4 Pro), resolved as each pass on it ends
  (`StoreAndMultisampleResolve`); FXAA is the swap's pass with `fxaa_glsl.h`.
- **Smooth Gradients** (#5614, Display Setup > Advanced, on by default; [linux-port.md](linux-port.md#smooth-gradients)):
  on, the back buffer, its multisampled colour and the render targets are `RGBA16Unorm` (every Mac's GPU draws to,
  blends into and filters it), the pipelines are made for that format (part of their key, with the clear's and the
  back buffer copy's), and the swap's pass is `rq/vulkan`'s smooth one (the 16-bit gamma ramp and the dither,
  `glue/smooth_glsl.h`), compiled to MSL as the others are. The row is taken at the swap that follows it, which makes
  the back buffer and the targets' textures again, as a mode change does: no restart. Built by CI; not run on a Mac
  yet (the test Mac was offline when it was written).

### Start-up

macOS has one renderer, Metal, so the `.app` starts the game directly, with no start-up selection window (user,
2026-12-04, #4682). Linux and Windows non-matching builds keep the window on every start: they offer several renderers
(OpenGL and Vulkan; D3D9 on Windows). `PortSelectDevice` (`platform/osw_linux.cpp`) skips the window in any build
whose renderer list has one entry, as `$GTASA_PORT_SELECT=skip` does, and takes what the window would have
preselected:

- the display saved in `sa.ini` (`[Display] Display`), else the first (the main display);
- the video mode: the menu's resolution saved in `sa.ini` (`[Display] Resolution`), else 800x600. Every mode is full screen on the
  desktop, as on Linux: the window takes the display's full screen with no mode change and the renderer scales the
  back buffer to it; Display > Screen's Display Mode (`[Display] WindowMode`, #5808) can make it a window that can be
  sized (Windowed, drawn at the window's Retina pixels) or Borderless (the same desktop full screen there);
  `$GTASA_PORT_WINDOWED` forces a window of the mode's size;
- the renderer, Metal.

The in-game Display Setup menu still changes the resolution, and a renderer that fails to start still says why in a
message box. With `$GTASA_PORT_TRACE` the start prints `selection: one renderer, no window`.

### Frames against Vulkan

The scene hook (`port/linux/tools/scene-hook.patch`) on both: the Mac's arm64 Metal build (the window on the Mac's
screen, its back buffer through the test pad's `screenshot`), and the Linux port's x86-64 Vulkan build on lavapipe
(`side-by-side.py linux --renderer vulkan`), compared with `side-by-side.py compare` (A Vulkan, B Metal):

| scene | \|A-B\| | PSNR | \|A-B\| of 8x8 means |
|---|---|---|---|
| grove-noon | 4.2 | 25.9 | 1.0 |
| grove-evening | 4.1 | 27.1 | 1.3 |
| grove-night | 1.7 | 33.4 | 0.7 |
| car-close | 3.0 | 30.8 | 0.7 |
| skyline | 1.7 | 30.7 | 0.5 |
| shadow-noon | 3.9 | 25.4 | 1.5 |
| copcar-envmap | 8.2 | 19.7 | 5.4 |
| casino-envmap | 0.3 | 49.6 | 0.2 |
| restaurant-dual | 1.0 | 30.0 | 0.4 |
| grove-hud | 4.2 | 25.9 | 1.0 |
| underwater | 0.6 | 46.3 | 0.4 |
| fx-night | 9.4 | 25.9 | 2.5 |

Every scene draws as Vulkan's: the world, the sky, the peds and CJ (skinned), the cars' env maps, the stencil
shadows, the interiors, the water, the HUD and the post effects. What differs is filtering (Apple's anisotropic
sampling against lavapipe's), a bird that one run has, the night vision's random noise (fx-night), and the cop car's
place in copcar-envmap: it has settled a little further along (the Mac ran at 120 frames a second, lavapipe at 40), so
its whole outline shows in the difference. The Mac's scenes ran at 120 frames a second, the display's refresh (the
layer's vsync with the frame limiter off). The front end, the legal screen, the main menu and a new game (the intro's
cutscene) draw too.

### Hitches: shader compiles (#5171)

The user saw the game lag from time to time on the Mac (M4 Pro, 120 Hz). Every frame of 25 ms or longer in a
fly-through of Los Santos had a first-time shader compile in it (all but one of 21; that one new pipeline states): 30-45 ms of Metal's compiler a stage (1-2 ms of shaderc
and SPIRV-Cross), so 75 ms for a shader's two stages, plus 8-10 ms for each new pipeline state; several met together
made frames of 200-600 ms. Nothing else made a long frame: no wait on the CD stream, texture uploads under 0.1 ms a
frame. Metal keeps what it compiles in the app's cache (`$(getconf DARWIN_USER_CACHE_DIR)/<bundle id>/com.apple.metal`,
by the source, kept across builds of the same bundle id): a shader met before costs about 3 ms, a pipeline about 1 ms.
But the game has 2,846 different shader stages (`tools/vkspirv.py`'s `reachable()`: the pipelines, texture, alpha test,
fog, the colour terms and 0-7 lights) and meets new ones all through play.

So `RQMTLShader.mm` compiles all of them in the background as the renderer starts (its first shader, on the main
thread: the builder's sources for `reachable()`'s 2,288 flag sets), on a quarter of the cores (at most four threads,
utility QoS), the most common first (the fewest lights, the default pipelines); the draws find them made, and one not
reached yet is compiled where it's met, as before. The first start with an empty Metal cache takes 2-3 minutes of
those threads (138 s on the M4 Pro, while the game plays); later starts 1 s. The functions cost about 50 MB.
`$GTASA_PORT_METAL_PRECOMPILE=0` turns it off; `$GTASA_PORT_TRACE` prints the start and the end.

The fly-through (never committed: a hook in `CGame::Process` moving the camera and the player at 40 m/s along nine
points from Grove Street through downtown, Vinewood, Santa Maria Beach and the airport back to Grove Street, 131 s;
Metal on a layer in no window under SDL's offscreen driver; frame limit 120; frames timed on the main thread), each
build with a bundle id of its own so that it started with an empty Metal cache:

| run | frames of 25 ms or more | of 50 ms or more | worst frame | shader compiles while drawing |
|---|---|---|---|---|
| before, first start | 21 (9.4 a minute) | 19 (8.5 a minute) | 610 ms | 39, 2,873 ms |
| before, second start | 2 (0.9 a minute) | 2 (0.9 a minute) | 252 ms | 53, 454 ms (new ones: the peds and cars differ) |
| after, first start | 9 (4.1 a minute) | 2 (0.9 a minute) | 100 ms | 0 |
| after, second start | 0 | 0 | 18.9 ms | 0 |

The long frames left on the first start are new pipeline states (54 in the run, 526 ms; up to 9 in one frame), which
Metal caches as well: the second start made 44 in 10 ms. The Linux port hardly has the cost: the same run on its x86-64
Vulkan build (Radeon RX 5700 XT, RADV), first start with empty caches, had 4 frames of 25 ms or more, the worst 59 ms;
shaderc takes about 1 ms a shader, and the SPIR-V and the pipeline cache are kept on disk (`RQVKCache.cpp`). Metal's
own compiler of the MSL is what's slow.

### Sound, movies and input (#4663)

On the user's Mac (arm64, the [Metal](#metal) build), with no code change needed for macOS:

- **Sound:** OpenAL Soft 1.25.2 (Homebrew) on CoreAudio, the default output ("Auriculares externos", 48000 Hz,
  stereo); the game's device opens with EAX on EFX (`EAX environment` lines as the zones change), the movies'
  without, as on Linux. Rendered to a wave file instead (OpenAL Soft's wave writer, `ALSOFT_DRIVERS=wave`) through the
  front end, loading and the intro's cutscene: 75 s of sound at -22 to -35 dBFS RMS, peaks to -4 dBFS, quiet only
  while loading (-54 dBFS).
- **Movies:** FFmpeg 9.1 (Homebrew's `ffmpeg`) decodes `Logo.mpg` and `GTAtitles.mpg` (mpeg1video, 44100 Hz sound
  through the port's DirectSound) and the Metal renderer draws them, upright and scaled to the window (window
  screenshots at frames 900 and 1500).
- **Keys:** SDL's key events, through the test pad's `key` lines (the Mac's screen was locked, so no real typing):
  Return through the legal screen, "Start Game" and "New Game" into the game.
- **Pads:** SDL2 (sdl2-compat on SDL3, which takes the Game Controller framework's pads on macOS) gives the test
  pad's virtual game controller as pad 0 with PC's PlayStation 2 layout (16 buttons, axes 0x27), and its button lines
  reach the game. No real controller was plugged into the Mac; one is for #4666.
- **Not tried** (they need someone at the Mac): real typing and Cmd+Q, the mouse (SDL's relative mode, as on Linux),
  a real controller, full screen on the display. Left for #4666.
- **The test pad's cross in the front end** (#4666): mac1's one try with the virtual pad's south button (cross) didn't
  get past the menu while Return keys did. The mapping is right: SDL's mapping of the virtual pad on macOS
  (`a:b0,b:b1,x:b2,...`) is the same as on Linux, its south button is DirectInput's button 2, and
  `UpdateJoyInConfigMenus_ButtonDown` makes that cross. It was focus: SDL drops a pad's button presses while none of
  the app's windows has keyboard focus (the hint `SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS` is off by default), and the
  Mac's screen was locked. A test with a hidden window and no focus read no presses, and read them with the hint on.
  With the screen unlocked, the game's window took focus and three crosses went from the menu into a new game
  (state 9). The test pads now turn the hint on, since the test pad's `key` lines are pushed as events and arrive
  either way. Players keep SDL's default, which is PC's behaviour (`DISCL_FOREGROUND` pads).
- **A real pad: the wired Xbox Series X|S controller** (045e:0b12, USB, Bluetooth off; #4666, 2026-12-05). It works
  with no change. macOS binds its own driver to the wired pad (`com.apple.gamecontroller.driver.XboxGamepad`, a
  DriverKit extension that makes a HID gamepad, usage 1/5), and the Game Controller framework offers it. The bundled
  SDL (sdl2-compat 2.32.74 on Homebrew's SDL3 3.4.22, no libusb) takes it through its MFi driver as
  "Xbox Series X Controller" (045e:0b13, the framework's product id), about 90 ms after the pad subsystem starts, on
  the first event pump. SDL's HIDAPI drivers leave it alone (`driver = NONE (DISABLED)`, also with the HIDAPI Xbox
  hints on), so libusb isn't needed and wouldn't be used. The pad comes too late for `diPadInit` in `WinMain`, so the
  game takes it through the hot-plug path (#4641): `SDL2: Xbox Series X Controller plugged in`, `pad 0: ... a game
  controller`, `pads: 1 attached`. In a windowed run with the user at the Mac, the pad drove the menus (A, B, D-pad),
  and a headless SDL program counted 150 of their presses. The user's earlier run where it did nothing had the pad
  connected badly: the kernel log shows the cable dropping (`terminateDevice: ... hardware connection lost`) at
  02:19 and again at 02:23. **If the pad isn't seen, unplug it and plug it in again**, in or out of the game. Two
  limits: the Game Controller framework needs the Cocoa event loop, so a run on SDL's `offscreen` driver sees no pad
  (with `SDL_JOYSTICK_MFI=0` SDL's IOKit driver takes it instead), and without focus SDL drops a pad's presses unless
  `SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS` is on (above). Bluetooth pads go the same way, through the Game Controller
  framework. The app needs no Bluetooth usage description, since it doesn't use CoreBluetooth itself.
- **A pad SDL doesn't know** (#5547): as on Linux ([docs/linux-port.md](linux-port.md#input)), each pad's stderr line
  gives its name, GUID and SDL's mapping, and `gamecontrollerdb.txt` in the user folder
  (`~/Library/Application Support/gtasa-pc`) adds or replaces mappings; leave a line's `platform:` field out (SDL
  skips a line whose platform isn't the one it runs on).

### Checks without a person (#4666)

These were run on the user's Mac (M4 Pro, macOS 27.2.1) without opening a window: headless builds, no sound
(`-DGTASA_PORT_WINDOW=headless -DGTASA_PORT_AUDIO=null`), and the user folder in the test folder.

- **The x86_64 slice under Rosetta.** The Mac's Homebrew has arm64 bottles only, so the x86_64 build here is the
  headless one, linked to nothing but the system's libraries (`PKG_CONFIG_LIBDIR` empty, Homebrew's libvorbis and
  libogg headers for the stubs, `-DCMAKE_OSX_ARCHITECTURES=x86_64`). Under `arch -x86_64` it loads, goes into a new
  game (state 9), plays its 3,000 frames and exits 0, as the arm64 build does. The `.app`'s x86_64 slice with its
  bundled libraries starts in CI under Rosetta (the `universal` job), and CI's render check draws with Metal from it.
- **Saves between the Mac, Linux and PC.** The scene hook (`port/linux/tools/scene-hook.patch`, never committed)
  was applied to three headless builds: the Mac's arm64 and x86_64 builds (Rosetta), and the Linux port's x86-64
  build here. Each made a new game, put the player at the Grove (grove-noon, money 4464) and saved in slot 1 through
  `C_PcSave::SaveSlot`. Then each build loaded the others' saves (`GTASA_LOAD_SLOT`, as the menu's load screen does)
  and reported the player 100 frames later:

  | save made by | loaded by | player | area | clock | money |
  |---|---|---|---|---|---|
  | Linux x86-64 | Mac arm64, Mac x86_64 | 2475.00 -1668.00 13.32 | 0 | 18:03 day 2 | 4464 |
  | Mac arm64 | Linux x86-64, Mac x86_64 | 2475.00 -1668.00 13.32 | 0 | 18:03 day 2 | 4464 |
  | Mac x86_64 | Linux x86-64, Mac arm64 | 2475.00 -1668.00 13.32 | 0 | 18:03 day 2 | 4464 |
  | PC's own ("Ryder", the user's PC copy) | Mac arm64, Mac x86_64 | 2495.47 -1710.70 1014.74 | 3 (CJ's house) | 6:38 day 5 | 739878 |

  The three saves are 202,752 bytes each, with the same 34 blocks at the same offsets. The bytes that differ are the
  runs' own state: timers, random car generators and peds, and uninitialised padding, as between the Linux builds
  (#4668). They are in 14 of the 34 blocks, at most 643 bytes in a block. The save is 18:03 because PC's save adds
  six hours to the 12:00 scene. The Linux builds read and write PC's format, and PC's own save loads on the Mac
  ([x86-64](linux-port.md#x86-64), #4668), so a save goes from a Mac to Windows as a Linux one does. A Mac save in
  the Windows game is still on the list for the user below.
- **Full screen and window sizes**: CI's render check (`GTASA_PORT_RENDER_CHECK_MODES`, [CI](#ci)) on the runners'
  displays: the window goes to full screen and back to an 800x600 window, as the game's mode changes do, and the
  window's and the Metal drawable's sizes are checked (#5004: full screen at each runner's desktop size, 1024x768 and
  1920x1080, then 800x600, the drawable the window's pixels each time). It isn't run on the user's Mac, since it
  takes over the display.

**For the user** (these need hands at the Mac or another machine):

- [ ] Real typing in the game and the menus, Cmd+Q and the window's close button.
- [ ] The mouse: the menus' cursor, and the camera in play (SDL's relative mode, the cursor hidden and kept in the
      window).
- [ ] A real controller (an Xbox, PlayStation or MFi pad over USB or Bluetooth): the menus and play, with the
      PlayStation 2 layout's buttons. The wired Xbox Series pad drives the menus (2026-12-05, above); play, and a
      Bluetooth pad, still to try.
- [ ] Full screen on the real display, the menu's resolution changes, and moving between Spaces or displays.
- [ ] The data folder chooser panel on a Finder start (#4673): choosing the folder, cancelling, a wrong folder.
- [ ] A save made on the Mac loaded in the Windows game, and a Windows save loaded on the Mac.
- [ ] The CI's universal `.app` (an artifact of the macos-port run) started from the Finder after `xattr -dr
      com.apple.quarantine`, played a little in x86_64 under Rosetta (Get Info, "Open using Rosetta").

## CI

**The x86_64 libraries (2026-12-27).** From 2026-12-11 every `build (x86_64)` failed at the 12-minute timeout of its
Homebrew step: Homebrew stopped building bottles for Intel macOS (its warning: Tier 3 since September 2026), so
`brew install` planned 23 source builds (the runner's own cmake and pkgconf upgraded, FFmpeg's GPL encoders, python)
and was still bootstrapping cmake when the step ended. `port/macos/tools/build-deps.sh` now builds the libraries on
that runner from source, at Homebrew's versions and from the tarballs its formulas name, each checked by sha256:
SDL3 with sdl2-compat, OpenAL Soft, libogg, libvorbis, FFmpeg (LGPL: every native decoder, demuxer and parser, no
encoders, muxers, filters, devices or network; avformat, avcodec, avutil, swscale and swresample), shaderc (with
glslang, SPIRV-Tools and SPIRV-Headers at its DEPS revisions) and SPIRV-Cross, into `~/gtasa-macos-deps`, with
absolute install names as Homebrew's, so `bundle-dylibs.py` bundles them the same way. The folder is cached
(`actions/cache`, keyed on the runner, the architecture and the script's hash): a run builds it only on a miss and
saves it at once. A pull request's cache is visible to that pull request only, so `macos-port.yml` also runs on a push
to main that changes the script (or the workflow), which saves it in main's scope for every pull request. arm64 stays
on Homebrew's bottles; its hang guard now kills brew's whole process group after 5 minutes (a plain `alarm` on brew
didn't stop it: try 1 of the failed runs went on past 5 minutes and the step's own timeout ended it).

`.github/workflows/macos-port.yml` (#4664): on pull requests that touch `port/**`, `src/**`, `thirdparty/**` or the
workflow, and by hand (`workflow_dispatch`). It was manual only while macOS waited (2026-12-01 to 2026-12-04). It's separate from `verify.yml`, whose `gates` stays the one required check. No secrets, no
game files and no SDK: RenderWare's headers are `src/RenderWare/include`'s ([renderware-headers.md](renderware-headers.md)).

- `build (arm64)` on `macos-15` (GitHub has retired `macos-14`: a job on it is refused as "not supported") and
  `build (x86_64)` on `macos-15-intel`: the libraries (Homebrew's on arm64; on x86_64 build-deps.sh's, above),
  configure, build, the `.app`'s layout, load commands and
  signature. Then a **start with no game files**, first with Homebrew there (dyld's list of what it loads printed),
  then with Homebrew's Cellar (and on x86_64 build-deps.sh's folder) moved away, so only bundled libraries can load. `start-check.sh` runs it in a scratch `HOME` six ways (no data folder,
  `--data` empty, `--data` missing, `$GTASA_DATA` empty, and from `/` with the chooser's test pick an empty folder or
  with no chooser): each must exit with status 1 and the data-folder message,
  and the user folder must have been made. Each start is limited to 60 s. The first run's start hung with no output until it was cancelled:
  sdl2-compat runs before `main` and, most likely, showed its can't-find-SDL3 alert. It looks for `libSDL3.dylib`,
  and with the bundle's link of that name the next run's starts ended at once.
- A **Metal render check** after the `.app`'s checks (#4664): `GTASA_PORT_RENDER_CHECK=1` makes the window with its
  Metal layer as the renderer does, takes the system's device, clears and presents one frame and reads back a cleared
  texture (`platform/render_check_metal.mm`), then exits before the data folder is looked for. Exit status 2 means
  the machine has no Metal device: the step passes with a notice saying it was skipped. Both runners have one,
  `Apple Paravirtual device` (unified memory on `macos-15`, discrete on `macos-15-intel`), and draw 640x480 with the
  cleared texture reading `00ff00`. With `GTASA_PORT_RENDER_CHECK_MODES` (set in CI) the window then goes to full
  screen and back to an 800x600 window, as the game's mode changes do (`PortWindowSetVideoMode`), a frame presented in
  each, with the window's and the drawable's sizes checked: full screen 1024x768 on `macos-15` and 1920x1080 on
  `macos-15-intel` (each runner's desktop), then 800x600, the drawable each time the window's pixels (scale 1 on the
  runners). The `universal` job checks both slices the same way, the x86_64 one under Rosetta, without the modes.
  On the user's Mac (M4 Pro, screen locked): `Metal device Apple M4 Pro (unified memory)`, `drawable 1280x960, command
  buffer completed, cleared texture reads 00ff00`, `ok`.
- `universal`: the two joined, checked with `lipo` and `codesign`, started the same way, the x86_64 slice under
  Rosetta (the `macos-15` runner has it).
- The first green run: https://github.com/Almamu/sa_modern/actions/runs/46532031362 (arm64 in 2 min,
  x86_64 in 5 min, universal 20 s). The `.app` has 6 libraries: SDL2 (sdl2-compat), SDL3, OpenAL Soft, libvorbis,
  libvorbisfile, libogg. FFmpeg comes in with the GL ES 2 renderer, as the movies draw with it.
- The `.app`s are kept as the run's artifacts for 7 days.

## Plan

Sub-issues of #4657:

- #4658: the dependencies and the renderer route. Done (above).
- #4659, #4660: the x86-64 and arm64 Linux builds, macOS's architectures. Done.
- #4661: the platform layer and the `.app` (this page). Built in CI, and on the user's Mac ([On a Mac](#on-a-mac)).
- #4674: the first run on a Mac: into a new game with the null renderer ([First run](#first-run-4674)).
- #4662: the renderer on ANGLE. Closed, superseded by #4680.
- #4680: the renderer, a Metal backend for RWMBR's render queue ([Metal](#metal)). Done: the front end, the movies
  and the game draw, as Vulkan's frames.
- #4663: sound, movies and input on a Mac ([Sound, movies and input](#sound-movies-and-input-4663)): sound, EAX on
  EFX, the movies and keys checked; the mouse, typing and a real controller wait for someone at the Mac (#4666).
- #4666: tests on a real Mac ([Checks without a person](#checks-without-a-person-4666)): the x86_64 slice under
  Rosetta and saves between the Mac, Linux and PC checked; a checklist for the user is left.
- #4673: the data folder chosen at first start ([Folders](#folders)).
- #4664: the CI job. Done (above).
