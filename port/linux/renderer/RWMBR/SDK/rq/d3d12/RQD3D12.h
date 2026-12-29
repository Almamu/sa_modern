// PC: the render queue's Direct3D 12 backend (#6019), beside rq/vulkan's
// Vulkan one: the same commands (RQCommands.inl), run on the render queue's
// thread with Direct3D 12 on the Windows exes' window (feature level 11_0 or
// later; d3d12.dll and dxgi.dll loaded at run time, so the exe starts where
// they aren't). Not Android's: the port's own, selected as Renderer=d3d12.
//
// It is built as rq/vulkan is, and keeps Vulkan's rules where D3D12 lets it:
// images in GL's row order (nothing is flipped as it's drawn: the shaders flip
// each vertex's y, so a render target's first row is the bottom one as in a GL
// framebuffer and viewports and scissors keep GL's numbers), two frames in
// flight, each with its own command allocators and ring of upload memory, and
// what's destroyed kept until the frame that used it has finished on the GPU.
// Only the swap turns the back buffer the right way up.
//
// The resources' states are tracked by the backend (Transition), with the
// barriers queued and recorded together before the next draw, copy or clear
// (FlushBarriers): the legacy barriers, which every Direct3D 12 driver has.
#pragma once

#include <d3d12.h>
#include <dxgi1_6.h>

#include <stdint.h>

#include <vector>

#include "../RQBuffer.h"
#include "../RQRenderTarget.h"
#include "../RQShader.h"
#include "../RQTexture.h"
#include "../RenderQueue.h"

// defined in ../RenderQueue.cpp, set by rqInit
extern int RQMaxBones;

class D12RenderTarget;

// a texture, render target or buffer and what the backend tracks of it
struct D12Resource {
  ID3D12Resource *resource = nullptr;
  D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON;
  DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
  unsigned width = 0, height = 0, mips = 1, samples = 1;
  // its views, where it has them: a slot of the shader-visible heap (its
  // shader resource view, ~0u none), and of the CPU heaps (its render target
  // or depth view)
  unsigned srv = ~0u;
  unsigned rtv = ~0u, dsv = ~0u;
};

// a slice of the frame's ring: where data for this frame's commands goes
// (uniforms, vertices and indices from the CPU, uploads)
struct D12Slice {
  ID3D12Resource *buffer;
  UINT64 offset;
  D3D12_GPU_VIRTUAL_ADDRESS gpu;
  void *mapped;
};

