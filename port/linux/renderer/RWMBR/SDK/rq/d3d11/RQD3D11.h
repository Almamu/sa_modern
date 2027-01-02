// PC: the render queue's Direct3D 11 backend (#6018), the Windows exes' fourth
// RWMBR renderer, beside rq/es2's GL ES 2, rq/vulkan's Vulkan and the macOS
// port's rq/metal: the same commands (RQCommands.inl), executed on the render
// queue's thread with Direct3D 11 (feature level 11_0, the 11.1 runtime of
// Windows 8 and later: constant buffers bound at an offset). Not Android's:
// the port's own, written after rq/metal (its structure, its state mappings,
// the same row order).
//
// Shaders: the ES2 builder's GLSL ES (the same feature flags) turned into
// Vulkan GLSL by rq/vulkan's translator (RQVKGLSL.cpp), whose DXBC
// tools/dxbc.py precompiles (SPIRV-Cross's HLSL, Microsoft's d3dcompiler):
// ../dx/RQDXBC.h, which also says the shaders' registers. Nothing compiles a
// shader at run time.
//
// Rows: as rq/metal's, the images keep GL's row order. The shaders flip each
// vertex's y (Direct3D's clip space has y up and its first row at the top), so
// a vertex lands on the row Vulkan's would: a render target's first row is the
// bottom one as in a GL framebuffer, viewports and scissors have GL's numbers,
// GL's counter-clockwise front faces are clockwise here, and only the swap's
// pass turns the back buffer the right way up.
#pragma once

#include <d3d11_1.h>
#include <dxgi1_5.h>

#include <string>
#include <vector>

#include "../RQBuffer.h"
#include "../RQRenderTarget.h"
#include "../RQShader.h"
#include "../RQTexture.h"
#include "../RenderQueue.h"
#include "../dx/RQDXBC.h"
#include "../vulkan/RQVKGLSL.h"

// defined in ../RenderQueue.cpp, set by rqInit
extern int RQMaxBones;

// a vector's elements, NULL if it's empty
template <typename T> inline T *D11Data(std::vector<T> &v) {
  return v.empty() ? nullptr : &v[0];
}

// COM's release, and the pointer cleared
template <typename T> inline void D11Release(T *&object) {
  if (object)
    object->Release();
  object = nullptr;
}

// a piece of one of the frame's rings (RQD3D11Device.cpp): where the data of
// the commands goes (vertices and indices in one, the uniforms in the other)
// A slice stays what was written into it until its ring is discarded (when
// it's full, the driver gives the ring a fresh buffer under the same
// pointer): a slice kept for later draws is checked with d11::SliceCurrent
struct D11Slice {
  ID3D11Buffer *buffer = nullptr;
  UINT offset = 0;
  unsigned generation = 0; // the rings' discards when it was written
};

// the vertex input slots: each attribute at its VAT_ index (0..7), the
// instance data's matrices after them (perf1, #6005: RQ_INSTANCE_LOCATION's
// four columns, a step an instance)
enum {
  D11_INSTANCE_SLOT = VAT_MAX,
  D11_TEXTURE_SLOTS = 3,
};

class D11Texture;
class D11RenderTarget;
class D11Shader;

