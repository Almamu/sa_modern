// The GL ES 2 renderer's side of PC's custom pipelines (custompipes.h, #4451).
// The pipeline and its per-mesh draw are RWMBR's (Android's
// CustomBuildingPipeline.cpp and CustomCarEnvMapPipeline.cpp build theirs the
// same way, on nodeOpenGLAtomicAllInOne and the default render callback's mesh
// body); the env maps and the specular light are the emulator's PC terms
// (gl2toes2/ImplPCPipes.cpp).
#include "custompipes.h"

#include "Pipes/VehicleShinePS2.h"

#include <stdlib.h>

#include "../RWMBR/SDK/driver/mbr/baintogl.h"
#include "../RWMBR/SDK/driver/mbr/barstate.h"
#include "../RWMBR/SDK/gl2toes2/emuinternal.h"
#include "../RWMBR/SDK/src/pipe/p2/p2stdcls.h"
#include "../RWMBR/SDK/world/pipe/p2/mbr/nodeOpenGLAtomicAllInOne.h"
#include "../RWMBR/SDK/world/pipe/p2/mbr/opengllights.h"
#include "../RWMBR/SDK/world/pipe/p2/mbr/openglpipe.h"

namespace {

// RWMBR's default atomic instance callback (nodeOpenGLAtomicAllInOne.cpp's
// openglDefaultAtomicInstanceCB, as Android's
// CCustomCarEnvMapPipeline::CustomPipeInstanceCB copies it), with two
// differences:
//  - a reinstance writes the whole vertex, not only what was locked: the
//  default one writes the locked parts into a
//    new, uninitialised buffer, which Android never meets (its day/night
//    buildings mix two colour tables in the shader), but PC's do: nvc locks the
//    prelit colours of PC's day/night buildings to blend them on the CPU;
//  - with texCoords1, the second texture coordinates go to the shader as
//  VAT_TexCoord1 (they follow the first in the
//    vertex)
RwBool Instance(void *object, RxOpenGLMeshInstanceData *instanceData,
                const RwBool reinstance, const RwBool texCoords1) {
  const RpAtomic *atomic = (const RpAtomic *)object;
  const RpGeometry *geometry = RpAtomicGetGeometry(atomic);
  RwInt32 numTexCoords = RpGeometryGetNumTexCoordSets(geometry);
  RpGeometryFlag geomFlags = (RpGeometryFlag)RpGeometryGetFlags(geometry);

  instanceData->vertexDesc = (RwUInt32)geomFlags;

  if (!(geometry->lockedSinceLastInst & rpGEOMETRYLOCKALL) && reinstance)
    return TRUE;

  if (RpGeometryGetFlags(geometry) & rpGEOMETRYNATIVE) {
    // PC's RpGeometry has no pre-instanced vertex buffer (as the default
    // instance callback's PC: edit)
    instanceData->vertexBufferRef = 0;
    return TRUE;
  }

  if (instanceData->emuArrayRef && reinstance)
    emu_ArraysDelete(instanceData->emuArrayRef);

  if (!reinstance) {
    instanceData->vertexStride = sizeof(RwV3d);
    if (geomFlags & rpGEOMETRYNORMALS)
      instanceData->vertexStride += sizeof(RwV3d);
    if (geomFlags & rpGEOMETRYPRELIT)
      instanceData->vertexStride += sizeof(RwRGBA);
    instanceData->vertexStride += numTexCoords
                                  << (!RwHackNoCompressedTexCoords ? 2 : 3);
    instanceData->vertexDataSize =
        instanceData->vertexStride * instanceData->numVertices;
  }

  RwUInt8 *baseVertexMem = (RwUInt8 *)malloc(instanceData->vertexDataSize);

  _rxOpenGLAllInOneAtomicInstanceVertexArray(instanceData, atomic, geometry,
                                             geomFlags, numTexCoords, FALSE,
                                             baseVertexMem, nullptr, nullptr);

  emu_ArraysReset();

  if (nullptr != instanceData->indexData)
    emu_ArraysIndices(instanceData->indexData, GL_UNSIGNED_SHORT,
                      instanceData->numIndices);

  emu_ArraysVertex(baseVertexMem, instanceData->vertexDataSize,
                   instanceData->numVertices, instanceData->vertexStride);

  emu_ArraysVertexAttrib(VAT_Position, 3, GL_FLOAT, GL_FALSE, 0);
  RwUInt32 curOffset = sizeof(RwV3d);

  if (geomFlags & rpGEOMETRYNORMALS) {
    emu_ArraysVertexAttrib(VAT_Normal, 3, GL_FLOAT, GL_FALSE, curOffset);
    curOffset += sizeof(RwV3d);
  }

  if (geomFlags & rpGEOMETRYPRELIT) {
    emu_ArraysVertexAttrib(VAT_Color, 4, GL_UNSIGNED_BYTE, GL_TRUE, curOffset);
    curOffset += sizeof(RwRGBA);
  }

  if (numTexCoords > 0) {
    if (RwHackNoCompressedTexCoords)
      emu_ArraysVertexAttrib(VAT_TexCoord, 2, GL_FLOAT, GL_FALSE, curOffset);
    else
      emu_ArraysVertexAttrib(VAT_TexCoord, 2, GL_UNSIGNED_SHORT, GL_FALSE,
                             curOffset);
  }

  // the second set (written uncompressed whatever RwHackNoCompressedTexCoords
  // says: see the instancing's note)
  if (texCoords1 && numTexCoords > 1 && RwHackNoCompressedTexCoords)
    emu_ArraysVertexAttrib(VAT_TexCoord1, 2, GL_FLOAT, GL_FALSE,
                           curOffset + sizeof(RwTexCoords));

  instanceData->emuArrayRef =
      emu_ArraysStore(reinstance ? GL_TRUE : GL_FALSE, GL_TRUE);

  return TRUE;
}

RwBool InstanceCB(void *object, RxOpenGLMeshInstanceData *instanceData,
                  const RwBool, const RwBool reinstance) {
  return Instance(object, instanceData, reinstance, FALSE);
}

RwBool InstanceWithTexCoords1CB(void *object,
                                RxOpenGLMeshInstanceData *instanceData,
                                const RwBool, const RwBool reinstance) {
  return Instance(object, instanceData, reinstance, TRUE);
}

RxOpenGLMeshInstanceData *GetMesh(RwResEntry *repEntry, RwInt32 mesh) {
  RxOpenGLResEntryHeader *resEntryHeader =
      (RxOpenGLResEntryHeader *)(repEntry + 1);
  return (RxOpenGLMeshInstanceData *)(resEntryHeader + 1) + mesh;
}

} // namespace

