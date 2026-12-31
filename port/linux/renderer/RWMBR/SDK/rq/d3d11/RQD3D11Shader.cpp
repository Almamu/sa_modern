// PC: the Direct3D 11 backend's shaders (#6018), after rq/metal/RQMTLShader.mm
// (rq/es2/RQES2Shader.cpp's commands). The sources are the ES2 builder's
// (RQES2ShaderBuilder.cpp, the same feature flags, and the post effects'
// fixed ones), GLSL ES 1.00, turned into Vulkan GLSL 4.50 by rq/vulkan's
// RQVKGLSL.cpp; their DXBC is the precompiled table's (../dx/RQDXBC.h,
// tools/dxbc.py), looked up by the Vulkan GLSL's key. A source the table
// hasn't got (a flag set tools/vkspirv.py's reachable() lacks) gives no
// shader: its draws are skipped, said once in the log with its flags and kept
// in the cache folder's d3d11/missing-shaders.txt, as Vulkan's
// vulkan/missing-shaders.txt (vkspirv.py --merge reads both). Each source's
// shader is made once: shaders of the same flags share it.
//
// The uniforms are the Vulkan block (std140, RQVKGLSL.h's VKUniform), one
// constant buffer for both stages (b0, RQD3D11State.cpp binds it at its place
// in the uniforms ring); the samplers are t1-t3 / s1-s3 (RQD3D11Texture.cpp).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <set>
#include <string>

#include "../../../../../platform/portlog.h" // PortLog: the ports' log, written by its own thread (#5733)
#include "../../../../glue/renderer_glue.h"
#include "RQD3D11.h"

D11Shader *D11Shader::activeShader;
float D11Shader::colorAttribute[4] = {1.0f, 1.0f, 1.0f, 1.0f};
bool D11Shader::colorAttributeDirty = true;

namespace {

// the uniform names of the constants (ES2Shader::InitializeAfterCompile's)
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

// the shaders made, by their key: shared by every RQShader of the same
// source. Never released: the backend's whole life
std::map<uint64_t, ID3D11VertexShader *> vertexShaders;
std::map<uint64_t, ID3D11PixelShader *> pixelShaders;
std::set<unsigned> missingLogged;

// a flag set the table hasn't got, said once and kept in the cache folder's
// d3d11/missing-shaders.txt (vkspirv.py --merge's log)
void Missing(unsigned flags) {
  if (!missingLogged.insert(flags).second)
    return;
  PortLogWarn("renderer: Direct3D 11: shader flags %08x aren't in the DXBC "
              "table (tools/dxbc.py): their draws are skipped\n",
              flags);
  char path[1024];
  PortRendererFullPath("d3d11-missing-shaders.txt", path, sizeof(path));
  FILE *log = fopen(path, "a");
  if (log) {
    fprintf(log, "%08x\n", flags);
    fclose(log);
  }
}

} // namespace

D11Shader::D11Shader() {
  for (int i = 0; i < SCV_MAX; i++) {
    vectorOffsets[i] = -2; // not known yet: sent (ES2's uniformID -2)
    vectorSizes[i] = 0;
  }
  for (int i = 0; i < SCM_MAX; i++) {
    matrixOffsets[i] = -2;
    matrixSizes[i] = 0;
  }
}

D11Shader::~D11Shader() {
  if (activeShader == this)
    activeShader = NULL;
}

