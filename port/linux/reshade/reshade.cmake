# ReShade built into the engine (#6241, docs/reshade.md): ReShade 6.9.1's runtime, overlay, add-on manager, effect
# compiler and its Vulkan and OpenGL backends, compiled from thirdparty/reshade-6.9.1 (upstream's files; the ones our
# patches change from thirdparty/prepared/reshade-6.9.1, tools/libsource.py's) and the generated glad
# (thirdparty/reshade-6.9.1-glad), with the port's Win32 names (reshade_win32_compat.h, forced into every unit) and
# its host files (reshade_host.cpp: what ReShade's Windows files did; reshade_vulkan.cpp: the runtime on the game's
# Vulkan device). No hook and no MinHook: nothing of ReShade's dll_main.cpp, hook*.cpp, windows/ or per-API hook files.
#
# Linux x86-64 for now (GTASA_PORT_RESHADE: auto is on there with the Vulkan renderer): the runtime uses SSE4.1 and
# F16C intrinsics (x86 only), and its only backend the ports have a device for yet is Vulkan. Off, nothing of it is
# built and reshade_host.h's calls are compiled out (GTASA_PORT_RESHADE undefined).
#
# Expects ROOT, GTASA_ARCH_OPTIONS, GTASA_ARCH_COMPILE_OPTIONS, GTASA_WARNINGS and VULKAN_FOUND from the port's
# CMakeLists.txt. Sets GTASA_RESHADE (ON or OFF) and, when ON, the gtasa_reshade library and GTASA_RESHADE_LINK_OPTIONS.
set(GTASA_PORT_RESHADE "auto" CACHE STRING "ReShade built into the engine (Vulkan): on, off, or auto (on for Linux x86-64 with Vulkan)")
set_property(CACHE GTASA_PORT_RESHADE PROPERTY STRINGS auto on off)
set(GTASA_RESHADE OFF)
set(GTASA_RESHADE_SUPPORTED OFF)
if(NOT APPLE AND VULKAN_FOUND AND GTASA_PORT_ARCH MATCHES "^(x86_64|i386)$")
  set(GTASA_RESHADE_SUPPORTED ON)
endif()
if(GTASA_PORT_RESHADE STREQUAL "on")
  if(NOT GTASA_RESHADE_SUPPORTED)
    message(FATAL_ERROR "GTASA_PORT_RESHADE is on, but ReShade needs Linux x86 (x86-64 or i386) with the Vulkan renderer")
  endif()
  set(GTASA_RESHADE ON)
elseif(GTASA_PORT_RESHADE STREQUAL "auto" AND GTASA_RESHADE_SUPPORTED AND GTASA_PORT_ARCH STREQUAL "x86_64")
  set(GTASA_RESHADE ON)
endif()
if(NOT GTASA_RESHADE)
  message(STATUS "Linux port: ReShade (embedded) not built")
  return()
endif()
message(STATUS "Linux port: ReShade (embedded) 6.9.1, Vulkan")

set(RESHADE_DIR ${ROOT}/thirdparty/reshade-6.9.1)
set(RESHADE_PREPARED ${ROOT}/thirdparty/prepared/reshade-6.9.1)
set(RESHADE_GLAD ${ROOT}/thirdparty/reshade-6.9.1-glad)
set(RESHADE_HOST ${CMAKE_CURRENT_LIST_DIR})
set(RESHADE_GENERATED ${CMAKE_CURRENT_BINARY_DIR}/reshade)
file(MAKE_DIRECTORY ${RESHADE_GENERATED})

# a file as it's compiled: its prepared copy where a patch changed it, else upstream's
function(reshade_files out)
  set(files)
  foreach(relative ${ARGN})
    if(EXISTS ${RESHADE_PREPARED}/${relative})
      list(APPEND files ${RESHADE_PREPARED}/${relative})
    else()
      list(APPEND files ${RESHADE_DIR}/${relative})
    endif()
  endforeach()
  set(${out} ${files} PARENT_SCOPE)
endfunction()