RxPipeline *PortPipeCreateAtomicPipe(RwUInt32 pluginId,
                                     PortPipeRenderCallBack renderCB,
                                     RwBool texCoords1) {
  RxPipeline *pipe = RxPipelineCreate();
  RxNodeDefinition *nodedef = RxNodeDefinitionGetOpenGLAtomicAllInOne();

  if (pipe) {
    RxLockedPipe *lpipe = RxPipelineLock(pipe);
    if (lpipe && RxLockedPipeAddFragment(lpipe, nullptr, nodedef, NULL) &&
        RxLockedPipeUnlock(lpipe)) {
      RxPipelineNode *allinone =
          RxPipelineFindNodeByName(pipe, nodedef->name, nullptr, nullptr);

      RxOpenGLAllInOneSetInstanceCallBack(
          allinone, texCoords1 ? InstanceWithTexCoords1CB : InstanceCB);
      RxOpenGLAllInOneSetRenderCallBack(
          allinone, (RxOpenGLAllInOneRenderCallBack)renderCB);

      pipe->pluginId = pluginId;
      pipe->pluginData = pluginId;

      return pipe;
    }

    RxPipelineDestroy(pipe);
  }

  return nullptr;
}

RwInt32 PortPipeGetNumMeshes(RwResEntry *repEntry) {
  return ((RxOpenGLResEntryHeader *)(repEntry + 1))->numMeshes;
}