namespace d12 {

extern ID3D12Device *device;
extern ID3D12CommandQueue *queue;
extern IDXGIFactory2 *factory;
extern DXGI_ADAPTER_DESC1 adapterDesc;
extern char adapterName[128];
extern D3D_FEATURE_LEVEL featureLevel;
// the GPU's memory is the host's (an integrated GPU:
// D3D12_FEATURE_ARCHITECTURE's UMA), and cache-coherently so
extern bool uma, cacheCoherentUma;

// the frame's command list, begun when the first command needs it
ID3D12GraphicsCommandList *Cmd();
// the resource into a state, its barrier queued for the next FlushBarriers
void Transition(D12Resource &resource, D3D12_RESOURCE_STATES state);
// the queued barriers recorded, before a draw, a copy or a clear
void FlushBarriers();
// the data of this frame's commands (alignment a power of two)
D12Slice Allocate(UINT64 size, UINT64 alignment);
// run once the frame that's recording has finished on the GPU: a copy of the
// function (a lambda)
struct DeferredBase {
  virtual ~DeferredBase() {}
  virtual void Run() = 0;
};
template <typename Function> struct Deferred : DeferredBase {
  Function function;
  explicit Deferred(const Function &f) : function(f) {}
  void Run() override { function(); }
};
void DeferRun(DeferredBase *deferred);
template <typename Function> void Defer(const Function &destroy) {
  DeferRun(new Deferred<Function>(destroy));
}
// the resource released once the frames that may use it are done
void Release(ID3D12Resource *resource);
// submits what's recorded and waits for it (a read-back); recording goes on
// after it
void SubmitAndWait();

// the descriptor heaps: the shader-visible one for the textures' views (a slot
// each, for the texture's life), the shader-visible samplers, and the CPU-only
// heaps of the render target and depth views. A slot freed is reused once the
// frames that may use it are done
enum HeapKind { HEAP_SRV, HEAP_SAMPLER, HEAP_RTV, HEAP_DSV, HEAP_COUNT };
unsigned AllocateDescriptor(HeapKind kind);
void FreeDescriptor(HeapKind kind, unsigned slot); // deferred
D3D12_CPU_DESCRIPTOR_HANDLE CpuDescriptor(HeapKind kind, unsigned slot);
D3D12_GPU_DESCRIPTOR_HANDLE GpuDescriptor(HeapKind kind, unsigned slot);
ID3D12DescriptorHeap *ShaderHeap(HeapKind kind);

// a committed texture or render target (with its views made by the caller),
// or false
bool CreateTexture(D12Resource &resource, unsigned width, unsigned height,
                   unsigned mips, DXGI_FORMAT format,
                   D3D12_RESOURCE_FLAGS flags, unsigned samples = 1,
                   const D3D12_CLEAR_VALUE *clear = nullptr);
void DestroyResource(D12Resource &resource); // deferred

// the back buffer (RQD3D12Device.cpp), as rq/vulkan's: the game's video mode
// in colour, depth and stencil (PC's D24S8)
D12Resource *BackColor();
D12Resource *BackDepth();
// what the draws into the back buffer go to: the multisampled back buffer with
// PC's Antialiasing (then unresolved), else BackColor; and BackColor brought
// up to date with it, which whatever reads the back buffer calls first
D12Resource *BackDraw();
void BackDrawn(); // a draw or clear into it: its resolve is stale
void ResolveBack();
// the selected render target: NULL for the back buffer
extern D12RenderTarget *currentTarget;
D12Resource *TargetColor(D12RenderTarget *target);
D12Resource *TargetDepth(D12RenderTarget *target);
void TargetSize(D12RenderTarget *target, unsigned &width, unsigned &height);
// the selected target's views bound for the draws and clears after it, its
// resources in their states for it
void BindTarget();
// the target changed: bound again at the next draw or clear
void TargetChanged();

// GL's viewport and scissor (GL's numbers), and what glClear reads of the
// state (RQD3D12State.cpp)
void SetViewport(int x, int y, int width, int height);
void SetScissor(bool enabled, int x, int y, int width, int height);
bool ClearRect(int &x, int &y, int &width, int &height);
bool DepthWriteEnabled();
uint32_t StencilWriteMask();
// the pipeline states on disk (RQD3D12State.cpp): loaded as the device opens,
// saved when they've grown (at most every 300 frames, or forced)
void PipelineCacheInit();
void PipelineCacheSave(int frame, bool force);
// a new command list: the state set on it again at the next draw
void InvalidateState();

// a rectangle of an RGBA8 resource read back into pixels (rows of width * 4
// bytes), its first row first; the GPU waited for
void ReadBack(D12Resource &image, unsigned x, unsigned y, unsigned width,
              unsigned height, void *pixels);

// a pass of two of RQVKGLSL.h's shader sources (the swap's, the camera's
// copy) into one target of that format with no depth, blending nothing, with
// the root signature; NULL if the table lacks them
ID3D12PipelineState *UtilityPipeline(const char *vertexSource,
                                     const char *pixelSource,
                                     DXGI_FORMAT format, UINT8 writeMask);

// F12's screenshot (#5829): the back buffer through the swap's pass, to the
// screenshot's writer
void Screenshot();

// the samplers' slots of the passes: nearest and bilinear, clamped
unsigned NearestSampler();
unsigned LinearSampler();

// the swap (RQD3D12Device.cpp)
void Present();
const char *ResultText(HRESULT result);

// the root signature every pipeline state is made with (RQD3D12State.cpp):
// the shared shader layout's (#6018: tools/dxbc.py), parameter 0 the uniforms'
// block (b0, a root constant buffer view in the frame's ring), 1 the vertex
// attributes' scales (b1, root constants: an integer attribute read through a
// normalized format, then scaled back), 2-4 the texture slots' views (t1-t3)
// and 5-7 their samplers (s1-s3), a descriptor table of one each
enum {
  ROOT_UNIFORMS,
  ROOT_SCALES,
  ROOT_TEXTURES,
  ROOT_SAMPLERS = ROOT_TEXTURES + 3,
  ROOT_COUNT = ROOT_SAMPLERS + 3,
};
// RQAttribScale's floats: one for each vertex input location (the VAT_
// attributes and the instance matrices' four columns)
const unsigned SCALE_COUNT = 12;
extern ID3D12RootSignature *rootSignature;
bool MakeRootSignature();
// d3d12.dll's D3D12SerializeRootSignature (RQD3D12Device.cpp)
extern PFN_D3D12_SERIALIZE_ROOT_SIGNATURE serializeRootSignature;
// a shader stage's SM 5.0 bytecode in the Direct3D backends' table, by its
// SPIR-V's key (RQD3D12Shader.cpp), or false
bool ShaderBytecode(uint64_t key, const void *&code, size_t &size);

// the textures the draws sample (RQD3D12Texture.cpp): in their state for it,
// and the views and samplers of the slots (a black texture's for an empty one)
void PrepareTextures(unsigned samplerMask);
D3D12_GPU_DESCRIPTOR_HANDLE TextureView(unsigned slot);
D3D12_GPU_DESCRIPTOR_HANDLE TextureSampler(unsigned slot);
void TexturesInit();

// $GTASA_PORT_D3D12_STATS: a line a frame on stderr with the frame's time and
// these counters
struct Stats {
  unsigned draws;
  unsigned barriers;
  unsigned pipelines;
  unsigned long long ringBytes;
};
extern Stats stats;
extern bool statsEnabled;

} // namespace d12