bool D11Shader::Build(const char *pCode, const char *vCode) {
  VKGLSL glsl;
  vk::TranslateGLSL(pCode, vCode, glsl);
  uniforms = glsl.uniforms;
  attributeMask = glsl.attributeMask;
  samplerMask = glsl.samplerMask;
  unsigned offset = glsl.blockSize;
  uint64_t vertexKey = vk::SPIRVKey(glsl.vertex, true);
  uint64_t pixelKey = vk::SPIRVKey(glsl.pixel, false);
  size_t pixelSize = 0;
  vertexCode = dx::FindDXBC(vertexKey, &vertexCodeSize);
  const void *pixelCode = dx::FindDXBC(pixelKey, &pixelSize);
  if (!vertexCode || !pixelCode) {
    Missing(flags);
    return false;
  }
  ID3D11VertexShader *&vertex = vertexShaders[vertexKey];
  if (!vertex)
    d11::device->CreateVertexShader(vertexCode, vertexCodeSize, nullptr,
                                    &vertex);
  ID3D11PixelShader *&pixel = pixelShaders[pixelKey];
  if (!pixel)
    d11::device->CreatePixelShader(pixelCode, pixelSize, nullptr, &pixel);
  vertexShader = vertex;
  pixelShader = pixel;
  if (!vertexShader || !pixelShader)
    return false;

  // the constants' places in the block
  block.assign(offset ? (offset + 15) & ~15u : 0, 0);
  blockDirty = true;
  for (int i = 0; i < SCV_MAX; i++) {
    vectorOffsets[i] = -1;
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
  }
  for (int i = 0; i < SCM_MAX; i++) {
    matrixOffsets[i] = -1;
    for (size_t u = 0; u < uniforms.size(); u++) {
      if (uniforms[u].name != matrixNames[i] || uniforms[u].arraySize)
        continue;
      matrixSizes[i] = uniforms[u].type == "mat3"   ? 9
                       : uniforms[u].type == "mat4" ? 16
                                                    : 0;
      if (matrixSizes[i])
        matrixOffsets[i] = uniforms[u].offset;
    }
  }
  bonesOffset = -1;
  for (size_t u = 0; u < uniforms.size(); u++) {
    if (uniforms[u].name == "Bones" && uniforms[u].type == "vec4" &&
        uniforms[u].arraySize) {
      bonesOffset = uniforms[u].offset;
      bonesCapacity = uniforms[u].arraySize;
    }
  }
  return true;
}

// ---- the main thread's side: ES2Shader's (RQES2Shader.cpp), the constants
// sent when they've changed ----

void D11Shader::SetVectorConstant(RQShaderVectorConstantID which,
                                  const float *val, int numVals) {
  D11VectorBinding &binding = vBindings[which];
  if (binding.numVals != (unsigned)numVals ||
      memcmp(binding.value, val, numVals * sizeof(float)) != 0) {
    memcpy(binding.value, val, numVals * sizeof(float));
    binding.isDirty = true;
    anyDirty |= vectorOffsets[which] != -1;
  }
  binding.numVals = numVals;
}

void D11Shader::SetMatrixConstant(RQShaderMatrixConstantID which,
                                  const float *val) {
  D11MatrixBinding &binding = mBindings[which];
  if (memcmp(binding.value, val, sizeof(binding.value)) != 0) {
    memcpy(binding.value, val, sizeof(binding.value));
    binding.isDirty = true;
    anyDirty |= matrixOffsets[which] != -1;
  }
}

void D11Shader::SetColorAttribute(const float *val) {
  memcpy(colorAttribute, val, sizeof(colorAttribute));
  colorAttributeDirty = true;
}

// PC (perf1): the shader of the last rqSelectShader queued (the main
// thread's): a select of it again with nothing of it changed is left out, as
// RQVKShader.cpp's (which says why); a delete forgets it
static D11Shader *lastQueued;