RpMaterial *PortPipeGetMeshMaterial(RwResEntry *repEntry, RwInt32 mesh) {
  return GetMesh(repEntry, mesh)->material;
}

RwBool PortPipeGetMeshVertexAlpha(RwResEntry *repEntry, RwInt32 mesh) {
  return GetMesh(repEntry, mesh)->vertexAlpha;
}

RwBool PortPipeFaintAlphaPassSkips(RwResEntry *repEntry, RwInt32 mesh) {
  return GetMesh(repEntry, mesh)->FaintAlphaPassSkips() ? TRUE : FALSE;
}

RwBool PortPipeLightingEnabled() { return _rwOpenGLLightingEnabled; }

// PC D3D9: PC's custom pipelines' mesh (D3D9RenderPreLit/D3D9RenderNotLit after
// RwD3D9SetSurfaceProperties when lit: no material colour when unlit), RWMBR's
// mesh draw by D3D9's rules (openglpipe.cpp's _rxOpenGLRenderMeshPC)
void PortPipeDrawMesh(RwResEntry *repEntry, RwInt32 mesh, RwUInt32 flags) {
  _rxOpenGLRenderMeshPC(GetMesh(repEntry, mesh), flags, FALSE);
}

RwBool PortPipeDrawShadowCasters(RwResEntry *repEntry, RwUInt32 flags) {
  if (!emu_ShadowMapCasting())
    return FALSE;
  RwInt32 numMeshes = PortPipeGetNumMeshes(repEntry);
  for (RwInt32 mesh = 0; mesh < numMeshes; mesh++)
    _rxOpenGLRenderMeshPC(GetMesh(repEntry, mesh), flags, FALSE);
  return TRUE;
}

void PortPipeSetEnvMap(RwTexture *texture, RwBool fromTexCoords1,
                       const RwReal *u, const RwReal *v, const RwReal *w,
                       RwReal coefficient, RwReal diffuseWeight, RwReal blend) {
  RwRaster *raster = texture ? RwTextureGetRaster(texture) : nullptr;
  RQTexture *tex = raster ? RASTEREXTFROMRASTER(raster)->tex : nullptr;

  if (tex == nullptr) {
    emu_PCResetEnvMap();
    return;
  }

  emu_PCSetEnvMap(tex, fromTexCoords1 ? GL_TRUE : GL_FALSE, u, v, w,
                  coefficient, diffuseWeight, blend);
}

void PortPipeResetEnvMap() { emu_PCResetEnvMap(); }

void PortPipeSetSpecular(const RwV3d *direction,
                         const RwRGBAReal *lightSpecular,
                         RwReal materialSpecular, RwReal power,
                         RwReal lightAmbient, RwReal lightDiffuse) {
  const float toLight[3] = {-direction->x, -direction->y, -direction->z};
  const float color[3] = {lightSpecular->red * materialSpecular,
                          lightSpecular->green * materialSpecular,
                          lightSpecular->blue * materialSpecular};

  emu_PCSetSpecular(toLight, color, lightAmbient, lightDiffuse, power);
}

void PortPipeResetSpecular() { emu_PCResetSpecular(); }

namespace {

RQTexture *ShinePassTexture(RwTexture *texture) {
  RwRaster *raster = texture ? RwTextureGetRaster(texture) : nullptr;
  return raster ? RASTEREXTFROMRASTER(raster)->tex : nullptr;
}

} // namespace

