# 2026-12-29: the Direct3D renderers' window kind, handle, rows and labels (#6018, #6019)

**Done** (the pieces Direct3D 11, #6018, and Direct3D 12, #6019, share, made once)
- The render queue's backends can ask for a **plain window** that they present to with their own API (DXGI's swap
  chain): `RQ_BACKEND_NATIVE_WINDOW` in a set's defines, which `RQBackendTable.cpp` puts in `RQBackend::nativeWindow`.
  `RQBackendWantsNativeWindow()` reads it. The window layers get `PortWindowUseNative(bool)` and
  `PortWindowNativeHandle()` (`platform.h`): PC's window's HWND on Windows (`window_win32.cpp`), NULL on SDL and in the
  headless layer. `render_sets.cpp` (`tools/windowsrender.py`) and `render_null.cpp` pass the choice on as they do
  Vulkan's. The full-screen cover window gives a Direct3D backend the monitor's size with no hidden GL row, as for
  Vulkan, and the trace names it.
- **Labels:** each set has the API's name for the player (`RQ_BACKEND_LABEL`, defaulting to "Vulkan", "Metal" or
  "OpenGL" by the window it asks for), read by `RQSelectedBackendLabel()`. The device dialog's first list takes it
  (`render_null.cpp`), which only knew Vulkan and OpenGL.
- **The rows:** osw.cpp's renderers are Direct3D 9, Direct3D 11 (`d3d11`), Direct3D 12 (`d3d12`), OpenGL and Vulkan,
  the maintainer's order. The two Direct3D rows are listed only in a build that links them. The other three are listed
  as "(not in this build)" when missing, as before, and the list now picks its item by the option it holds
  (`RendererSelectItem`). docs/settings.md's `Renderer` row has the new values.

**Next**
- A backend joins with its set (`ide/vs2025/rq_d3d11.vcxproj`, `RQ_BACKEND_PREFIX=d3d11_`, `RQ_BACKEND_NATIVE_WINDOW=1`,
  `RQ_BACKEND_LABEL="Direct3D 11"`) and its line in `tools/windowsrender.py`'s `RENDERERS` and `BACKENDS`.