void D11Shader::SetBonesConstant(int boneCount, const float *val) {
  renderQueue->PrepareFor(boneCount * 4 * sizeof(float) + 64);
  lastQueued = this;
  renderQueue->QueueCommand(rqSelectShader);
  {
    const RQShader *send = this;
    renderQueue->QueueData(&send, sizeof(send));
  }
  {
    const unsigned int send = RQCT_Bones;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->QueueData(&boneCount, sizeof(boneCount));
  renderQueue->QueueDataAligned(val, boneCount * 4 * sizeof(float));
  {
    const unsigned int send = RQCT_MAX;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
}

void D11Shader::Select() {
  if (lastQueued == this && !anyDirty && !colorAttributeDirty)
    return;
  lastQueued = this;
  renderQueue->PrepareFor(1024);
  renderQueue->QueueCommand(rqSelectShader);
  {
    const RQShader *send = this;
    renderQueue->QueueData(&send, sizeof(send));
  }
  // ES2VectorBinding::Apply: what's changed and the shader may have (its offset
  // unknown yet, or known)
  for (unsigned int i = 0; i < SCV_MAX; i++) {
    D11VectorBinding &binding = vBindings[i];
    if (!binding.isDirty || vectorOffsets[i] == -1)
      continue;
    const unsigned int send = RQCT_Float + binding.numVals - 1;
    renderQueue->QueueData(&send, sizeof(send));
    renderQueue->QueueData(&i, sizeof(i));
    renderQueue->QueueDataAligned(binding.value,
                                  binding.numVals * sizeof(float));
    binding.isDirty = false;
  }
  for (unsigned int i = 0; i < SCM_MAX; i++) {
    D11MatrixBinding &binding = mBindings[i];
    if (!binding.isDirty || matrixOffsets[i] == -1)
      continue;
    const unsigned int send = i == SCM_NormalMatrix ? RQCT_Mat33 : RQCT_Mat44;
    renderQueue->QueueData(&send, sizeof(send));
    renderQueue->QueueData(&i, sizeof(i));
    renderQueue->QueueDataAligned(binding.value, sizeof(binding.value));
    binding.isDirty = false;
  }
  anyDirty = false; // what's left dirty the shader hasn't: never sent
  if (colorAttributeDirty) {
    const unsigned int send = RQCT_Attribute, index = 0;
    renderQueue->QueueData(&send, sizeof(send));
    renderQueue->QueueData(&index, sizeof(index));
    renderQueue->QueueDataAligned(colorAttribute, sizeof(colorAttribute));
    colorAttributeDirty = false;
  }
  {
    const unsigned int send = RQCT_MAX;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
}

RQShader *RQCreateShader(const char *pSource, const char *vSource,
                         unsigned int flags) {
  RQShader *ret = new D11Shader();
  renderQueue->QueueCommand(rqBuildShader);
  {
    const void *send = ret;
    renderQueue->QueueData(&send, sizeof(send));
  }
  {
    const char *send = pSource;
    renderQueue->QueueData(&send, sizeof(send));
  }
  {
    const char *send = vSource;
    renderQueue->QueueData(&send, sizeof(send));
  }
  {
    const unsigned int send = flags;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
  return ret;
}

void RQDeleteShader(RQShader *toDelete) {
  if (lastQueued == toDelete)
    lastQueued = NULL;
  renderQueue->QueueCommand(rqDeleteShader);
  {
    const RQShader *send = toDelete;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
}

// ---- the render queue's ----

void RQ_Command_rqBuildShader(char *&qData) {
  D11Shader *shad = RQ_PopFromQueue<D11Shader *>(qData);
  const char *p = RQ_PopFromQueue<const char *>(qData);
  const char *v = RQ_PopFromQueue<const char *>(qData);
  unsigned int flags = RQ_PopFromQueue<unsigned int>(qData);
  shad->flags = flags; // before Build: a function that can't be made names its
                       // shader's flags
  if (!shad->Build(p, v))
    PortLogWarn(
        "renderer: Direct3D 11: shader of flags 0x%x not built: its draws "
        "are skipped\n",
        flags);
  free((void *)p);
  free((void *)v);
}

// the shader and its constants, each a type, an index (none for RQCT_Bones,
// which has its count) and its data, up to RQCT_MAX (D11Shader::Select,
// SetBonesConstant), into the shader's block. As GL's glUniform*, a constant of
// another type than the uniform's is not set
void RQ_Command_rqSelectShader(char *&qData) {
  D11Shader *shad = RQ_PopFromQueue<D11Shader *>(qData);
  D11Shader::activeShader = shad;
  unsigned char *block = D11Data(shad->block);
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
    case RQCT_Attribute: {
      RQ_PopFromQueue<unsigned int>(qData);
      memcpy(d11ConstantColor, RQ_GetDataQueue(qData, sizeof(float) * 4),
             sizeof(d11ConstantColor));
      break;
    }
    default:
      break;
    }
    ct = (RQConstantType)RQ_PopFromQueue<unsigned int>(qData);
  }
}

void RQ_Command_rqDeleteShader(char *&qData) {
  D11Shader *shader = RQ_PopFromQueue<D11Shader *>(qData);
  delete shader;
}