class D12Shader;

namespace d12 {
// before a draw (RQD3D12State.cpp): the pipeline state for the shader, the
// input layout (each VAT_ location's format, DXGI_FORMAT_UNKNOWN for none; the
// instance matrices when instanced) and the topology type, bound with the root
// arguments and the dynamic state; false if it can't be drawn
bool PrepareDraw(D12Shader *shader, D3D12_PRIMITIVE_TOPOLOGY_TYPE type,
                 const DXGI_FORMAT *formats, bool instanced,
                 const float *scales);
// the topology on the command list, when it isn't already
void SetTopology(D3D12_PRIMITIVE_TOPOLOGY topology);
} // namespace d12

// a shader (RQD3D12Shader.cpp): the ES2 builder's GLSL as Vulkan GLSL
// (rq/vulkan/RQVKGLSL.cpp), its stages' bytecode from the shared table under
// their SPIR-V keys, and its uniforms' std140 block, which is the HLSL's b0
// (SPIRV-Cross keeps the block's offsets)
class D12Shader : public RQShader {
public:
  struct VectorBinding {
    float value[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    unsigned numVals = 4;
    bool isDirty = true;
  };
  struct MatrixBinding {
    float value[16] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                       0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
    bool isDirty = true;
  };
  // the main thread's
  VectorBinding vBindings[SCV_MAX];
  MatrixBinding mBindings[SCM_MAX];
  bool anyDirty = true;
  static float colorAttribute[4];
  static bool colorAttributeDirty;
  // the render queue's
  D3D12_SHADER_BYTECODE vertex = {}, pixel = {};
  unsigned id = 0; // the pipeline states' key
  int vectorOffsets[SCV_MAX];
  int vectorSizes[SCV_MAX];
  int matrixOffsets[SCM_MAX];
  int matrixSizes[SCM_MAX]; // 9 or 16
  int bonesOffset = -1;
  unsigned bonesCapacity = 0;
  std::vector<unsigned char> block; // the uniforms' std140 block
  bool blockDirty = true;
  D3D12_GPU_VIRTUAL_ADDRESS blockAddress = 0;
  unsigned blockFrame = ~0u;
  unsigned attributeMask = 0; // the input locations the vertex shader reads
  unsigned samplerMask = 0;   // the texture slots the pixel shader samples
  unsigned flags = 0;

  D12Shader();
  ~D12Shader() override;
  bool Build(const char *pCode, const char *vCode);
  void SetVectorConstant(RQShaderVectorConstantID id, const float *val,
                         int numVals) override;
  void SetMatrixConstant(RQShaderMatrixConstantID id,
                         const float *val) override;
  void SetBonesConstant(int boneCount, const float *val) override;
  void SetColorAttribute(const float *val) override;
  void Select() override;
  static D12Shader *activeShader;
};

// GL's constant colour attribute (glVertexAttrib4fv(VAT_Color)): a disabled
// VAT_Color reads it
extern float d12ConstantColor[4];

// the frame's counter (RQD3D12Device.cpp), for what's valid within one frame's
// ring
extern unsigned d12FrameSerial;
