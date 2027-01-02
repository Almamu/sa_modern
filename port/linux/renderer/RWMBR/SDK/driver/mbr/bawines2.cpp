#include "../../../../../platform/renderer_stats.h" // #6075: the overlay's figures
#include "../../../../OSWrapper/OS_BASE/OS/OSSystem.h"
#include "../../../../glue/renderer_glue.h"
#include "../../gl2toes2/emuinternal.h"
#include "../../os/mbr/ostypes.h"
#include "../../rq/RQBackend.h"
#include "../../rq/RQRenderTarget.h"
#include "../../rq/RQTexture.h"
#include "../../rq/RenderQueue.h"
#include "../../src/baraster.h"
#include "../../src/plcore/badevice.h"
#include "../../src/plcore/batype.h"
#include "../../world/pipe/p2/mbr/openglpipe.h"
#include "../common/barwtyp.h"
#include "baintogl.h"
#include <stdlib.h>

extern "C" int PortSmoothGradients(
    void); // Frontend_PC.cpp's: Display Setup > Advanced's Smooth Gradients row
extern "C" float PortRenderScale(void); // Frontend_PC.cpp's: Display's Graphics
                                        // page's Render Scale row (#5816)
extern "C" int
PortScreenshotTake(void); // src/Game/Core/Screenshot.cpp's: F12's screenshot is
                          // this frame's (#5829)

// defined in Code/Core/Main.cpp
extern "C" int skipFrame;

// defined in baintogl.cpp
RwBool _rwOpenGLOpen();
void _rwOpenGLClose();
// defined in barstate.cpp
void _rwOpenGLRenderStateClose();
void _rwOpenGLSetInitialRenderState();
// defined in bantexgl.cpp
void _rwSetES2TextureType(RwPlatformID withId);
// defined in baim2dgl.cpp
void _rwOpenGLIm2DOpen(RwDevice *device);
// defined in bastdogl.cpp
void _rwOpenGLSetStandards(RwStandardFunc *funcs, RwInt32 numFuncs);
// defined in bautilgl.cpp
RwInt32 _rwOpenGLGetMaxSupportedTextureSize();
// defined in gl2toes2/EmuRenderTarget.cpp
int emu_IsAltRenderTarget();
void emu_SwapAltRenderTarget();
void emu_BindAltRenderTarget();
// defined in gl2toes2/ImplArrays.cpp
void emu_ArraysProcessQueue(unsigned char flush);

static RwBool OpenGLLoadExtensions() {
  if (RQHasCap(RQC_PVR)) {
    _rwSetES2TextureType(rwID_ES2_PVR);
  }

  if (RQHasCap(RQC_ATC)) {
    _rwSetES2TextureType(rwID_ES2_ATC);
  }

  if (RQHasCap(RQC_DXT)) {
    _rwSetES2TextureType(rwID_ES2_DXT);
  }

  return TRUE;
}

static void *_rwGLRasterContextCtor(void *object, RwInt32 offsetInObject,
                                    RwInt32 sizeInObject) {
  // a bare return: the extension's initialisation was compiled out
  return object;
}

RwBool _rwDeviceRegisterPlugin() {
  RasterExtOffset =
      RwRasterRegisterPlugin(sizeof(_rwGlRasterExt), rwID_DEVICEMODULE,
                             _rwGLRasterContextCtor, nullptr, nullptr);

  if (RasterExtOffset < 0) {
    return FALSE;
  }

  return TRUE;
}

