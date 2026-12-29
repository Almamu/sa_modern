// PC: compiled into each render queue backend's set (RQBackend.h, #4685), with
// its prefix (RQBackendNames.h): the set's own functions into the table, which
// RQBackend.cpp asks for by the prefixed name (<prefix>RQBackendFill)
#include "RQBackend.h"

#ifndef RQ_BACKEND_DESCRIPTION
#define RQ_BACKEND_DESCRIPTION "?"
#endif
#ifndef RQ_BACKEND_VULKAN_WINDOW
#define RQ_BACKEND_VULKAN_WINDOW 0
#endif
#ifndef RQ_BACKEND_METAL_WINDOW
#define RQ_BACKEND_METAL_WINDOW 0
#endif
#ifndef RQ_BACKEND_NATIVE_WINDOW
#define RQ_BACKEND_NATIVE_WINDOW 0
#endif
// the API as the player reads it: Vulkan's, Metal's, else GL's (a backend
// that's none of them sets its own, "Direct3D 11")
#ifndef RQ_BACKEND_LABEL
#if RQ_BACKEND_VULKAN_WINDOW
#define RQ_BACKEND_LABEL "Vulkan"
#elif RQ_BACKEND_METAL_WINDOW
#define RQ_BACKEND_LABEL "Metal"
#else
#define RQ_BACKEND_LABEL "OpenGL"
#endif
#endif

#define RQCOMMAND(name, size) void RQ_Command_##name(char *&qData);
#include "RQCommands.inl"
#undef RQCOMMAND

extern "C" void RQBackendFill(RQBackend *table) {
  table->description = RQ_BACKEND_DESCRIPTION;
  table->vulkanWindow = RQ_BACKEND_VULKAN_WINDOW != 0;
  table->metalWindow = RQ_BACKEND_METAL_WINDOW != 0;
  table->nativeWindow = RQ_BACKEND_NATIVE_WINDOW != 0;
  table->label = RQ_BACKEND_LABEL;
#define RQCOMMAND(name, size) table->commands[name] = RQ_Command_##name;
#include "RQCommands.inl"
#undef RQCOMMAND
#define RQBACKEND_ENTRY(field, ret, function, params, args)                    \
  table->field = &function;
  RQBACKEND_ENTRIES
#undef RQBACKEND_ENTRY
}