# res/version.h, which upstream's tools/update_version.ps1 writes: this copy's version, and not ReShade's official
# build's (BSD-3-Clause's clause 3: "UNOFFICIAL", as upstream's own builds without its signing key say)
file(WRITE ${RESHADE_GENERATED}/version.h.new
  "// written by port/linux/reshade/reshade.cmake: ReShade's res/version.h (upstream's is tools/update_version.ps1's)\n"
  "#pragma once\n\n#define VERSION_FULL 6.9.1.0\n#define VERSION_MAJOR 6\n#define VERSION_MINOR 9\n"
  "#define VERSION_REVISION 1\n#define VERSION_BUILD 0\n\n#define VERSION_STRING_FILE \"6.9.1.0\"\n"
  "#define VERSION_STRING_PRODUCT \"6.9.1 UNOFFICIAL\"\n")
configure_file(${RESHADE_GENERATED}/version.h.new ${RESHADE_GENERATED}/version.h COPYONLY)

# the embedded resources (res/resource.rc's RCDATA that this build uses): arrays of their bytes, by their
# res/resource.h id, for reshade_host.cpp's load_data_resource. Each ends in a NUL the size leaves out
set(RESHADE_RESOURCES
  "105|res/shaders/imgui_ps_430.glsl" "106|res/shaders/imgui_ps_450.spv" "109|res/shaders/imgui_vs_430.glsl"
  "110|res/shaders/imgui_vs_450.spv" "112|res/shaders/mipmap_cs_430.glsl" "600|res/main_icon_small.png"
  "701|deps/glad/LICENSE" "702|deps/imgui/LICENSE.txt" "706|LICENSE.md" "707|deps/spirv/LICENSE"
  "708|deps/stb/LICENSE" "709|deps/utfcpp/LICENSE" "710|deps/vma/LICENSE.txt" "711|deps/jxl_simple_lossless/LICENSE")
set(resources_text "// written by port/linux/reshade/reshade.cmake from thirdparty/reshade-6.9.1: the embedded resources\n#include <stddef.h>\n\n")
set(resources_table "")
foreach(entry ${RESHADE_RESOURCES})
  string(REPLACE "|" ";" fields "${entry}")
  list(GET fields 0 id)
  list(GET fields 1 relative)
  file(READ ${RESHADE_DIR}/${relative} hex HEX)
  string(LENGTH "${hex}" hex_length)
  math(EXPR size "${hex_length} / 2")
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
  string(APPEND resources_text "// ${relative}\nstatic const unsigned char resource${id}[] = {${bytes}0x00};\n")
  string(APPEND resources_table "  {${id}, resource${id}, ${size}},\n")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${RESHADE_DIR}/${relative})
endforeach()
string(APPEND resources_text "\nstatic const struct {\n  unsigned short id;\n  const unsigned char *data;\n  size_t size;\n} resources[] = {\n${resources_table}};\n\n"
  "const unsigned char *ReShadeResourceData(unsigned short id, size_t *size) {\n"
  "  for (size_t i = 0; i < sizeof(resources) / sizeof(resources[0]); i++)\n"
  "    if (resources[i].id == id) {\n      *size = resources[i].size;\n      return resources[i].data;\n    }\n"
  "  return NULL;\n}\n")
file(WRITE ${RESHADE_GENERATED}/reshade_resources.cpp.new "${resources_text}")
configure_file(${RESHADE_GENERATED}/reshade_resources.cpp.new ${RESHADE_GENERATED}/reshade_resources.cpp COPYONLY)

# ReShade's units: the runtime, the overlay, the add-on manager, the effect compiler (its GLSL, HLSL and SPIR-V code
# generators; not DXBC or DXIL, Windows' own) and the Vulkan and OpenGL backends (their impl_ files, not the hooks)
reshade_files(RESHADE_SOURCES
  source/addon.cpp source/addon_manager.cpp source/ini_file.cpp source/runtime.cpp source/runtime_api.cpp
  source/runtime_gui.cpp source/runtime_manager.cpp source/state_block.cpp
  source/imgui_code_editor.cpp source/imgui_widgets.cpp source/imgui_function_table.cpp
  source/imgui_function_table_18600.cpp source/imgui_function_table_18971.cpp source/imgui_function_table_19000.cpp
  source/imgui_function_table_19040.cpp source/imgui_function_table_19180.cpp source/imgui_function_table_19191.cpp
  source/imgui_function_table_19222.cpp source/imgui_function_table_19250.cpp source/imgui_function_table_19310.cpp
  source/effect_codegen_glsl.cpp source/effect_codegen_hlsl.cpp source/effect_codegen_spirv.cpp
  source/effect_expression.cpp source/effect_lexer.cpp source/effect_parser_exp.cpp source/effect_parser_stmt.cpp
  source/effect_preprocessor.cpp source/effect_symbol_table.cpp
  source/vulkan/vulkan_impl_command_list.cpp source/vulkan/vulkan_impl_command_list_immediate.cpp
  source/vulkan/vulkan_impl_command_queue.cpp source/vulkan/vulkan_impl_device.cpp
  source/vulkan/vulkan_impl_swapchain.cpp source/vulkan/vulkan_impl_type_convert.cpp
  source/opengl/opengl_impl_command_list.cpp source/opengl/opengl_impl_command_queue.cpp
  source/opengl/opengl_impl_device.cpp source/opengl/opengl_impl_state_block.cpp
  source/opengl/opengl_impl_swapchain.cpp source/opengl/opengl_impl_type_convert.cpp)
