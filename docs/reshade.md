# ReShade (embedded)

gtasa-pc can run [ReShade](https://reshade.me/)'s own runtime inside the engine (#6241): its effects (`.fx` files), its
overlay and its add-ons, on the game's own device, with no injector, no DLL in the game folder and no hooks. It's
ReShade 6.9.1 by Patrick Mours (crosire), built from its source under its BSD-3-Clause licence. "ReShade (embedded)"
only says it's compatible with ReShade's effects, presets and add-ons: it isn't an official ReShade build, and
neither ReShade nor its author endorse gtasa-pc.

**Milestone 1:** the Vulkan renderer on Linux x86-64. **Milestone 2:** the Windows exes (x86 and x64), on the
Direct3D 11, Direct3D 12 and Vulkan renderers. Off by default; PC's Direct3D 9 driver, OpenGL and macOS don't have it
yet (below: *Other renderers*).

## Turning it on

In `sa.ini` (the user folder's, [settings.md](settings.md)):

```ini
[Display]
ReShade=1
```

and a renderer that has it: Vulkan (Linux and Windows), Direct3D 11 or Direct3D 12 (Windows) (`[Display]
Renderer=vulkan`, `d3d11`, `d3d12`, or the start-up window's choice). It's read at the start: a
change takes effect at the next one. With `ReShade=0` (the default) nothing of ReShade is loaded, no add-on is looked
for, the device is made as before and nothing in the frame costs anything: the renderer's few calls into it are behind
one test each.

The log says what it did: `reshade: ReShade (embedded) 6.9.1: settings in ...` and `reshade: ReShade (embedded) on the
Vulkan device, N add-ons loaded` (or `Direct3D 11`, `Direct3D 12`). ReShade's errors and warnings are in the ports' log too; all its messages are in
`ReShade.log`, which its overlay's Log page shows.

## The overlay

`[Bindings] RESHADE_OVERLAY` opens and closes it: **Home** by default (F10 is gtasamf's window, F9 the performance
overlay's), keyboard keys only (`Key:` and `Key2:`, as the game's other bindings are written). ReShade's own "Overlay
key" (`[INPUT] KeyOverlay` in `ReShade.ini`) is left unset so the two don't both toggle it.

While the overlay takes the keyboard or the mouse, the game doesn't see them, and the mouse is freed (not held in the
window as in play). A key held down before the overlay opened still reaches the game when it's let go. The clipboard
is the window system's. Text typed goes to the overlay's text fields (SDL's text input). Pads aren't read by the
overlay yet.

On Windows the window's own messages feed it (osw.cpp's `MainWndProc` gives each to `PortReShadeWindowMessage`
first, as ReShade's hooks of `GetMessage` and `PeekMessage` would read them): the keys as Windows' virtual-key codes
(with the left and right Shift, Ctrl and Alt), `WM_CHAR`'s text, the mouse's position, buttons and wheel. While the
overlay takes the mouse, DirectInput's mouse (the camera's) reads as still; the overlay draws its own cursor.

## Where the effects run

- **Before the HUD.** The effects draw on the 3D scene with the game's own post effects (colour filter, heat haze,
  night vision...) and motion blur in, and the HUD, the menus and the subtitles drawn over them. With Render Scale
  they draw at the scene's size, before it's filtered to the screen's. A frame with no scene (the menus, a loading
  screen) gets none.
- **The overlay on top**, on the window's image itself, as injected ReShade draws it. ReShade's screenshots
  (PrintScreen by default) are of that image: the effects, the HUD and, with its "Include overlay" option, the overlay.