void PortPipeDrawMeshShinePS2(RwResEntry *repEntry, RwInt32 mesh,
                              const VehicleShinePS2Pass *passes,
                              RwInt32 numPasses) {
  RxOpenGLMeshInstanceData *instanceData = GetMesh(repEntry, mesh);
  if (instanceData->material == nullptr)
    return;
  // the passes drawn: a pass whose texture isn't there is left out
  RwInt32 numDrawn = 0;
  for (RwInt32 i = 0; i < numPasses; i++)
    if (ShinePassTexture(passes[i].texture))
      numDrawn++;
  if (numDrawn == 0)
    return;

  void *vertexAlpha, *srcBlend, *destBlend, *zWrite, *fogColour, *baseRaster;
  RwRenderStateGet(rwRENDERSTATEVERTEXALPHAENABLE, &vertexAlpha);
  RwRenderStateGet(rwRENDERSTATESRCBLEND, &srcBlend);
  RwRenderStateGet(rwRENDERSTATEDESTBLEND, &destBlend);
  RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &zWrite);
  RwRenderStateGet(rwRENDERSTATEFOGCOLOR, &fogColour);
  RwRenderStateGet(rwRENDERSTATETEXTURERASTER, &baseRaster);

  // unlit and untextured: the pass's shader takes only its own texture and
  // colour (RQES2ShaderBuilder.cpp's PS2SHINE lines). perf (#5791): set once
  // for all of the mesh's passes, which differ only in their texture and
  // uniforms (a car's paint has two, the environment map and the specular
  // map): each pass put every state back and the next set it again, the same
  // draws with twice the state changes and shader selections
  const RwBool lit = _rwOpenGLLightingEnabled;
  if (lit) {
    emu_glDisable(GL_LIGHTING);
    _rwOpenGLLightingEnabled = FALSE;
  }
  emu_PCSetMaterialColor(nullptr);
  emu_glColor4fv(_rwOpenGLOpaqueBlack);
  RwRenderStateSet(rwRENDERSTATETEXTURERASTER, nullptr);
  RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void *)TRUE);
  RwRenderStateSet(rwRENDERSTATESRCBLEND, (void *)rwBLENDONE);
  RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void *)rwBLENDONE);
  RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, (void *)FALSE);
  RwRenderStateSet(rwRENDERSTATEFOGCOLOR, nullptr);

  for (RwInt32 i = 0; i < numPasses; i++) {
    const VehicleShinePS2Pass &pass = passes[i];
    RQTexture *tex = ShinePassTexture(pass.texture);
    if (tex == nullptr)
      continue;
    emu_PS2SetShinePass(tex, pass.specular ? GL_TRUE : GL_FALSE, pass.u, pass.v,
                        pass.w, pass.colour);
    instanceData->DrawStored();
    emu_PS2ResetShinePass();
  }

  RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, vertexAlpha);
  RwRenderStateSet(rwRENDERSTATESRCBLEND, srcBlend);
  RwRenderStateSet(rwRENDERSTATEDESTBLEND, destBlend);
  RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, zWrite);
  RwRenderStateSet(rwRENDERSTATEFOGCOLOR, fogColour);
  RwRenderStateSet(rwRENDERSTATETEXTURERASTER, baseRaster);
  if (lit) {
    emu_glEnable(GL_LIGHTING);
    _rwOpenGLLightingEnabled = TRUE;
  }
}

void PortPipeDrawMeshWithShinePS2(RwResEntry *repEntry, RwInt32 mesh,
                                  RwUInt32 flags,
                                  const VehicleShinePS2Pass *passes,
                                  RwInt32 numPasses) {
  RxOpenGLMeshInstanceData *instanceData = GetMesh(repEntry, mesh);
  // the passes drawn: a pass whose texture isn't there is left out
  const VehicleShinePS2Pass *drawn[2];
  RwInt32 numDrawn = 0;
  for (RwInt32 i = 0; i < numPasses && numDrawn < 2; i++)
    if (ShinePassTexture(passes[i].texture))
      drawn[numDrawn++] = &passes[i];

  // perf (#5791): one draw for the mesh and its passes where the emulation
  // can fuse them (RQShader.h's RQ_PS2SHINE_FUSED: a lit mesh, no blending,
  // no alpha test, no shadow map); a single pass is fused with a second of
  // colour 0, which adds nothing
  bool fused = false;
  if (numDrawn > 0 && instanceData->material && _rwOpenGLLightingEnabled) {
    const VehicleShinePS2Pass &a = *drawn[0];
    const VehicleShinePS2Pass &b = *drawn[numDrawn > 1 ? 1 : 0];
    if (emu_PS2SetShineFused(ShinePassTexture(a.texture),
                             a.specular ? GL_TRUE : GL_FALSE, a.u, a.v, a.w,
                             a.colour, ShinePassTexture(b.texture),
                             b.specular ? GL_TRUE : GL_FALSE, b.u, b.v, b.w,
                             numDrawn > 1 ? b.colour : 0.0f)) {
      _rxOpenGLRenderMeshPC(instanceData, flags, FALSE);
      fused = emu_PS2ShineFusedDrawn();
      emu_PS2ResetShineFused();
    } else
      _rxOpenGLRenderMeshPC(instanceData, flags, FALSE);
  } else
    _rxOpenGLRenderMeshPC(instanceData, flags, FALSE);

  if (!fused)
    PortPipeDrawMeshShinePS2(repEntry, mesh, passes, numPasses);
}