namespace d11 {

extern ID3D11Device *device;
extern ID3D11DeviceContext1 *context;
extern D3D_FEATURE_LEVEL featureLevel;
extern bool trace;

// the geometry ring's room for size bytes (vertices, indices: aligned to 16),
// filled with data; the uniforms ring's for a constant buffer's (whole 256
// bytes, VSSetConstantBuffers1's units)
D11Slice Geometry(const void *data, UINT size);
D11Slice Constants(const void *data, UINT size);
// #6213: room for bytes of one draw's geometry (its indices, its client-side
// vertices, its constant attributes and instance matrices), its writes each
// aligned to 16 as Geometry's: the ring discarded first when they don't fit
// after its head, so none of the draw's own writes discards it and loses the
// ones before it
void GeometryReserve(UINT bytes);
// whether a slice still holds what was written into it (no ring discarded
// since)
bool SliceCurrent(const D11Slice &slice);
// the back buffer (RQD3D11Device.cpp): BackColor is what's sampled, read and
// copied from, the resolve of BackTarget's multisampled image when PC's
// Antialiasing has more than one sample (resolved before it's read: Resolve);
// BackSamples is the count draws into it rasterize with
ID3D11Texture2D *BackColor();
ID3D11ShaderResourceView *BackColorView();
ID3D11RenderTargetView *BackTarget();
ID3D11DepthStencilView *BackDepth();
unsigned BackSamples();
void ResolveBack();
void BackDrawn(); // BackColor is stale: draws went into the multisampled one
// Render Scale (#5816, docs/linux-port.md#render-scale): as rq/metal's
void SceneBegin(float scale);
void SceneEnd();
void Screenshot();
bool SceneActive();
float SceneFrameScale();
unsigned LargestTexture();
// an image's rectangle read back into pixels as RGBA8, its first row first
// (Smooth Gradients' 16-bit textures, #5614, rounded to 8 bits)
void ReadBack(ID3D11Texture2D *texture, int x, int y, unsigned width,
              unsigned height, void *pixels);
// the colour format of the back buffer and the render targets: RGBA16_UNORM
// while Smooth Gradients is on (#5614), else PC's 8 bits; and the render
// targets made again in it (RQD3D11Texture.cpp), at the swap that changes it
DXGI_FORMAT ColourFormat();
void TargetsSetFormat(DXGI_FORMAT format);
// the selected render target: NULL for the back buffer
extern D11RenderTarget *currentTarget;
// the target's views (the back buffer's for NULL) and its size
ID3D11RenderTargetView *TargetView(D11RenderTarget *target);
ID3D11DepthStencilView *TargetDepth(D11RenderTarget *target);
void TargetSize(D11RenderTarget *target, unsigned &width, unsigned &height);
void TargetScale(D11RenderTarget *target, float &x, float &y);
void RescaleTarget(D11RenderTarget *target, unsigned width, unsigned height);
// the selected target bound for drawing (OMSetRenderTargets) when it isn't
void BindTarget();
void TargetChanged();
// GL's viewport and scissor (GL's numbers: RQD3D11.h), and what glClear reads
// of the state (RQD3D11State.cpp)
void SetViewport(int x, int y, int width, int height);
void SetScissor(bool enabled, int x, int y, int width, int height);
bool ClearRect(int &x, int &y, int &width, int &height);
bool DepthWriteEnabled();
uint32_t StencilWriteMask();
unsigned ColorWriteMask();
// every state of the context bound again (the swap's pass and the backend's
// own draws change them)
void InvalidateState();
// the vertex and index buffers' slots and the topology bound again
// (RQD3D11Buffer.cpp's): part of InvalidateState
void InvalidateGeometry();
// the textures' and samplers' slots bound again (RQD3D11Texture.cpp's), too
void InvalidateTextures();
// before a draw: the shader, its uniforms, the input layout for the vertex
// formats (DXGI_FORMAT_UNKNOWN for an attribute that isn't read; constant[i]
// for one that's GL's current value), their scales (b1), the blend, depth,
// stencil and raster states, the viewport and scissor and the textures. False
// when nothing is to be drawn
bool PrepareDraw(D11Shader *shader, const DXGI_FORMAT *formats,
                 const float *scales, bool instanced);
// the textures the shader samples (RQD3D11Texture.cpp): each unit's, or black
void BindTextures(D11Shader *shader);
void TexturesInit();
// glClear's on the selected target inside the rectangle (GL's numbers): the
// views' own clear when it's the whole target and every channel is written,
// else a quad drawn with the clear shader
void Clear(bool color, bool depth, bool stencil, const float rgba[4],
           float depthValue, int stencilValue, int x, int y, int width,
           int height);
// the backend's own shaders (dxbc.py's present ones and ../dx's): a vertex
// shader of a Vulkan GLSL source (by its SPIRVKey), or a pixel shader; NULL
// (said in the log) when the table hasn't got it
ID3D11VertexShader *VertexShader(const std::string &source);
ID3D11PixelShader *PixelShader(const std::string &source);
// the frame's count, for what the GPU may still read
unsigned FrameSerial();

// #6241: ReShade (embedded, docs/reshade.md) runs on the device
// (RQD3D11Device.cpp's Open): the backend reports its objects and work to it
// (reshade_host.h), and RQD3D11Effects.cpp copies the scene's depth and runs
// the effects at the frame's points (rqEffectsDepth, rqEffects)
extern bool reshadeActive;
void EffectsDepth();
void EffectsRun();
void EffectsClose();
// the back buffer's depth texture (BackDepth's), which the effects' depth copy
// reads
ID3D11Texture2D *BackDepthTexture();
// a texture's view drawn into a target of that size, turned over (the first
// row the last), with the backend's copy shaders (RQD3D11Texture.cpp's): the
// effects' image to and from the back buffer's row order. False if they
// aren't there
bool CopyTurnedOver(ID3D11ShaderResourceView *source,
                    ID3D11RenderTargetView *target, unsigned width,
                    unsigned height);

} // namespace d11

// the main thread's side of the shader's constants, as ES2Shader's
// (es2/RQES2.h): sent with rqSelectShader when they change
struct D11VectorBinding {
  float value[4] = {1.0f, 1.0f, 1.0f, 1.0f};
  unsigned numVals = 4;
  bool isDirty = true;
};

struct D11MatrixBinding {
  float value[16] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                     0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
  bool isDirty = true;
};