reshade_files(RESHADE_DEPS_SOURCES
  deps/imgui/imgui.cpp deps/imgui/imgui_draw.cpp deps/imgui/imgui_tables.cpp deps/imgui/imgui_widgets.cpp
  deps/imgui_config.cpp deps/stb_impl.c deps/fpng/src/fpng.cpp deps/jxl_simple_lossless/simple_lossless.cc
  # the built-in Effect Runtime Sync add-on (upstream's RESHADE_SOURCE_ADDON has it and Generic Depth, which isn't built)
  examples/15-effect_runtime_sync/runtime_sync_addon.cpp)
set(RESHADE_HOST_SOURCES ${RESHADE_HOST}/reshade_win32_compat.cpp ${RESHADE_HOST}/reshade_host.cpp
    ${RESHADE_HOST}/reshade_vulkan.cpp)
add_library(gtasa_reshade OBJECT ${RESHADE_SOURCES} ${RESHADE_DEPS_SOURCES} ${RESHADE_HOST_SOURCES}
            ${RESHADE_GLAD}/src/gl.c ${RESHADE_GLAD}/src/vulkan.c ${RESHADE_GENERATED}/reshade_resources.cpp)
# ReShade's own options (upstream's CMakeLists.txt and deps/CMakeLists.txt, for a Linux build with its add-on API in
# full, RESHADE_ADDON=2), not the game's forced header and flags. Its exceptions stay on, as upstream builds it; RTTI
# is off, as upstream's release build has it
target_compile_options(gtasa_reshade PRIVATE ${GTASA_ARCH_OPTIONS} ${GTASA_ARCH_COMPILE_OPTIONS}
  $<$<COMPILE_LANGUAGE:CXX>:-std=gnu++17 -fno-rtti> $<$<COMPILE_LANGUAGE:C>:-std=gnu11>
  # MSVC takes narrowing in braces (effect_parser_exp.cpp's constant folding), as the game's units' -Wno-narrowing
  $<$<COMPILE_LANGUAGE:CXX>:-Wno-narrowing>
  # ReShade's own: hidden, but for its API (the add-ons', default-visibility in its headers) and reshade_host.h's
  -fvisibility=hidden $<$<COMPILE_LANGUAGE:CXX>:-fvisibility-inlines-hidden>
  "$<$<COMPILE_LANGUAGE:CXX>:-include${RESHADE_HOST}/reshade_win32_compat.h>")
if(GTASA_PORT_SANITIZE)
  target_compile_options(gtasa_reshade PRIVATE ${GTASA_SANITIZE_OPTIONS} -fno-omit-frame-pointer)
endif()
if(GTASA_PORT_TSAN)
  target_compile_options(gtasa_reshade PRIVATE -fsanitize=thread -fno-omit-frame-pointer)
endif()
target_compile_definitions(gtasa_reshade PRIVATE
  RESHADE_API_LIBRARY_EXPORT RESHADE_GUI RESHADE_ADDON=2 RESHADE_EMBED_NO_GENERIC_DEPTH _UNICODE
  _SILENCE_ALL_CXX17_DEPRECATION_WARNINGS NDEBUG "HWND=void*"
  ImTextureID=ImU64 "IMGUI_USER_CONFIG=\"../imgui_config.hpp\"" IMGUI_DEFINE_MATH_OPERATORS
  IMGUI_DISABLE_OBSOLETE_FUNCTIONS IMGUI_DISABLE_FILE_FUNCTIONS IMGUI_DISABLE_WIN32_DEFAULT_IME_FUNCTIONS
  IMGUI_DISABLE_DEMO_WINDOWS IMGUI_DISABLE_DEBUG_TOOLS
  STBI_NO_STDIO STBI_WRITE_NO_STDIO FPNG_NO_STDIO UTF_CPP_CPLUSPLUS=201703L
  VMA_STATIC_VULKAN_FUNCTIONS=0 VMA_DYNAMIC_VULKAN_FUNCTIONS=0 VMA_STATS_STRING_ENABLED=0)