void PortPipeDrawMeshPS2Building(RwResEntry *repEntry, RwInt32 mesh,
                                 RwUInt32 flags, const RwReal *ambient,
                                 const RwReal *matColour, RwReal limit,
                                 RwBool vertexAlpha,
                                 const RwMatrix *uvTransform) {
  RxOpenGLMeshInstanceData *instanceData = GetMesh(repEntry, mesh);
  if (instanceData->material == nullptr)
    return;

  // the texture as _rxOpenGLRenderMeshPC sets it
  RwRaster *raster = nullptr;
  RwTexture *texture = instanceData->material->texture;
  if ((flags & (rxGEOMETRY_TEXTURED | rpGEOMETRYTEXTURED2)) && texture) {
    raster = RwTextureGetRaster(texture);
    if (raster->privateFlags & rwRASTERSKIPRENDER)
      return;
  }

  // unlit: the colour is the shader's (RQES2ShaderBuilder.cpp's PS2BUILDING
  // lines), from the vertex colour
  const RwBool lit = _rwOpenGLLightingEnabled;
  if (lit) {
    emu_glDisable(GL_LIGHTING);
    _rwOpenGLLightingEnabled = FALSE;
  }
  if (_rwOpenGLColorMaterialEnabled) {
    emu_glDisable(GL_COLOR_MATERIAL);
    _rwOpenGLColorMaterialEnabled = FALSE;
  }
  emu_PCSetMaterialColor(nullptr);

  _rwOpenGLSetRenderState(rwRENDERSTATEVERTEXALPHAENABLE,
                          (void *)(intptr_t)vertexAlpha);
  if (raster) {
    _rwOpenGLSetRenderStateNoExtras(rwRENDERSTATETEXTURERASTER, (void *)raster);
    _rwOpenGLSetRenderState(rwRENDERSTATETEXTUREFILTER,
                            (void *)RwTextureGetFilterMode(texture));
  } else {
    _rwOpenGLSetRenderState(rwRENDERSTATETEXTURERASTER, (void *)nullptr);
  }

  if (uvTransform)
    emu_SetTextureMatrixEnabled((float *)uvTransform, TRUE);
  emu_PS2SetBuilding(ambient, matColour, limit);
  instanceData->DrawStored();
  emu_PS2ResetBuilding();
  if (uvTransform)
    emu_SetTextureMatrixEnabled(nullptr, FALSE);

  if (lit) {
    emu_glEnable(GL_LIGHTING);
    _rwOpenGLLightingEnabled = TRUE;
  }
}

void PortPipeInstanceTestArm() {
  if (emu_InstanceTestMode() <= 0)
    return;
  void *zWrite = nullptr;
  RwRenderStateGet(rwRENDERSTATEZWRITEENABLE, &zWrite);
  emu_InstanceTestArm(zWrite ? GL_TRUE : GL_FALSE);
}

void PortPipeInstanceTestDisarm() { emu_InstanceTestDisarm(); }
