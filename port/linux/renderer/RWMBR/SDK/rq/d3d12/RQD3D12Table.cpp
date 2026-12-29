// PC: the Direct3D 12 backend's shader bytecode (#6019): each stage's SM 5.0
// bytecode by its SPIR-V's key (rq/vulkan/RQVKGLSL.h's SPIRVKey), from the
// Direct3D backends' shared table (#6018: rq/dx/RQDXBC.h, tools/dxbc.py's
// FXC compile of SPIRV-Cross's HLSL of the SPIR-V table's modules)
#include "../dx/RQDXBC.h"
#include "RQD3D12.h"

namespace d12 {

bool ShaderBytecode(uint64_t key, const void *&code, size_t &size) {
  code = dx::FindDXBC(key, &size);
  return code != nullptr;
}

} // namespace d12