- **Depth.** The game hands the effects its depth buffer itself, as `DEPTH` (`update_texture_bindings`): a copy taken
  before the post effects (the heat haze clears it), one sample (on Vulkan a multisampled one's first sample; on
  Direct3D 11 and 12 a multisampled depth isn't given), upside down (the renderers' images keep GL's row order:
  copied as it is, which is cheap). On Direct3D it's a D24S8 copy in an `R24G8_TYPELESS` texture, sampled through
  its `R24_UNORM_X8_TYPELESS` view.
  ReShade's Generic Depth add-on isn't built in. Effects that ask `bufready_depth` are told it's there. The depth is
  the game's own, not linear and not reversed: `ReShade.fxh` takes depth reversed by default, so the default
  `ReShade.ini` sets `RESHADE_DEPTH_INPUT_IS_REVERSED=0` and `RESHADE_DEPTH_INPUT_IS_UPSIDE_DOWN=1` in its global
  preprocessor definitions (logarithmic stays at `0`); `RESHADE_DEPTH_LINEARIZATION_FAR_PLANE` (1000 by default) sets how far
  away depth effects reach. The sky is at the far plane; see-through things drawn without depth (some effects, the
  water's surface) aren't in it.

## Folders

ReShade's own files are in the user folder's `reshade/` folder (`~/.local/share/gtasa-pc/reshade/`, or
`$GTASA_USER_DIR/reshade/`; on Windows `<user folder>\reshade\`, the one the log's `user folder:` line names,
or `%GTASA_USER_DIR%\reshade\`, which the Windows exes take too since #6241): `ReShade.ini`, `ReShadePreset.ini`, `ReShade.log`, its effect cache (`cache/`) and its
screenshots (`screenshots/`). The first start with it on writes a `ReShade.ini` that points it at the game folder:

| What | Default | `ReShade.ini` |
|---|---|---|
| Effects | `<game folder>/reshade-shaders/Shaders/` and below | `[GENERAL] EffectSearchPaths` |
| Their textures | `<game folder>/reshade-shaders/Textures/` and below | `[GENERAL] TextureSearchPaths` |
| Add-ons | `<game folder>/addons/` | `[ADDON] AddonPath` |
| The preset | `reshade/ReShadePreset.ini` | `[GENERAL] PresetPath` |

The paths are written in full (the game folder as it was then); change them in the overlay's settings or the file.
In any of ReShade's paths, `%GTASA_GAME_DIR%` is the game folder and `%GTASA_USER_DIR%` the user folder. Paths written
with backslashes (a `ReShade.ini` or preset from Windows) are read with slashes. Linux's file names are case-sensitive:
an effect that includes `reshade.fxh` needs the file named so.

## Installing effects

Put a shader package's `Shaders` and `Textures` folders in `<game folder>/reshade-shaders/`, e.g.:

```sh
cd "<game folder>" && mkdir -p reshade-shaders
git clone --depth 1 https://github.com/CeeJayDK/SweetFX /tmp/sweetfx
cp -r /tmp/sweetfx/Shaders /tmp/sweetfx/Textures reshade-shaders/
```

SweetFX (MIT), prod80's (MIT) and ReShade's own `reshade-shaders` (`slim` branch) work as they are. gtasa-pc ships no
effects. Some packages' licences don't allow them to be passed on (qUINT's, the legacy `DOF.fx`): install them
yourself. Presets (`*.ini` with `Techniques=`) load as in ReShade.

## Add-ons

ReShade's add-on API (version 21, `include/reshade*.hpp`) is there in full (`RESHADE_ADDON=2`): add-ons are loaded
from the add-on folder at the start, see the game's device, command lists and queue, its swapchain, its render targets
and depth buffers, and the events below, and can draw their own settings in the overlay's Add-ons page.

### Building an add-on for Windows

As for ReShade: a DLL named `*.addon64` (x64) or `*.addon32` (x86), from the add-on's source and ReShade's
`include/`, with ReShade's own project for it (upstream's examples' `.vcxproj`, MSVC). ReShade's API is exported by
`gta_sa.exe` itself (`ReShadeRegisterAddon` and the rest, `RESHADE_API_LIBRARY_EXPORT`), which an add-on's
`reshade::register_addon` finds as it finds ReShade's DLL, and the add-ons are loaded from the add-on folder with
`LoadLibraryEx`, as upstream does. ReShade's example 01-fps_limit, built by its own `fps_limit.vcxproj` unchanged
(Release, x64 or Win32), loads and shows its page in the overlay. Its `get_native()` handles are the renderer's
`ID3D11Device`/`ID3D12Device`/`VkDevice` and their objects; `get_hwnd()` is the game's window.

### Building an add-on for Linux

A Linux add-on is an ELF shared object named `*.addon` (or `*.addon64` for a 64-bit build), built from the add-on's
unchanged source against ReShade's `include/` and ImGui's headers, with gtasa-pc's Win32 compatibility header forced in
place of `<Windows.h>`: its `DllMain` becomes the object's constructor and destructor, and `K32EnumProcessModules` and
`GetProcAddress` find ReShade's API in the game, which exports it. ReShade's example 01-fps_limit, as the build makes
it (`reshade_fps_limit`, port/linux/reshade/reshade.cmake):

```sh
R=thirdparty/reshade-6.9.1; P=thirdparty/prepared/reshade-6.9.1; H=port/linux/reshade
c++ -std=gnu++17 -shared -fPIC -fvisibility=hidden -include $H/reshade_win32_compat.h \
  -I$H/include -I$P/include -I$R/deps/imgui -DImTextureID=ImU64 '-DIMGUI_USER_CONFIG="../imgui_config.hpp"' \
  -DIMGUI_DEFINE_MATH_OPERATORS -DIMGUI_DISABLE_OBSOLETE_FUNCTIONS \
  $R/examples/01-fps_limit/fps_limit_addon.cpp -o fps_limit.addon
```

Use `thirdparty/prepared/reshade-6.9.1/include` (the headers with gtasa-pc's patches: the private-data templates off
MSVC). What's different from Windows: an add-on whose `DllMain` returns `FALSE` still loads (it should refuse in
`AddonInit` instead); there's no version resource (the Add-ons page shows none); key codes are still Windows'
virtual-key codes; `get_native()` handles are Vulkan's; `get_hwnd()` is null.

### Add-on events

From the game's Vulkan renderer (port/linux/reshade/reshade_vulkan.cpp, called from rq/vulkan), and the same from
Direct3D 11 (reshade_d3d11.cpp, rq/d3d11: the immediate context is the queue and the command list) and Direct3D 12
(reshade_d3d12.cpp, rq/d3d12: the frames' command list):

| Event | When |
|---|---|
| `init_device`, `destroy_device` | the device opened (after the add-ons load), the game's end |
| `init_command_queue`, `destroy_command_queue` | the one queue the game draws and presents on |
| `init_command_list`, `destroy_command_list` | the frames' command buffers (the effects record into them) |
| `execute_command_list` | Direct3D 11: the immediate context, at each present (as ReShade's DXGI hook sends it) |
| `init_swapchain`, `destroy_swapchain` | the window's swapchain made and made again (a resize; Direct3D's `ResizeBuffers`) |
| `init_resource`, `destroy_resource` | render targets, the back buffer's colour and depth, Render Scale's scene images (not the textures) |
| `init_resource_view`, `destroy_resource_view` | their views |
| `bind_render_targets_and_depth_stencil` | each rendering the renderer begins |
| `clear_render_target_view`, `clear_depth_stencil_view` | the game's clears (RwCameraClear) |
| `draw`, `draw_indexed` | every draw (returning `true` leaves it out) |
| `present` | each present, before the overlay |
| `init_effect_runtime`, `destroy_effect_runtime`, `reshade_begin_effects`, `reshade_finish_effects`, `reshade_present`, `reshade_overlay`, `reshade_reloaded_effects`, `reshade_set_uniform_value`, `reshade_set_technique_state`, `reshade_screenshot` and the other `reshade_*` events | ReShade's runtime's own, as ever |

Not sent yet: the `create_*` events (changing an object's description before it's made), `init_sampler`,
`init_pipeline`, `init_pipeline_layout`, `bind_pipeline` and the other state bindings (viewports, scissors,
descriptors, vertex and index buffers, push constants), `barrier`, the copy, resolve and update events,
`begin_render_pass`/`end_render_pass`, `execute_command_list`, `finish_present`, `set_fullscreen_state`, and the
query and fence events. An add-on that needs one of them doesn't see it (the render queue's backends can add them at
the same places later). ReShade's built-in Effect Runtime Sync add-on is there; Generic Depth isn't (the game binds
its depth itself).

## How it's built

- `thirdparty/reshade-6.9.1`: upstream's files byte for byte (the runtime, overlay, add-on manager, effect compiler,
  Vulkan and OpenGL backends, and the dependencies they need); `thirdparty/patches/reshade-6.9.1/`: our eight small
  patches, applied into `thirdparty/prepared/reshade-6.9.1/` by `tools/libsource.py`; glad's generated loader in
  `thirdparty/reshade-6.9.1-glad`. [third-party.md](third-party.md) lists them.
- `port/linux/reshade/`: the Win32 names ReShade's source calls, as our own implementations on POSIX
  (`reshade_win32_compat.h`, `.cpp`, and the stand-in `include/Windows.h`, `include/glad/wgl.h`), and the host, in place
  of ReShade's Windows files (`reshade_host.cpp`: its globals, embedded resources, log, shell calls, input members, VR
  and Direct3D stubs; `reshade_vulkan.cpp`: the runtime on the game's Vulkan device). `reshade_host.h` is what the game
  calls, naming no ReShade or Vulkan type.
- The Vulkan renderer (rq/vulkan) opens its device with what ReShade's layer would turn on (`VK_KHR_swapchain_mutable_format`,
  timeline semaphores, host query reset, private data, a few features), reports its objects, copies the depth and
  runs the effects at two points of the frame (`rqEffectsDepth`, `rqEffects`, queued by Main.cpp's Idle through
  `PortRenderEffects`), and draws the overlay at the present (RQVKEffects.cpp, RQVKDevice.cpp). Its images keep GL's
  row order (the first row the bottom one), so the colour is turned over into the effects' image and back, and the
  depth is copied as it is (a copy turned over row by row cost about 2.5 ms a frame on RADV).
- CMake's `GTASA_PORT_RESHADE` (`auto`: on for Linux x86-64 with Vulkan; `on`, `off`). ReShade's runtime uses SSE4.1
  and F16C, so x86 only.

### The Windows exes

- `ide/vs2025/reshade.vcxproj`, a static library of the solution (and `tools/windows.py`'s units, project.py's
  list): ReShade's own sources, MSVC-compatible as they are, with upstream's defines (ReShade.vcxproj and its props:
  `RESHADE_ADDON=2`, `RESHADE_API_LIBRARY_EXPORT`, Windows.props' `WIN32_LEAN_AND_MEAN` and the rest), C++17,
  `/utf-8`: the runtime, overlay, add-on manager, effect compiler with its DXBC code generator (D3DCompile,
  `D3DCompiler_47.dll` delay-loaded, as upstream), the Direct3D 11, Direct3D 12 and Vulkan backends' `impl_` files
  and `platform_utils_windows.cpp`. Not `dll_main.cpp`, the hook manager, `windows/` (the input hooks) or any
  per-API hook: the host's files (port/linux/reshade's `reshade_host.cpp`, `reshade_d3d11.cpp`, `reshade_d3d12.cpp`,
  `reshade_vulkan.cpp`) are compiled for Windows too, in their place. Direct3D 9, 10 and ReShade's OpenGL backend
  are left out (`RESHADE_EMBED_NO_D3D9`, `_D3D10`, `_OPENGL`: the patches' guards).
- **Its names.** gtasamf (built into the game too) has its own Dear ImGui and stb_image, other versions under the
  same names. MSVC's linker has nothing like the Linux build's `objcopy --localize-hidden`, so ReShade's ImGui and
  stb names are made its own by macros: `port/windows/reshade/reshade_names.h` (`#define ImGui ReShade_ImGui`, 2,389
  of them), forced into each of ReShade's units, as the renderer sets' names are theirs (render_set_names.h).
  `tools/reshadewin.py` writes it from ReShade's headers; add-ons aren't touched (they reach ImGui through ReShade's
  function table, not by name).
- **Its resources** (upstream embeds them with its `.rc`: its shaders compiled by fxc, the licences):
  `port/windows/reshade/reshade_resources.cpp`, arrays by their `res/resource.h` id, as the Linux build's CMake
  writes its own; the shaders compiled by `tools/reshadewin.py` with tools/dxbc.py's pinned `d3dcompiler_47.dll`, so
  the build compiles no shader. Its `res/version.h` is `port/windows/reshade/version.h`. CI's `spirv` job checks all
  three are what the tool writes.
- ReShade's Direct3D 12 backend needs a newer `d3d12.h` than the Windows SDK's: Microsoft's DirectX-Headers, at the
  commit upstream pins (its `deps/d3d12` submodule), in `thirdparty/reshade-6.9.1/deps/d3d12`.
- The Direct3D backends (rq/d3d11, rq/d3d12) report their device, queue, swap chain, command list, back buffer and
  render targets, copy the depth and run the effects at the same two points as Vulkan (`RQD3D11Effects.cpp`,
  `RQD3D12Effects.cpp`), the colour turned over by a draw with the backends' copy shaders (Direct3D's copies can't
  flip), and call the overlay before `IDXGISwapChain::Present` (Direct3D 12: on ReShade's own command list, after
  the frame's on the queue). The glad loader has Vulkan's Win32 extensions (`VK_KHR_win32_surface`,
  `VK_KHR_external_memory_win32`...) for ReShade's Vulkan backend on Windows.

## Other renderers

Designed so that each backend adds the same: its device handed to ReShade's backend for that API (`opengl_impl_*` is
vendored and built already on Linux), the same two points in the frame (`rqEffectsDepth`, `rqEffects`: no-ops in GL
ES 2 and Metal's backends now), the present's overlay, and the events from its command recording. ReShade has no
Metal backend: macOS would go through MoltenVK. macOS is built without it for now.

**Direct3D 9** (PC's own driver, src/RenderWare/driver/d3d9) isn't wired yet (milestone 3): ReShade's `d3d9_impl_*`
would take the device, but the driver keeps its depth in the device's own D24S8 surface, which Direct3D 9 can't
sample or copy: it'd have to be made an `INTZ` texture's surface (where the driver makes, loses and resets its
device), the effects would need the driver's point before the HUD (RenderWare's camera, not the render queue's),
the runtime would have to be reset around every device reset and lost device, its draws are spread over
RenderWare's pipelines (no one place for the add-on events), and a multisampled back buffer takes no effects
(ReShade's own limit). **OpenGL** (RWMBR's GL ES 2 backend) is a later milestone.

## Known limits

- Effects are compiled twice: for the scene's image and for the window's swapchain (ReShade's permutation 0, which
  the runtime always makes), so their first load takes longer and their textures are made twice.
- A multisampled (Antialiasing) depth gives the effects its first sample on Vulkan, and no depth on Direct3D 11 and
  12.
- The overlay doesn't take a pad.
- `ReShade.ini`'s default paths are written in full: a game folder moved keeps the old ones until they're changed.