RwBool _rwOpenGLSystem(RwInt32 request, void *pOut, void *pInOut, RwInt32 nIn) {
  // PC: the video modes are the window layer's, and the device has a subsystem
  // (psSelectDevice reads both)
  RwBool portResult;
  if (PortDeviceSystem(request, pOut, pInOut, nIn, &portResult))
    return portResult;

  switch (request) {
  case rwDEVICESYSTEMGETNUMMODES: {
    RwInt32 *npOut = (RwInt32 *)pOut;

    *npOut = 1;
    return TRUE;
  }

  case rwDEVICESYSTEMGETMODE:
  case rwDEVICESYSTEMGETCURRENTSUBSYSTEM:
    *(RwInt32 *)pOut = 0;
    return TRUE;

  case rwDEVICESYSTEMGETMODEINFO: {
    RwVideoMode *mode = (RwVideoMode *)pOut;

    if (nIn != 0) {
      return FALSE;
    }

    mode->width = OS_ScreenGetWidth();
    mode->height = OS_ScreenGetHeight();
    mode->depth = 32;
    mode->flags = rwVIDEOMODEEXCLUSIVE;
    return TRUE;
  }

  case rwDEVICESYSTEMUSEMODE:
  case rwDEVICESYSTEMFOCUS:
  case rwDEVICESYSTEMINITPIPELINE:
  case rwDEVICESYSTEMINITIATESTOP:
    return TRUE;

  case rwDEVICESYSTEMREGISTER: {
    RwDevice *device = (RwDevice *)pOut;
    RwMemoryFunctions *memFuncs = (RwMemoryFunctions *)pInOut;

    *device = *_rwDeviceGetHandle();

    _rwOpenGLIm2DOpen(device);

    dgGGlobals.memFuncs = memFuncs;
    return TRUE;
  }

  case rwDEVICESYSTEMOPEN:
    if (!_rwOpenGLOpen()) {
      return FALSE;
    }
    return TRUE;

  case rwDEVICESYSTEMCLOSE:
    _rwOpenGLClose();
    return TRUE;

  case rwDEVICESYSTEMSTART:
    OpenGLLoadExtensions();
    _rwOpenGLSetInitialRenderState();
    return TRUE;

  case rwDEVICESYSTEMSTOP:
    _rwOpenGLRenderStateClose();
    return TRUE;

  case rwDEVICESYSTEMGETMAXTEXTURESIZE:
    *(RwInt32 *)pOut = _rwOpenGLGetMaxSupportedTextureSize();
    return TRUE;

  case rwDEVICESYSTEMSTANDARDS:
    _rwOpenGLSetStandards((RwStandardFunc *)pOut, nIn);
    return TRUE;

  case rwDEVICESYSTEMGETID:
    // rwID_PCOGL, spelled as a number: this unit's DWARF only meets
    // RwPlatformID later, in OpenGLLoadExtensions
    *(RwUInt16 *)pOut = 2;
    return TRUE;

  default:
    break;
  }

  return FALSE;
}

// Render Scale (#5816, docs/linux-port.md#render-scale): not PC's. The game's
// Idle calls these around the frame's 3D scene (from before its clear to after
// the motion blur, Render2dStuff's HUD after): the render queue's backend draws
// it at the setting's scale times the video mode's size, and filters it into
// the video mode's back buffer at the end, where the HUD, the menus and the
// text are drawn. The game's numbers (the camera's raster, its viewports, the
// 2D vertices, the copies into the post effects' textures) stay the video
// mode's: the backend takes them at the scene's scale. The swap ends a scene
// that's still open
static bool sceneOpen;

// PC (perf1), not PC's: whether every texel of the raster's texture, at every
// level uploaded, has alpha 128 or more (RQTexture::AlphaOpaque, from its
// uploads), so neither a texel nor a filtered sample of it can be fainter. The
// game's PS2 Visuals then leaves out an atomic's second alpha pass, which would
// draw nothing (Renderer.cpp's RenderAtomicTwoAlphaPasses). False when it can't
// be told (no texture yet, a render target's, a format that isn't PC's)
// PC (perf1), not PC's: the game's PS2 Visuals' second alpha pass of an atomic
// whose prelit alphas are all 255 (Renderer.cpp's RenderAtomicTwoAlphaPasses):
// while it's on, a mesh that can't draw a texel under 128 is left out
// (RxOpenGLMeshInstanceData::DrawStored)
extern "C" void PortSetFaintAlphaPass(RwBool on) {
  skipOpaqueAlphaRender = on != FALSE;
}

extern "C" RwBool PortRasterAlphaOpaque(RwRaster *raster) {
  if (raster == nullptr)
    return FALSE;
  _rwGlRasterExt *rasExt = RASTEREXTFROMRASTER(raster);
  return rasExt->tex && rasExt->tex->AlphaOpaque() ? TRUE : FALSE;
}