# the stand-in <Windows.h> and <glad/wgl.h> first, then the patched copies ahead of upstream's files
target_include_directories(gtasa_reshade SYSTEM PRIVATE
  ${RESHADE_HOST}/include ${RESHADE_PREPARED}/source ${RESHADE_DIR}/source ${RESHADE_DIR}/source/vulkan
  ${RESHADE_DIR}/source/opengl ${RESHADE_PREPARED}/include ${RESHADE_GENERATED} ${RESHADE_DIR}/res ${RESHADE_GLAD}/include ${RESHADE_DIR}/deps/imgui
  ${RESHADE_DIR}/deps ${RESHADE_DIR}/deps/stb ${RESHADE_DIR}/deps/stb_image ${RESHADE_DIR}/deps/stb_image_resize
  ${RESHADE_DIR}/deps/utfcpp/source ${RESHADE_DIR}/deps/spirv/include/spirv/unified1 ${RESHADE_DIR}/deps/vma/include
  ${RESHADE_DIR}/deps/fpng/src ${RESHADE_DIR}/deps/jxl_simple_lossless)
# third-party code keeps its own warnings quiet (the game's other libraries have -w); the host files are ours and
# take the port's (GTASA_WARNINGS)
set_source_files_properties(${RESHADE_SOURCES} ${RESHADE_DEPS_SOURCES} ${RESHADE_GLAD}/src/gl.c
  ${RESHADE_GLAD}/src/vulkan.c ${RESHADE_GENERATED}/reshade_resources.cpp PROPERTIES COMPILE_OPTIONS "-w")
set_source_files_properties(${RESHADE_HOST_SOURCES} PROPERTIES COMPILE_OPTIONS "${GTASA_WARNINGS}")
reshade_files(RESHADE_DEVICE_SOURCE source/vulkan/vulkan_impl_device.cpp)
set_property(SOURCE ${RESHADE_DEVICE_SOURCE} APPEND PROPERTY COMPILE_DEFINITIONS VMA_IMPLEMENTATION)
reshade_files(RESHADE_RUNTIME_SOURCE source/runtime.cpp)
reshade_files(RESHADE_FPNG_SOURCE deps/fpng/src/fpng.cpp)
reshade_files(RESHADE_JXL_SOURCE deps/jxl_simple_lossless/simple_lossless.cc)
set_property(SOURCE ${RESHADE_RUNTIME_SOURCE} APPEND PROPERTY COMPILE_OPTIONS -msse4.1 -mf16c)
set_property(SOURCE ${RESHADE_FPNG_SOURCE} APPEND PROPERTY COMPILE_OPTIONS -mpclmul -msse2 -msse4)
set_property(SOURCE ${RESHADE_JXL_SOURCE} APPEND PROPERTY COMPILE_DEFINITIONS main=simple_lossless)
reshade_files(RESHADE_SYNC_SOURCE examples/15-effect_runtime_sync/runtime_sync_addon.cpp)
set_property(SOURCE ${RESHADE_SYNC_SOURCE} APPEND PROPERTY COMPILE_DEFINITIONS BUILTIN_ADDON)
set_property(SOURCE ${RESHADE_SYNC_SOURCE} APPEND PROPERTY COMPILE_OPTIONS -include reshade.hpp)
# the host's units read the game's settings and the port's log and platform layer
target_include_directories(gtasa_reshade PRIVATE ${ROOT}/src/Game/Core)


