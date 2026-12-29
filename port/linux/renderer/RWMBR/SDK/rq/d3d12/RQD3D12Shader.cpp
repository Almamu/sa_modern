// PC: the Direct3D 12 backend's shaders (#6019), after
// rq/vulkan/RQVKShader.cpp (rq/es2/RQES2Shader.cpp's commands). The main
// thread's side is Vulkan's: each constant kept, and sent with rqSelectShader
// when it has changed and the shader has it.
//
// Step 1 of #6019: no shader is built yet, so the draws are skipped. Step 2
// builds them as Vulkan does (RQVKGLSL.cpp's Vulkan GLSL, its uniforms' std140
// block, its SPIR-V key) and finds their SM 5.0 bytecode in the Direct3D
// backends' shared table (#6018's tools/dxbc.py), under the same key.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../../../platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "RQD3D12.h"

extern float d12ConstantColor[4];

namespace {

struct D12VectorBinding {
  float value[4] = {1.0f, 1.0f, 1.0f, 1.0f};
  unsigned numVals = 4;
  bool isDirty = true;
};

struct D12MatrixBinding {
  float value[16] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                     0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
  bool isDirty = true;
};

class D12Shader : public RQShader {
public:
  // the main thread's
  D12VectorBinding vBindings[SCV_MAX];
  D12MatrixBinding mBindings[SCM_MAX];
  bool anyDirty = true;
  static float colorAttribute[4];
  static bool colorAttributeDirty;
  // the render queue's: each constant's offset in the block (-2 not known
  // yet, -1 the shader hasn't it)
  int vectorOffsets[SCV_MAX];
  int matrixOffsets[SCM_MAX];
  unsigned flags = 0;

  D12Shader() {
    for (int i = 0; i < SCV_MAX; i++)
      vectorOffsets[i] = -2;
    for (int i = 0; i < SCM_MAX; i++)
      matrixOffsets[i] = -2;
  }
  bool Build(const char *, const char *) {
    for (int i = 0; i < SCV_MAX; i++)
      vectorOffsets[i] = -1;
    for (int i = 0; i < SCM_MAX; i++)
      matrixOffsets[i] = -1;
    return false;
  }
  void SetVectorConstant(RQShaderVectorConstantID id, const float *val,
                         int numVals) override;
  void SetMatrixConstant(RQShaderMatrixConstantID id,
                         const float *val) override;
  void SetBonesConstant(int boneCount, const float *val) override;
  void SetColorAttribute(const float *val) override;
  void Select() override;
  static D12Shader *activeShader;
};

D12Shader *D12Shader::activeShader;
float D12Shader::colorAttribute[4] = {1.0f, 1.0f, 1.0f, 1.0f};
bool D12Shader::colorAttributeDirty = true;

// PC (perf1): the shader of the last rqSelectShader queued (the main
// thread's), as rq/vulkan's: a select of it with nothing changed is left out
D12Shader *lastQueued;

} // namespace

// ---- the main thread's side: ES2Shader's (RQES2Shader.cpp), the constants
// sent when they've changed ----

void D12Shader::SetVectorConstant(RQShaderVectorConstantID id,
                                  const float *val, int numVals) {
  D12VectorBinding &binding = vBindings[id];
  if (binding.numVals != (unsigned)numVals ||
      memcmp(binding.value, val, numVals * sizeof(float)) != 0) {
    memcpy(binding.value, val, numVals * sizeof(float));
    binding.isDirty = true;
    anyDirty |= vectorOffsets[id] != -1;
  }
  binding.numVals = numVals;
}

void D12Shader::SetMatrixConstant(RQShaderMatrixConstantID id,
                                  const float *val) {
  D12MatrixBinding &binding = mBindings[id];
  // a state cache: the bytes compared on purpose
  // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison)
  if (memcmp(binding.value, val, sizeof(binding.value)) != 0) {
    memcpy(binding.value, val, sizeof(binding.value));
    binding.isDirty = true;
    anyDirty |= matrixOffsets[id] != -1;
  }
}

void D12Shader::SetColorAttribute(const float *val) {
  memcpy(colorAttribute, val, sizeof(colorAttribute));
  colorAttributeDirty = true;
}

void D12Shader::SetBonesConstant(int boneCount, const float *val) {
  renderQueue->PrepareFor(boneCount * 4 * sizeof(float) + 64);
  lastQueued = this;
  renderQueue->QueueCommand(rqSelectShader);
  const RQShader *send = this;
  renderQueue->QueueData(&send, sizeof(send));
  const unsigned int bones = RQCT_Bones;
  renderQueue->QueueData(&bones, sizeof(bones));
  renderQueue->QueueData(&boneCount, sizeof(boneCount));
  renderQueue->QueueDataAligned(val, boneCount * 4 * sizeof(float));
  const unsigned int end = RQCT_MAX;
  renderQueue->QueueData(&end, sizeof(end));
  renderQueue->ApplyQueued();
}

