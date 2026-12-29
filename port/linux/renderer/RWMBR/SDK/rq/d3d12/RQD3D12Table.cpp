// PC: the Direct3D 12 backend's shader bytecode (#6019): each stage's SM 5.0
// bytecode by its SPIR-V's key (rq/vulkan/RQVKGLSL.h's SPIRVKey), from the
// Direct3D backends' shared table, which #6018's tools/dxbc.py compiles from
// SPIRV-Cross's HLSL of the SPIR-V table's modules.
//
// Until that table lands this finds none: every shader's draws are skipped.
#include "RQD3D12.h"

namespace d12 {

bool ShaderBytecode(uint64_t, const void *&code, size_t &size) {
  code = nullptr;
  size = 0;
  return false;
}

} // namespace d12
