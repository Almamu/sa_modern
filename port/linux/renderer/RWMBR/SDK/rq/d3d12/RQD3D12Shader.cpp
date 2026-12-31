// PC: the Direct3D 12 backend's shaders (#6019), after
// rq/vulkan/RQVKShader.cpp (rq/es2/RQES2Shader.cpp's commands). The main
// thread's side is Vulkan's: each constant kept, and sent with rqSelectShader
// when it has changed and the shader has it.
//
// The shaders are built as Vulkan's are (rq/vulkan/RQVKGLSL.cpp's Vulkan GLSL,
// its uniforms' std140 block, its SPIR-V key), and their SM 5.0 bytecode found
// in the Direct3D backends' shared table (#6018's tools/dxbc.py) under the same
// key. A shader of the same two stages as another shares its id, and so its
// pipeline states.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <string>
#include <utility>

#include "../../../../../platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "../vulkan/RQVKGLSL.h"
#include "RQD3D12.h"

D12Shader *D12Shader::activeShader;
float D12Shader::colorAttribute[4] = {1.0f, 1.0f, 1.0f, 1.0f};
bool D12Shader::colorAttributeDirty = true;

namespace {

// the uniform names of the constants (ES2Shader::InitializeAfterCompile's,
// rq/vulkan/RQVKShader.cpp's)
const char *const vectorNames[SCV_MAX] = {"AmbientLightColor",
                                          "DirLightDiffuseColor",
                                          "DirLightDirection",
                                          "DirBackLightDirection",
                                          "DirLight2DiffuseColor",
                                          "DirLight2Direction",
                                          "DirLight3DiffuseColor",
                                          "DirLight3Direction",
                                          "MaterialEmissive",
                                          "MaterialAmbient",
                                          "MaterialDiffuse",
                                          "EnvMapCoefficient",
                                          "CameraPosition",
                                          "FogDistances",
                                          "FogColor",
                                          "ContrastMult",
                                          "ContrastAdd",
                                          "DetailTiling",
                                          "AlphaModulate",
                                          "ColorInterp",
                                          "RedGrade",
                                          "GreenGrade",
                                          "BlueGrade",
                                          "WaterSpecs",
                                          "PCEnvU",
                                          "PCEnvV",
                                          "PCEnvW",
                                          "PCEnvCombine",
                                          "PCSpecDirection",
                                          "PCSpecColor",
                                          "PCSpecLight",
                                          "DirLight4DiffuseColor",
                                          "DirLight4Direction",
                                          "DirLight5DiffuseColor",
                                          "DirLight5Direction",
                                          "DirLight6DiffuseColor",
                                          "DirLight6Direction",
                                          "DirLight7DiffuseColor",
                                          "DirLight7Direction",
                                          "PCMaterialColor",
                                          "AlphaTestRef",
                                          "ShadowParams",
                                          "ShadowLight",
                                          "ShadowCascade",
                                          "ShadowRings",
                                          "ShadowRings2",
                                          "ShadowTile0",
                                          "ShadowTile1",
                                          "ShadowTile2",
                                          "ShadowNearTile",
                                          "PS2ShineU",
                                          "PS2ShineV",
                                          "PS2ShineW",
                                          "PS2ShineCombine",
                                          "TargetLevels"};
const char *const matrixNames[SCM_MAX] = {
    "ProjMatrix",   "ViewMatrix",  "ObjMatrix",   "NormalMatrix",
    "ShadowMatrix", "ShadowRing0", "ShadowRing1", "ShadowRing2"};

// each pair of stages' id (the pipeline states' key), by their keys
std::map<std::pair<uint64_t, uint64_t>, unsigned> pairIds;

// a stage's bytecode by its SPIR-V's key, said once in the log when the table
// lacks it (its shader's draws are skipped, as rq/vulkan's)
bool Stage(const std::string &source, bool vertex, unsigned flags,
           D3D12_SHADER_BYTECODE &out, uint64_t &key) {
  key = vk::SPIRVKey(source, vertex);
  const void *code;
  size_t size;
  if (!d12::ShaderBytecode(key, code, size)) {
    PortLogWarn("renderer: Direct3D 12: no bytecode for the %s shader of "
                "flags 0x%08x (key %016llx): its draws are skipped\n",
                vertex ? "vertex" : "pixel", flags, (unsigned long long)key);
    return false;
  }
  out.pShaderBytecode = code;
  out.BytecodeLength = size;
  return true;
}

// PC (perf1): the shader of the last rqSelectShader queued (the main
// thread's), as rq/vulkan's: a select of it with nothing changed is left out
D12Shader *lastQueued;

} // namespace

D12Shader::D12Shader() {
  for (int i = 0; i < SCV_MAX; i++) {
    vectorOffsets[i] = -2; // not known yet: sent (ES2's uniformID -2)
    vectorSizes[i] = 0;
  }
  for (int i = 0; i < SCM_MAX; i++) {
    matrixOffsets[i] = -2;
    matrixSizes[i] = 0;
  }
}

D12Shader::~D12Shader() {
  if (activeShader == this)
    activeShader = nullptr;
}