// perf1 (#6005), not PC's: the game's copies of a model drawn as instances
// (Renderer.cpp's CRenderer::GroupInstances): whether the render queue draws
// them, and from the set to the clear, every stored mesh draw at each of the
// matrices (gl2toes2's emu_InstancesSet). $GTASA_PORT_INSTANCING=0 draws
// every copy by itself, a debug aid (docs/linux-port.md)
extern "C" RwBool PortInstancingSupported(void) {
  static int off = -1;
  if (off < 0) {
    const char *setting = getenv("GTASA_PORT_INSTANCING");
    off = setting && atoi(setting) == 0 ? 1 : 0;
  }
  return !off && renderQueue && emu_InstancesSupported() ? TRUE : FALSE;
}

extern "C" void PortInstancesSet(const RwReal *matrices, RwUInt32 count) {
  emu_InstancesSet(matrices, count);
}

extern "C" void PortInstancesClear(void) { emu_InstancesClear(); }

// #6025 (Shadow Quality High), not PC's: the game's shadow map
// (src/Game/Renderer/ShadowMap.cpp). Whether the renderer draws it (every RQ
// backend: the shaders are RQES2ShaderBuilder.cpp's SHADERFLAG_SHADOWCASTER and
// SHADERFLAG_SHADOWMAP; $GTASA_PORT_SHADOWMAP=0 turns it off, a debug aid);
// the map's camera texture made an RGBA8 target with a 24-bit depth (a camera
// texture is PC's 565 with a low-accuracy depth); its caster pass, between its
// camera's begin and end, every draw writing its depth, with the map's matrix
// (the world to the map's clip space, GL's) given back; and its receivers, the
// stored meshes drawn from the begin to the end (the scene and its mirror),
// with the matrix, ShadowParams, ShadowLight, ShadowCascade and the far
// rings' ShadowRing0, ShadowRing1 and ShadowRings (RQShader.h).
// The map is an atlas of squares (ShadowMap.cpp's): each caster pass draws
// into its own (viewportX and viewportY from the raster's bottom left, as GL's
// viewport, and viewportSize), clearing only it first, so a square that isn't
// drawn this frame (smap7: the far rings, drawn every few frames) keeps what
// it holds
extern "C" RwBool PortShadowMapSupported(void) {
  static int off = -1;
  if (off < 0) {
    const char *setting = getenv("GTASA_PORT_SHADOWMAP");
    off = setting && atoi(setting) == 0 ? 1 : 0;
  }
  // every RQ backend: Vulkan, GL, Metal, and Direct3D 11 and 12 (#6223:
  // they were left out, Medium's shadows, until the map was tried on them)
  return !off && renderQueue ? TRUE : FALSE;
}

extern "C" RwBool PortShadowMapRasterSetup(RwRaster *raster) {
  if (!raster || raster->cType != rwRASTERTYPECAMERATEXTURE)
    return FALSE;
  _rwGlRasterExt *rasExt = RASTEREXTFROMRASTER(raster);
  if (rasExt->rt)
    RQRenderTarget::Delete(rasExt->rt);
  rasExt->rt = RQRenderTarget::Create(raster->width, raster->height,
                                      TCT_RGBA_8888_DATA, TDT_HighAcc);
  rasExt->tex = rasExt->rt ? rasExt->rt->GetTexture() : nullptr;
  return rasExt->rt ? TRUE : FALSE;
}

