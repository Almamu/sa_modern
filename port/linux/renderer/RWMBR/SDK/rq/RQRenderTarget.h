#pragma once

#include "RQBackendNames.h"

#include <stddef.h>

#include "RQTexture.h"

class RQRenderTarget;
class RQTexture;

enum RQTargetColorType {
  TCT_RGB_565,
  TCT_RGBA_8888,
  // #6025: RGBA8 that holds data, not colour (the shadow map's packed depth):
  // never made 16-bit by Smooth Gradients (a 16-bit target, sampled, came back
  // a little off on Mesa's GL ES, and the packed depth with it), and treated
  // as TCT_RGBA_8888 everywhere else
  TCT_RGBA_8888_DATA,
};

enum RQTargetDepthType {
  TDT_None,
  TDT_LowAcc,
  TDT_HighAcc,
};

class RQRenderTarget {
public:
  static RQRenderTarget *selected;

protected:
  RQTexture *targetTexture;
  RQTargetColorType colorType;
  RQTargetDepthType depthType;
  RQRenderTarget *sharedDepth;
  RQRenderTarget(RQTargetColorType cType, RQTargetDepthType dType)
      : colorType(cType), depthType(dType), sharedDepth(nullptr) {}

public:
  unsigned int GetWidth() const { return targetTexture->GetWidth(); }
  unsigned int GetHeight() const { return targetTexture->GetHeight(); }
  RQTextureFormat GetTextureFormat() const;
  RQTexture *GetTexture() { return targetTexture; }
  bool HasDepth() const;
  RQTargetColorType GetColorType() const { return colorType; }
  RQTargetDepthType GetDepthType() const { return depthType; }
  RQRenderTarget *GetSharedDepth() const { return sharedDepth; }
  static RQRenderTarget *GetSelectedTarget() { return selected; }
  static RQRenderTarget *RQ_BACKEND_MEMBER(Create)(unsigned int width,
                                                   unsigned int height,
                                                   RQTargetColorType colorType,
                                                   RQTargetDepthType depthType);
  static RQRenderTarget *RQ_BACKEND_MEMBER(Create)(unsigned int width,
                                                   unsigned int height,
                                                   RQTargetColorType colorType,
                                                   RQRenderTarget *sharedDepth);
  static void RQ_BACKEND_MEMBER(Select)(RQRenderTarget *toSelect, bool force);
  static void Viewport(int x, int y, unsigned int width, unsigned int height);
  static void Clear(unsigned int flags, float *color, float depth, int stencil);
  // smap7 (#6025): the scissor (y from the top; an empty rectangle turns it
  // off), which Clear keeps to in every backend: the shadow map's atlas clears
  // each cascade's square alone
  static void Scissor(int x, int y, unsigned int width, unsigned int height);
  static void RQ_BACKEND_MEMBER(Delete)(RQRenderTarget *toDelete);
};