bool D12Shader::Build(const char *pCode, const char *vCode) {
  VKGLSL glsl;
  vk::TranslateGLSL(pCode, vCode, glsl);
  attributeMask = glsl.attributeMask;
  samplerMask = glsl.samplerMask;
  for (int i = 0; i < SCV_MAX; i++)
    vectorOffsets[i] = -1;
  for (int i = 0; i < SCM_MAX; i++)
    matrixOffsets[i] = -1;
  if (!Stage(glsl.vertex, true, flags, vertex, vertexKey) ||
      !Stage(glsl.pixel, false, flags, pixel, pixelKey)) {
    vertex.pShaderBytecode = pixel.pShaderBytecode = nullptr;
    return false;
  }
  std::pair<uint64_t, uint64_t> pair(vertexKey, pixelKey);
  std::map<std::pair<uint64_t, uint64_t>, unsigned>::iterator found =
      pairIds.find(pair);
  if (found == pairIds.end())
    found = pairIds.insert(std::make_pair(pair, (unsigned)pairIds.size() + 1))
                .first;
  id = found->second;

  // the constants' places in the block, as rq/vulkan's
  const std::vector<VKUniform> &uniforms = glsl.uniforms;
  unsigned offset = glsl.blockSize;
  block.assign(offset ? (offset + 15) & ~15u : 0, 0);
  blockDirty = true;
  for (int i = 0; i < SCV_MAX; i++)
    for (size_t u = 0; u < uniforms.size(); u++) {
      if (uniforms[u].name != vectorNames[i] || uniforms[u].arraySize)
        continue;
      const std::string &type = uniforms[u].type;
      vectorSizes[i] = type == "float"  ? 1
                       : type == "vec2" ? 2
                       : type == "vec3" ? 3
                       : type == "vec4" ? 4
                                        : 0;
      if (vectorSizes[i])
        vectorOffsets[i] = uniforms[u].offset;
    }
  for (int i = 0; i < SCM_MAX; i++)
    for (size_t u = 0; u < uniforms.size(); u++) {
      if (uniforms[u].name != matrixNames[i] || uniforms[u].arraySize)
        continue;
      matrixSizes[i] = uniforms[u].type == "mat3"   ? 9
                       : uniforms[u].type == "mat4" ? 16
                                                    : 0;
      if (matrixSizes[i])
        matrixOffsets[i] = uniforms[u].offset;
    }
  bonesOffset = -1;
  for (size_t u = 0; u < uniforms.size(); u++)
    if (uniforms[u].name == "Bones" && uniforms[u].type == "vec4" &&
        uniforms[u].arraySize) {
      bonesOffset = uniforms[u].offset;
      bonesCapacity = uniforms[u].arraySize;
    }
  return true;
}

// ---- the main thread's side: ES2Shader's (RQES2Shader.cpp), the constants
// sent when they've changed ----

void D12Shader::SetVectorConstant(RQShaderVectorConstantID id, const float *val,
                                  int numVals) {
  VectorBinding &binding = vBindings[id];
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
  MatrixBinding &binding = mBindings[id];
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
    VectorBinding &binding = vBindings[i];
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
    MatrixBinding &binding = mBindings[i];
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
  if (!shad->Build(p, v))
    PortLogWarn("renderer: Direct3D 12: shader of flags 0x%x not built: its "
                "draws are skipped\n",
                flags);
  else
    d12::WarmPipelines(shad); // the list's pipeline states of it, made by the
                              // warm-up's thread
  free((void *)p);
  free((void *)v);
}

// the shader and its constants, each a type, an index (none for RQCT_Bones,
// which has its count) and its data, up to RQCT_MAX (D12Shader::Select,
// SetBonesConstant)
void RQ_Command_rqSelectShader(char *&qData) {
  D12Shader *shad = RQ_PopFromQueue<D12Shader *>(qData);
  D12Shader::activeShader = shad;
  unsigned char *block = shad->block.empty() ? nullptr : &shad->block[0];
  RQConstantType ct = (RQConstantType)RQ_PopFromQueue<unsigned int>(qData);
  while (ct != RQCT_MAX) {
    switch (ct) {
    case RQCT_Float:
    case RQCT_Vec2:
    case RQCT_Vec3:
    case RQCT_Vec4: {
      unsigned int index = RQ_PopFromQueue<unsigned int>(qData);
      int count = ct - RQCT_Float + 1;
      const float *data =
          (const float *)RQ_GetDataQueue(qData, count * sizeof(float));
      if (index < SCV_MAX && shad->vectorOffsets[index] >= 0 &&
          shad->vectorSizes[index] == count &&
          memcmp(block + shad->vectorOffsets[index], data,
                 count * sizeof(float)) != 0) {
        memcpy(block + shad->vectorOffsets[index], data, count * sizeof(float));
        shad->blockDirty = true;
      }
      break;
    }
    case RQCT_Mat33:
    case RQCT_Mat44: {
      unsigned int index = RQ_PopFromQueue<unsigned int>(qData);
      const float *data =
          (const float *)RQ_GetDataQueue(qData, sizeof(float) * 16);
      int size = ct == RQCT_Mat33 ? 9 : 16;
      if (index < SCM_MAX && shad->matrixOffsets[index] >= 0 &&
          shad->matrixSizes[index] == size) {
        float *to = (float *)(block + shad->matrixOffsets[index]);
        if (size == 16)
          memcpy(to, data, sizeof(float) * 16);
        else {
          // RQES2Shader.cpp's 3x3 of the 4x4, a column a vec4 in std140
          for (int c = 0; c < 3; c++)
            for (int r = 0; r < 3; r++)
              to[c * 4 + r] = data[c * 4 + r];
        }
        shad->blockDirty = true;
      }
      break;
    }
    case RQCT_Bones: {
      int boneCount = RQ_PopFromQueue<int>(qData);
      const float *data =
          (const float *)RQ_GetDataQueue(qData, boneCount * 4 * sizeof(float));
      if (shad->bonesOffset >= 0) {
        unsigned count = (unsigned)boneCount < shad->bonesCapacity
                             ? boneCount
                             : shad->bonesCapacity;
        memcpy(block + shad->bonesOffset, data, count * 4 * sizeof(float));
        shad->blockDirty = true;
      }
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
  delete shader;
}