// a shader (RQD3D11Shader.cpp): the ES2 builder's GLSL, as Vulkan GLSL
// (RQVKGLSL.h), its DXBC from the table, and its uniforms' block
class D11Shader : public RQShader {
public:
  // the main thread's
  D11VectorBinding vBindings[SCV_MAX];
  D11MatrixBinding mBindings[SCM_MAX];
  static float colorAttribute[4];
  static bool colorAttributeDirty;
  // PC (perf1): a binding the shader has (or may have) was made dirty since
  // the last select queued (Select, as VKShader's)
  bool anyDirty = true;
  // the render queue's
  ID3D11VertexShader *vertexShader = nullptr;
  ID3D11PixelShader *pixelShader = nullptr;
  const void *vertexCode = nullptr; // its DXBC, for the input layouts
  size_t vertexCodeSize = 0;
  std::vector<VKUniform> uniforms;
  int vectorOffsets[SCV_MAX];
  int vectorSizes[SCV_MAX];
  int matrixOffsets[SCM_MAX];
  int matrixSizes[SCM_MAX]; // 9 or 16
  int bonesOffset = -1;
  unsigned bonesCapacity = 0;
  std::vector<unsigned char> block; // the uniforms' std140 block
  bool blockDirty = true;
  D11Slice blockSlice;        // the block in the uniforms ring
  unsigned attributeMask = 0; // the VAT_ locations the vertex shader reads
  unsigned samplerMask = 0;   // the texture units the shaders sample
  unsigned flags = 0;

  D11Shader();
  virtual ~D11Shader();
  bool Build(const char *pCode, const char *vCode);
  virtual void SetVectorConstant(RQShaderVectorConstantID which,
                                 const float *val, int numVals);
  virtual void SetMatrixConstant(RQShaderMatrixConstantID which,
                                 const float *val);
  virtual void SetBonesConstant(int boneCount, const float *val);
  virtual void SetColorAttribute(const float *val);
  virtual void Select();
  static D11Shader *activeShader;
};

// GL's constant colour attribute (glVertexAttrib4fv(VAT_Color)): a disabled
// VAT_Color reads it
extern float d11ConstantColor[4];

// a texture (RQD3D11Texture.cpp)
class D11Texture : public RQTexture {
public:
  ID3D11Texture2D *texture = nullptr;
  ID3D11ShaderResourceView *view = nullptr;
  ID3D11RenderTargetView *targetView = nullptr; // a target's, or a texture
                                                // the camera's copy draws into
  DXGI_FORMAT dxgiFormat = DXGI_FORMAT_UNKNOWN;
  unsigned mips = 1;
  bool isTarget = false;
  // how the image is converted at an upload, and its sampler's state (GL's
  // texture parameters)
  int conversion = 0;
  unsigned blockBytes = 0; // a BC format's bytes a 4x4 block, else 0
  RQWrapMode wrapS = WM_Clamp, wrapT = WM_Clamp;
  RQMipMode mip = MM_None;
  RQAnisoMode aniso = AM_Normal;

  D11Texture(RQTextureFormat f, unsigned int w, unsigned int h, bool mips)
      : RQTexture(f, w, h, mips) {}
  D11Texture(RQRenderTarget *forTarget, unsigned int w, unsigned int h)
      : RQTexture(forTarget->GetColorType() == TCT_RGB_565 ? TF_RGB_565
                                                           : TF_RGBA_8888,
                  w, h, false) {
    target = forTarget;
    isTarget = true;
  }
  virtual ~D11Texture();
  void Release();
  // the main thread's: RQES2Texture.cpp's ES2Texture::UploadMip and Select
  virtual void UploadMip(unsigned int mipLevel, const void *data);
  virtual void Select(unsigned int slot);
};

class D11RenderTarget : public RQRenderTarget {
public:
  ID3D11Texture2D *depth = nullptr;
  ID3D11DepthStencilView *depthView = nullptr;
  // its images' size: the game's (its texture's), or Render Scale's (#5816)
  // for a copy of the scaled scene
  unsigned imageWidth, imageHeight;
  D11RenderTarget(unsigned int width, unsigned int height,
                  RQTargetColorType colorType, RQTargetDepthType depthType)
      : RQRenderTarget(colorType, depthType), imageWidth(width),
        imageHeight(height) {
    targetTexture = new D11Texture(this, width, height);
  }
  D11RenderTarget(unsigned int width, unsigned int height,
                  RQTargetColorType colorType, D11RenderTarget *shared)
      : RQRenderTarget(colorType, shared->GetDepthType()), imageWidth(width),
        imageHeight(height) {
    sharedDepth = shared;
    targetTexture = new D11Texture(this, width, height);
  }
  D11Texture *Texture() { return (D11Texture *)targetTexture; }
};
