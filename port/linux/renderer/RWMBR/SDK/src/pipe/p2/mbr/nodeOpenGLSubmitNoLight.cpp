#include "nodeOpenGLSubmitNoLight.h"
#include "../../../../driver/mbr/barstate.h"
#include "../../../../gl2toes2/emuinternal.h"
#include "../../../../gl2toes2/emutypebuffer.h"
#include "../../../plcore/baerr.h"
#include "../../../plcore/rwdbgerr.h"
#include "../baim3d.h"
#include "../bapipe.h"

#include <string.h>

static rwIm3DPool *openGLImmPool;

static GLenum openGLPrimConvTbl[7];

// PC (perf1): a draw's vertices added to the glBegin/glEnd arrays at once:
// count of them, vertices[indices[i]] (vertices[i] without indices), their
// colours, texture coordinates if uv, positions. The same values, in the same
// order and types, as Android's calls of glColorXFn (emu_glColor4ubv),
// emu_glTexCoord2fv and emu_glVertex3fv for each vertex
// (one call per array per vertex through a function pointer, and a growth
// test in each: about 6% of a frame's CPU at Grove Street with 50 cars, most
// of it the cars' stencil shadow volumes). Called just after emu_glBegin, with
// the arrays empty
static void openGLAddVertices(const RwIm3DVertex *vertices,
                              const RwImVertexIndex *indices, RwUInt32 count,
                              RwBool uv) {
  GLubyte *colours =
      GetImmediateColorArray()->Reserve<unsigned char, VAF_UByte, 4>(
          (int)count);
  GLfloat *uvs =
      uv ? GetImmediateTexCoordArray()->Reserve<float, VAF_Float, 2>((int)count)
         : nullptr;
  GLfloat *positions =
      GetImmediateVertexArray()->Reserve<float, VAF_Float, 3>((int)count);

  for (RwUInt32 i = 0; i < count; i++) {
    const RwIm3DVertex *vert = &vertices[indices ? indices[i] : i];
    // PC: the vertices are PC's RwIm3DVertex (RxObjSpace3DVertex: objVertex,
    // objNormal, a D3DCOLOR, u, v), whose colour is B, G, R, A in memory where
    // RWMBR's RwRGBA is R, G, B, A: red and blue swapped (was glColorXFn,
    // openGLColorFromD3D)
    const GLubyte *colour = (const GLubyte *)&vert->color;

    colours[0] = colour[2];
    colours[1] = colour[1];
    colours[2] = colour[0];
    colours[3] = colour[3];
    colours += 4;
    if (uvs) {
      uvs[0] = vert->u;
      uvs[1] = vert->v;
      uvs += 2;
    }
    positions[0] = vert->objVertex.x;
    positions[1] = vert->objVertex.y;
    positions[2] = vert->objVertex.z;
    positions += 3;
  }
}

static RwBool openGLImmInstanceNode(RxPipelineNodeInstance *self,
                                    const RxPipelineNodeParam *params);
static RwBool openGLSubmitNoLightNodeInit(RxNodeDefinition *self);
static RwBool openGLSubmitNoLightNode(RxPipelineNodeInstance *self,
                                      const RxPipelineNodeParam *params);

RxNodeDefinition *RxNodeDefinitionGetOpenGLImmInstance() {
  static RwChar openglImmInstance_csl[] = "OpenGLImmInstance.csl";

  static RxNodeDefinition nodeOpenGLImmInstanceCSL = {
      openglImmInstance_csl,
      {openGLImmInstanceNode, nullptr, nullptr, nullptr, nullptr, nullptr,
       nullptr},
      {0, nullptr, nullptr, 0, nullptr},
      0,
      rxNODEDEFCONST,
      0,
  };

  return &nodeOpenGLImmInstanceCSL;
}

RxNodeDefinition *RxNodeDefinitionGetOpenGLSubmitNoLight() {
  static RwChar openglSubmitNoLight_csl[] = "OpenGLSubmitNoLight.csl";

  static RxNodeDefinition nodeOpenGLSubmitNoLight = {
      openglSubmitNoLight_csl,
      {openGLSubmitNoLightNode, openGLSubmitNoLightNodeInit, nullptr, nullptr,
       nullptr, nullptr, nullptr},
      {0, nullptr, nullptr, 0, nullptr},
      0,
      rxNODEDEFCONST,
      0,
  };

  return &nodeOpenGLSubmitNoLight;
}