void D12Shader::Select() {
  if (lastQueued == this && !anyDirty && !colorAttributeDirty)
    return;
  lastQueued = this;
  renderQueue->PrepareFor(1024);
  renderQueue->QueueCommand(rqSelectShader);
  const RQShader *send = this;
  renderQueue->QueueData(&send, sizeof(send));
  for (unsigned int i = 0; i < SCV_MAX; i++) {
    D12VectorBinding &binding = vBindings[i];
    if (!binding.isDirty || vectorOffsets[i] == -1)
      continue;
    const unsigned int type = RQCT_Float + binding.numVals - 1;
    renderQueue->QueueData(&type, sizeof(type));
    renderQueue->QueueData(&i, sizeof(i));
    renderQueue->QueueDataAligned(binding.value,
                                  binding.numVals * sizeof(float));
    binding.isDirty = false;
  }
  for (unsigned int i = 0; i < SCM_MAX; i++) {
    D12MatrixBinding &binding = mBindings[i];
    if (!binding.isDirty || matrixOffsets[i] == -1)
      continue;
    const unsigned int type = i == SCM_NormalMatrix ? RQCT_Mat33 : RQCT_Mat44;
    renderQueue->QueueData(&type, sizeof(type));
    renderQueue->QueueData(&i, sizeof(i));
    renderQueue->QueueDataAligned(binding.value, sizeof(binding.value));
    binding.isDirty = false;
  }
  anyDirty = false;
  if (colorAttributeDirty) {
    const unsigned int type = RQCT_Attribute, index = 0;
    renderQueue->QueueData(&type, sizeof(type));
    renderQueue->QueueData(&index, sizeof(index));
    renderQueue->QueueDataAligned(colorAttribute, sizeof(colorAttribute));
    colorAttributeDirty = false;
  }
  const unsigned int end = RQCT_MAX;
  renderQueue->QueueData(&end, sizeof(end));
  renderQueue->ApplyQueued();
}

RQShader *RQCreateShader(const char *pSource, const char *vSource,
                         unsigned int flags) {
  RQShader *ret = new D12Shader();
  renderQueue->QueueCommand(rqBuildShader);
  const void *send = ret;
  renderQueue->QueueData(&send, sizeof(send));
  renderQueue->QueueData(&pSource, sizeof(pSource));
  renderQueue->QueueData(&vSource, sizeof(vSource));
  renderQueue->QueueData(&flags, sizeof(flags));
  renderQueue->ApplyQueued();
  return ret;
}

void RQDeleteShader(RQShader *toDelete) {
  if (lastQueued == toDelete)
    lastQueued = nullptr;
  renderQueue->QueueCommand(rqDeleteShader);
  const RQShader *send = toDelete;
  renderQueue->QueueData(&send, sizeof(send));
  renderQueue->ApplyQueued();
}

// ---- the render queue's ----

void RQ_Command_rqBuildShader(char *&qData) {
  D12Shader *shad = RQ_PopFromQueue<D12Shader *>(qData);
  const char *p = RQ_PopFromQueue<const char *>(qData);
  const char *v = RQ_PopFromQueue<const char *>(qData);
  unsigned int flags = RQ_PopFromQueue<unsigned int>(qData);
  shad->flags = flags;
  shad->Build(p, v);
  free((void *)p);
  free((void *)v);
}

// the shader and its constants, each a type, an index (none for RQCT_Bones,
// which has its count) and its data, up to RQCT_MAX (D12Shader::Select,
// SetBonesConstant)
void RQ_Command_rqSelectShader(char *&qData) {
  D12Shader *shad = RQ_PopFromQueue<D12Shader *>(qData);
  D12Shader::activeShader = shad;
  RQConstantType ct = (RQConstantType)RQ_PopFromQueue<unsigned int>(qData);
  while (ct != RQCT_MAX) {
    switch (ct) {
    case RQCT_Float:
    case RQCT_Vec2:
    case RQCT_Vec3:
    case RQCT_Vec4:
      RQ_PopFromQueue<unsigned int>(qData);
      RQ_GetDataQueue(qData, (ct - RQCT_Float + 1) * sizeof(float));
      break;
    case RQCT_Mat33:
    case RQCT_Mat44:
      RQ_PopFromQueue<unsigned int>(qData);
      RQ_GetDataQueue(qData, sizeof(float) * 16);
      break;
    case RQCT_Bones: {
      int boneCount = RQ_PopFromQueue<int>(qData);
      RQ_GetDataQueue(qData, boneCount * 4 * sizeof(float));
      break;
    }
    case RQCT_Attribute:
      RQ_PopFromQueue<unsigned int>(qData);
      memcpy(d12ConstantColor, RQ_GetDataQueue(qData, sizeof(float) * 4),
             sizeof(d12ConstantColor));
      break;
    default:
      break;
    }
    ct = (RQConstantType)RQ_PopFromQueue<unsigned int>(qData);
  }
}

void RQ_Command_rqDeleteShader(char *&qData) {
  D12Shader *shader = RQ_PopFromQueue<D12Shader *>(qData);
  if (D12Shader::activeShader == shader)
    D12Shader::activeShader = nullptr;
  delete shader;
}