# One object of it all, its hidden symbols made local (objcopy --localize-hidden): ReShade's Dear ImGui (and the rest
# of its libraries) stays its own, beside gtasamf's ImGui, another version under the same names. Its COMDAT groups
# go too (--remove-section=.group): the templates and inlines it has with the game (std::vector<std::string>...) are
# then its own copies, kept, where the link would otherwise keep the game's and drop the ones its local names point to
set(GTASA_RESHADE_OBJECT ${RESHADE_GENERATED}/gtasa_reshade.o)
find_program(GTASA_OBJCOPY NAMES objcopy llvm-objcopy REQUIRED)
add_custom_command(OUTPUT ${GTASA_RESHADE_OBJECT}
  COMMAND ${CMAKE_CXX_COMPILER} ${GTASA_ARCH_OPTIONS} -r -nostdlib -o ${GTASA_RESHADE_OBJECT}
          $<TARGET_OBJECTS:gtasa_reshade>
  COMMAND ${GTASA_OBJCOPY} --localize-hidden --remove-section=.group ${GTASA_RESHADE_OBJECT}
  DEPENDS $<TARGET_OBJECTS:gtasa_reshade> gtasa_reshade COMMAND_EXPAND_LISTS VERBATIM
  COMMENT "ReShade (embedded): one object, its own symbols local")
add_custom_target(gtasa_reshade_object DEPENDS ${GTASA_RESHADE_OBJECT})

# ReShade's API as add-ons find it (reshade.hpp's get_reshade_module_handle: the module that exports
# ReShadeRegisterAddon), and the compat header's K32EnumProcessModules they call: exported by the game
set(GTASA_RESHADE_LINK_OPTIONS "LINKER:--dynamic-list=${RESHADE_HOST}/reshade.exports")

# ReShade's example add-on 01-fps_limit, unchanged, built as a Linux add-on (docs/reshade.md#building-an-add-on): an
# ELF shared object named *.addon, against ReShade's include/ and ImGui's headers with the compat header in place of
# <Windows.h> (its DllMain becomes a constructor). The test below loads it; it isn't shipped
add_library(reshade_fps_limit MODULE EXCLUDE_FROM_ALL ${RESHADE_DIR}/examples/01-fps_limit/fps_limit_addon.cpp)
set_target_properties(reshade_fps_limit PROPERTIES PREFIX "" OUTPUT_NAME fps_limit SUFFIX ".addon"
                      CXX_VISIBILITY_PRESET hidden)
target_compile_options(reshade_fps_limit PRIVATE ${GTASA_ARCH_OPTIONS} -std=gnu++17 -w
                       "-include${RESHADE_HOST}/reshade_win32_compat.h")
target_compile_definitions(reshade_fps_limit PRIVATE ImTextureID=ImU64 "IMGUI_USER_CONFIG=\"../imgui_config.hpp\""
                           IMGUI_DEFINE_MATH_OPERATORS IMGUI_DISABLE_OBSOLETE_FUNCTIONS)
target_include_directories(reshade_fps_limit SYSTEM PRIVATE ${RESHADE_HOST}/include ${RESHADE_PREPARED}/include
                           ${RESHADE_DIR}/deps/imgui)
target_link_options(reshade_fps_limit PRIVATE ${GTASA_ARCH_OPTIONS})

# the add-on manager's test (port/linux/tests/reshade_addons.cpp): ReShade's own addon_manager.cpp loads the example
# add-on from a scratch game folder's addons/, reads its exports, and unloads it
# (ReShade's objects as they are, not the one object: the test reads the add-on manager's own, hidden, state)
add_executable(reshade_addons_test ${ROOT}/port/linux/tests/reshade_addons.cpp $<TARGET_OBJECTS:gtasa_reshade>)
add_dependencies(reshade_addons_test reshade_fps_limit)
get_target_property(RESHADE_INCLUDES gtasa_reshade INCLUDE_DIRECTORIES)
get_target_property(RESHADE_DEFINITIONS gtasa_reshade COMPILE_DEFINITIONS)
target_include_directories(reshade_addons_test SYSTEM PRIVATE ${RESHADE_INCLUDES})
target_compile_definitions(reshade_addons_test PRIVATE ${RESHADE_DEFINITIONS}
                           "RESHADE_TEST_ADDON=\"$<TARGET_FILE:reshade_fps_limit>\"")
target_compile_options(reshade_addons_test PRIVATE ${GTASA_ARCH_OPTIONS} -std=gnu++17 ${GTASA_WARNINGS}
                       "-include${RESHADE_HOST}/reshade_win32_compat.h")
target_link_options(reshade_addons_test PRIVATE ${GTASA_ARCH_OPTIONS} ${GTASA_RESHADE_LINK_OPTIONS})
target_link_libraries(reshade_addons_test PRIVATE gtasa_portlog ${CMAKE_DL_LIBS} pthread)
add_test(NAME reshade_addons COMMAND reshade_addons_test)
