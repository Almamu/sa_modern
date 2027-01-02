# glad's loader for ReShade 6.9.1 (generated)

ReShade's OpenGL and Vulkan backends call through a glad table (`GladGLContext`, `GladVulkanContext`). Upstream's
CMake generates it at build time with `pip` and Jinja2; this is that output, generated once and committed, so the
build runs no Python and downloads nothing.

- **Generator:** crosire/glad `598a6360b32c3b9283bb9fc79b84ee4d737cac9e` (ReShade's `deps/glad`, branch glad2), with
  Jinja2 3.1.6 and MarkupSafe 3.0.4, `PYTHONHASHSEED=0`:

  ```sh
  python -m glad --reproducible --quiet --out-path <this folder> --api gl:compatibility=4.6,vulkan=1.4 \
    --extensions "$(paste -sd, extensions.txt)" c --mx
  ```

  `--reproducible` reads the generator's own specifications, with its `glad/files/vk.xml` and `vk_platform.h`
  replaced by Vulkan-Headers `v1.4.357`'s (`registry/vk.xml`, sha256
  `264d0d7350e37d70c82407fb430d085040fc01a9a961d43dec8c2d6ed1dfd183`; `include/vulkan/vk_platform.h`, the one in
  `thirdparty/vulkan-headers-1.4.357`), as upstream's build takes the registry's latest (ReShade names
  `VK_KHR_maintenance10` and `VK_NV_present_metering`, which glad's bundled 1.3.296 hasn't). Its `gl.xml` is glad's
  own (sha256 `5f6729a142ec29f58967381b9efd4bd41ba90749a0f8bffb52bf457d54263461`).
- **extensions.txt:** ReShade's `deps/CMakeLists.txt` `GLAD_EXTENSIONS`: its Vulkan ones as on Windows (#6241's
  milestone 2: `VK_EXT_full_screen_exclusive`, `VK_KHR_external_memory_win32`, `VK_KHR_external_semaphore_win32` and
  `VK_KHR_win32_surface` too, which glad writes under `#if defined(VK_USE_PLATFORM_WIN32_KHR)`, so the Linux build
  doesn't see them), its GL ones as outside Windows (no WGL and no GL `*_win32`: the Windows exes build no GL
  backend of ReShade).
- **Files:** `include/glad/gl.h`, `include/glad/vulkan.h`, `include/KHR/khrplatform.h`, `include/vk_platform.h`,
  `src/gl.c`, `src/vulkan.c`, unchanged.
- **Licence:** glad's output is public domain, WTFPL or CC0 (glad's README); the Khronos registries it's made from are
  Apache-2.0 (Vulkan's `vk.xml`: Apache-2.0 OR MIT), and `khrplatform.h` is MIT.