static RwBool openGLImmInstanceNode(RxPipelineNodeInstance *self,
                                    const RxPipelineNodeParam *params) {
  openGLImmPool = (rwIm3DPool *)RxPipelineNodeParamGetData(params);

  return TRUE;
}

static RwBool openGLSubmitNoLightNodeInit(RxNodeDefinition *self) {
  memset(openGLPrimConvTbl, 0, sizeof(openGLPrimConvTbl));

  openGLPrimConvTbl[rwPRIMTYPELINELIST] = GL_LINES;
  openGLPrimConvTbl[rwPRIMTYPEPOLYLINE] = GL_LINE_STRIP;
  openGLPrimConvTbl[rwPRIMTYPETRILIST] = GL_TRIANGLES;
  openGLPrimConvTbl[rwPRIMTYPETRISTRIP] = GL_TRIANGLE_STRIP;
  openGLPrimConvTbl[rwPRIMTYPETRIFAN] = GL_TRIANGLE_FAN;

  return TRUE;
}

static RwBool openGLSubmitNoLightNode(RxPipelineNodeInstance *self,
                                      const RxPipelineNodeParam *params) {
  const _rwIm3DPoolStash *stash;
  RwIm3DVertex *vertices;
  RwBool popModelMatrix;

  popModelMatrix = FALSE;

  stash = &openGLImmPool->stash;

  vertices = (RwIm3DVertex *)openGLImmPool->elements;

  // PC: D3D9's Im3D submit (nodeD3D9SubmitNoLight.c's rxD3D9SubmitNode) turns
  // vertex alpha blending on for every draw whose transform wasn't flagged
  // rwIM3D_ALLOPAQUE, off for one that was, and leaves it so, whatever
  // rwRENDERSTATEVERTEXALPHAENABLE the caller had set. Android's kept the
  // caller's state, so CMirrors::RenderMirrorBuffer's quad on SubUrban's mirror
  // (vertex alpha off, SRCBLEND ZERO and DESTBLEND ONE, drawn only for the
  // mirror's depth) painted the mirror's buffer over the reflection, which PC's
  // blend leaves untouched
  _rwOpenGLSetRenderState(rwRENDERSTATEVERTEXALPHAENABLE,
                          (stash->flags & rwIM3D_ALLOPAQUE) ? (void *)FALSE
                                                            : (void *)TRUE);

  emu_glMatrixMode(GL_MODELVIEW);

  if (stash->ltm != nullptr) {
    popModelMatrix = !(stash->ltm->flags & rwMATRIXINTERNALIDENTITY);

    if (popModelMatrix) {
      emu_glPushAndLoadMatrix((float *)stash->ltm);
    }
  }

  // Android's loops per primitive type (a call per array per vertex, below
  // openGLAddVertices), with their RwUInt16 counts: a strip, fan or polyline
  // takes every vertex, a list whole triangles or lines
  emu_glBegin(openGLPrimConvTbl[stash->primType]);
  {
    RwUInt32 total = stash->indices != nullptr ? stash->numIndices
                                               : openGLImmPool->numElements;
    RwUInt32 count = 0;

    switch (stash->primType) {
    case rwPRIMTYPEPOLYLINE:
    case rwPRIMTYPETRISTRIP:
    case rwPRIMTYPETRIFAN:
      count = (RwUInt16)total;
      break;
    case rwPRIMTYPETRILIST:
      count = (RwUInt32)(RwUInt16)(total / 3) * 3;
      break;
    case rwPRIMTYPELINELIST:
      count = (RwUInt32)(RwUInt16)(total / 2) * 2;
      break;
    default:
      RWERROR((E_RX_INVALIDPRIMTYPE));
      break;
    }
    if (count > 0)
      openGLAddVertices(vertices, stash->indices, count,
                        (stash->flags & rwIM3D_VERTEXUV) != 0);
  }

  emu_glEnd();

  if (popModelMatrix) {
    emu_glPopMatrix();
  }

  return TRUE;
}
