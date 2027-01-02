# ReShade 6.9.1 (vendored)

ReShade (embedded, #6241, [docs/reshade.md](../../docs/reshade.md)): ReShade's own runtime built into the engine, on the
game's device, with its add-ons and no hooks. Compiled by `port/linux/reshade/reshade.cmake` (Linux x86-64, the
Vulkan renderer) with the port's Win32 names (`port/linux/reshade/reshade_win32_compat.h`) and host files, and by
`ide/vs2025/reshade.vcxproj` into the Windows exes (x86 and x64: the Direct3D 11, Direct3D 12 and Vulkan renderers)
with Windows' own names and the same host files.

- **Upstream:** <https://github.com/crosire/reshade>, commit `5d48777a8a48c2b331177a3f2578a0b01778bdf5` (v6.9.1,
  23 December 2026), GitHub's archive of it,
  <https://github.com/crosire/reshade/archive/5d48777a8a48c2b331177a3f2578a0b01778bdf5.tar.gz>, sha256
  `dc6f87f1c640f40a984c8839904299e14d9910cdfb3ed7a0a7db68c40f08feb8`. Its submodules (the archive hasn't them), each
  from GitHub's archive of the commit upstream records, into its folder of `deps/`:

  | Folder | Upstream, commit | Archive sha256 | Licence |
  |---|---|---|---|
  | `deps/imgui` | ocornut/imgui `144727fad6ded3055d388dadc4072c9c25ee1891` | `030bb83d923df2e51ab9ec0b899675ec677b7644caf93851f13994a0723b3ce5` | MIT (`LICENSE.txt`) |
  | `deps/stb` | nothings/stb `6b5799bae8a1fe3792691ef4b72ae26434c3e799` | `87e9ecd2d2e0cb8fa35bf5a93ea6ca3999595ea4f0a4738ed1aac0a34cbd4da9` | MIT or public domain (`LICENSE`) |
  | `deps/stb_image_resize` | nothings/stb_image_resize `a4f303e34a92d1410d510cbe85a1781ce4b8c9fd` | `4dbb10deec4551c1fba0e3f88eed4b215de746e0c66b600324da08090f365d2a` | MIT or public domain (`LICENSE`) |
  | `deps/utfcpp` | nemtrif/utfcpp `3218d78a228e45b362d5b499d8dc9f60e6ce2e59` | `3652c79b4ca3194f7bfbb76b21b8fe507d83220f0a5cae76ffa8f7d634f54f58` | Boost Software License 1.0 (`LICENSE`) |
  | `deps/spirv` | KhronosGroup/SPIRV-Headers `7845730cab6ebbdeb621e7349b7dc1a59c3377be` | `18d0841f8b510c6ee7e361e725bddef5913dbacb507cbd6951fbc29f15474288` | MIT-style Khronos licence (`LICENSE`) |
  | `deps/vma` | GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator `0f1a757da579831283413295cc7f3b47eb521c77` | `5e72cb8b7f788cb5c9ae8195936fcbb3f4e9a0b14cdf9abb05e472891e9098cf` | MIT (`LICENSE.txt`) |
  | `deps/fpng` | richgel999/fpng `925796543b9d26b8edfcdcecd94c1dac280f29fc` | `471cefb6240b4fa84317d9b8820aac302ae00ed833a5386861b912144e63165b` | public domain / Unlicense (`README.md`: no licence file) |
  | `deps/jxl_simple_lossless` | kampidh/simple-lossless-encoder `8dc970fc771e35239db55dfbce8f46f83f8e9b73` (branch headers-and-color-profile) | `40897f3eed63b2419d4e2afb936c7abdba2df6e96ad3388f27b3260d1b6fb2f0` | BSD-3-Clause, libjxl's (`LICENSE`, `PATENTS`) |
  | `deps/d3d12` | microsoft/DirectX-Headers `4f308ef5a88aa602c512e5a1bf47801db851d79c` (the Agility SDK's headers: `d3d12.h` and the four it includes) | `bd2eb7c9d0c4f5bf88dd9dc2bd317ad3e5ea663e95274cd6b3d05aaa190a491d` | MIT (`LICENSE`) |
  | `deps/glad` | crosire/glad `598a6360b32c3b9283bb9fc79b84ee4d737cac9e` (branch glad2) | `5abcb073f31bff5772cef9f386f5c7b10bf709738e9655e9adc988da84fc4fd3` | MIT (`LICENSE`: the generator's; its output is `thirdparty/reshade-6.9.1-glad`) |

- **Taken:** ReShade's `LICENSE.md`, `README.md`, `include/` (the add-on API), the `source/` files of the runtime, the
  overlay, the add-on manager, the effect compiler (not its DXIL code generator), the state blocks and the Direct3D 11,
  Direct3D 12, Vulkan and OpenGL backends' `*_impl_*` files; for the Windows exes also Direct3D 11's
  `d3d11_extensions.*` (NVAPI looked up), Direct3D 12's `descriptor_heap.hpp` and `d3d12_resource_call_vtable.inl`,
  the hook manager's two headers (`hook.hpp`, `hook_manager.hpp`: the Direct3D 12 backend asks whether DXGI is
  hooked, and the host says no), `com_ptr.hpp`, `com_utils.hpp`, `platform_utils_windows.cpp` and the DXBC code
  generator (`effect_codegen_dxbc.cpp`, D3DCompile); `res/resource.h`, the Fork Awesome icon font's header and data
  (`res/fonts/forkawesome.h`, `.inl`; SIL OFL 1.1), the overlay's SPIR-V and GLSL shaders and the GL mipmap shader
  (`res/shaders/*.spv`, `*.glsl`), the HLSL shaders of the Direct3D backends (`copy_ps`, `fullscreen_vs`,
  `imgui_ps_4_0`, `imgui_vs_4_0`, `imgui_hdr`, `mipmap_cs_5_0`: `tools/reshadewin.py` compiles them),
  `res/main_icon_small.png`; `deps/imgui_config.*`, `deps/stb_impl.c`, `deps/stb_image/` (ReShade's own); example
  `01-fps_limit` (the add-on the tests build) and `15-effect_runtime_sync` (built in, as upstream builds it); and of
  each submodule the files the build compiles and includes, and its licence.
- **Left out:** MinHook and every hook (`dll_main.cpp`, `hook*.cpp`, `windows/`, the per-API `*.cpp` and
  `*_hooks_*.cpp`, and the Direct3D 11 and 12 wrappers of the hooked objects), the Direct3D 9 and 10 backends, DXGI,
  D2D, DDraw, OpenVR and OpenXR code, `dll_log.cpp`, `dll_resources.cpp`, `runtime_gui_vr.cpp` (the host supplies
  them: `port/linux/reshade/reshade_host.cpp`; off Windows `platform_utils_windows.cpp` too), the `.rc` files and
  translations, the Direct3D 9 shaders, the tools, the build systems, the setup, the other examples, and the
  submodules' tests, docs and backends. `res/version.h`, which upstream's PowerShell writes, is written by
  `reshade.cmake` (and by `tools/reshadewin.py` for the Windows exes, `port/windows/reshade/version.h`).
- **Our changes** are patches, `thirdparty/patches/reshade-6.9.1/*.patch` (eight, a hundred-odd lines: each says what and
  why), applied by `tools/libsource.py` into `thirdparty/prepared/reshade-6.9.1/` (only the files they change, and
  `include/` whole); the build puts that folder ahead of this one.
- **Licence:** BSD-3-Clause (`LICENSE.md`; the API headers BSD-3-Clause OR MIT), © Patrick Mours (crosire). Clause
  3: ReShade's name is used only to say what this is compatible with, as "ReShade (embedded)"; not as an endorsement.
  The releases ship the licences in `licences/` (docs/third-party.md).

`tools/vendor-thirdparty.py <archives>` checks this folder and each `deps/` folder against their archives.
