# README: the Windows build section matches the build

**Done.** README.md's Windows paragraphs said Vulkan's shaders need the Vulkan SDK's glslc or a `GTASA_VULKAN_SPIRV_TABLE`
file, and that `ide/vs2025/gtasa.sln` builds D3D9 only. Neither is true any more: both builds take Vulkan's SPIR-V from
the committed `port/windows/renderer/vk_spirv_table.cpp` (`tools/vkspirv.py`'s, checked by CI's `spirv` job), nothing
reads `GTASA_VULKAN_SPIRV_TABLE`, and the solution has the three renderers, as the release does (ide/README.md). The
solution also fetches `build/windows-libs/` itself the first time. Found while writing docs/quickstart.md (#5758).

**Left.** The solution's Win32 exe isn't linked large-address-aware (tools/windows.py's is): noted for later.