// #6075: the performance overlay's GPU mark of a caster pass, while it's shown
static void QueueGpuMark(RQGpuMark mark) {
  if (!renderQueue || !renderQueue->stats.Wanted())
    return;
  renderQueue->QueueCommand(rqGpuMark);
  {
    const unsigned int send = mark;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
}

extern "C" void PortShadowMapBeginCasters(RwReal *matrix, RwInt32 viewportX,
                                          RwInt32 viewportY,
                                          RwInt32 viewportSize) {
  RwCamera *camera = RwCameraGetCurrentCamera();
  RwRaster *raster = camera ? RwCameraGetRaster(camera) : nullptr;
  if (raster && viewportSize > 0) {
    RQRenderTarget::Viewport(viewportX, viewportY, viewportSize, viewportSize);
    // the square cleared white (the farthest depth) with its depth, inside
    // the scissor (whose y counts from the top); the depth written while it
    // clears (baintogl.cpp's camera clear's way)
    renderQueue->QueueCommand(rqEnableDepthWrite);
    {
      const unsigned int send = 1;
      renderQueue->QueueData(&send, sizeof(send));
    }
    renderQueue->ApplyQueued();
    RQRenderTarget::Scissor(viewportX,
                            raster->height - viewportY - viewportSize,
                            viewportSize, viewportSize);
    float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    RQRenderTarget::Clear(CC_Color | CC_Depth, white, 1.0f, 0);
    RQRenderTarget::Scissor(0, 0, 0, 0);
  }
  emu_ShadowMapCurrentMatrix(matrix);
  emu_ShadowMapSetCasters(GL_TRUE);
  QueueGpuMark(RQGM_ShadowBegin);
}

extern "C" void PortShadowMapEndCasters(void) {
  QueueGpuMark(RQGM_ShadowEnd);
  emu_ShadowMapSetCasters(GL_FALSE);
}

// #6075: the performance overlay's figures (platform/renderer_stats.h): the
// render queue's (RenderQueue.h). The main thread's are its own; the queue's
// thread's (and the GPU's, which a backend publishes from it or from Metal's
// completion handlers) are read atomically
extern "C" void PortRendererGetStats(PortRendererStats *stats) {
  memset(stats, 0, sizeof(*stats));
  if (!renderQueue) {
    stats->renderer = "?";
    return;
  }
  RQStats &rq = renderQueue->stats;
  stats->renderer = RQSelectedBackendLabel();
  stats->draws = rq.draws;
  stats->triangles = rq.triangles;
  stats->instancedDraws = rq.instancedDraws;
  stats->instances = rq.instances;
  stats->hasRenderThread = renderQueue->multiThread;
  stats->renderIdleNs = __atomic_load_n(&rq.idleNs, __ATOMIC_RELAXED);
  stats->renderSwapNs = __atomic_load_n(&rqRateSwap, __ATOMIC_RELAXED);
  stats->mainWaitNs = rq.mainWaitNs;
  stats->pipelineLookups =
      __atomic_load_n(&rq.pipelineLookups, __ATOMIC_RELAXED);
  stats->pipelineMisses = __atomic_load_n(&rq.pipelineMisses, __ATOMIC_RELAXED);
  stats->hasPipelines = stats->pipelineLookups != 0;
  stats->gpuFrames = __atomic_load_n(&rq.gpuFrames, __ATOMIC_ACQUIRE);
  stats->gpuFrameNs = __atomic_load_n(&rq.gpuFrameNs, __ATOMIC_RELAXED);
  stats->gpuShadowFrames =
      __atomic_load_n(&rq.gpuShadowFrames, __ATOMIC_ACQUIRE);
  stats->gpuShadowNs = __atomic_load_n(&rq.gpuShadowNs, __ATOMIC_RELAXED);
  // stagetimes
  stats->gpuStageFrames = __atomic_load_n(&rq.gpuStageFrames, __ATOMIC_ACQUIRE);
  for (int i = 0; i < PORT_NUM_STAGES; i++) {
    stats->renderStageNs[i] =
        __atomic_load_n(&rq.renderStageNs[i], __ATOMIC_RELAXED);
    stats->gpuStageNs[i] = __atomic_load_n(&rq.gpuStageNs[i], __ATOMIC_RELAXED);
  }
}

// stagetimes: the stage's mark, run by the queue's thread in its place among
// the draws (the backend's timestamp, RQStats::StageRun)
extern "C" unsigned long long PortRendererStageMark(int stage) {
  if (!renderQueue)
    return 0;
  if (renderQueue->stats.StagesWanted() && stage >= 0 &&
      stage < PORT_NUM_STAGES)
    QueueGpuMark((RQGpuMark)(RQGM_Stage + stage));
  return renderQueue->stats.draws;
}

extern "C" void PortRendererGetVideoMemory(unsigned long long *used,
                                           unsigned long long *total) {
  if (renderQueue)
    PortRendererVideoMemory(used, total); // the backend's (RQBackend.h)
  else
    *used = *total = 0;
}

extern "C" void PortRendererStatsWanted(int wanted) {
  if (renderQueue) {
    __atomic_store_n(&renderQueue->stats.wanted, wanted != 0, __ATOMIC_RELAXED);
    __atomic_store_n(&renderQueue->stats.stagesWanted, wanted >= 2,
                     __ATOMIC_RELAXED);
  }
}

extern "C" void PortShadowMapBeginReceivers(RwRaster *map, const RwReal *matrix,
                                            const RwReal *params,
                                            const RwReal *light,
                                            const RwReal *cascade,
                                            const RwReal *rings) {
  _rwGlRasterExt *rasExt = map ? RASTEREXTFROMRASTER(map) : nullptr;
  if (rasExt && rasExt->tex)
    emu_ShadowMapSetReceivers(rasExt->tex, matrix, params, light, cascade,
                              rings);
}

extern "C" void PortShadowMapEndReceivers(void) {
  emu_ShadowMapSetReceivers(nullptr, nullptr, nullptr, nullptr, nullptr,
                            nullptr);
}

extern "C" void PortRenderScaleBeginScene(void) {
  if (sceneOpen || !renderQueue)
    return;
  sceneOpen = true;
  renderQueue->QueueCommand(rqSceneBegin);
  {
    const float send = PortRenderScale();
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
}

// #6241: ReShade (embedded)'s points in the frame (docs/reshade.md), from Idle
// (Main.cpp): PORT_EFFECTS_DEPTH where the scene's depth is whole, before the
// post effects; PORT_EFFECTS_RUN where the scene ends, before the HUD. Queued
// only while ReShade is on (PortRendererEffectsWanted, the backend's)
extern "C" void PortRenderEffects(int point) {
  if (!renderQueue || !PortRendererEffectsWanted())
    return;
  renderQueue->QueueCommand(point == 0 ? rqEffectsDepth : rqEffects);
  renderQueue->ApplyQueued();
}

extern "C" void PortRenderScaleEndScene(void) {
  if (!sceneOpen)
    return;
  sceneOpen = false;
  renderQueue->QueueCommand(rqSceneEnd);
  renderQueue->ApplyQueued();
}

RwBool _rwOpenGLRasterShowRaster(void *raster, void *dev, RwInt32 in) {
  // F12's screenshot (#5829, src/Game/Core/Screenshot.h): the frame read before
  // Render Scale's scene ends, so that with the scene held to the frame's end
  // it's the scene's size
  if (PortScreenshotTake()) {
    renderQueue->QueueCommand(rqScreenshot);
    renderQueue->ApplyQueued();
  }
  PortRenderScaleEndScene();

  if (emu_IsAltRenderTarget()) {
    emu_SwapAltRenderTarget();
  }

  renderQueue->Finish();

  if (skipFrame == 0) {
    // PC: the swap waits for the refresh as the flip asks (#4654), or presents
    // to a mailbox (GTA_FIXES' PORT_RASTERFLIPMAILBOX, platform.h); Android's
    // ignored the flags
    PortRendererSetSwapFlags(in);
    // Display Setup > Advanced's Smooth Gradients (#5614): the backend takes it
    // at this swap
    PortRendererSetSmoothGradients(PortSmoothGradients() != 0);
    renderQueue->QueueCommand(rqSwapBuffers);
    renderQueue->ApplyQueued();
  } else {
    skipFrame--;
  }

  emu_ArraysProcessQueue(FALSE);

  if (emu_IsAltRenderTarget()) {
    emu_BindAltRenderTarget();
  } else {
    RQRenderTarget::Select(nullptr, true);
  }

  return TRUE;
}

RwInt32 _rwOpenGLGetEngineWindowHeight() { return OS_ScreenGetHeight(); }

RwInt32 _rwOpenGLGetEngineZBufferDepth() { return 16; }

RwBool _rwOpenGLSelectStencilBufferDepth(RwUInt8 depth) { return TRUE; }

RwBool _rwOpenGLGetStencilBufferDepth(RwUInt8 *depth) {
  *depth = 8;
  return TRUE;
}
