// Not PC's (#6241): ReShade (embedded)'s effects on the Direct3D 12 backend
// (docs/reshade.md), at the frame's two points (rqEffectsDepth, rqEffects:
// Main.cpp's Idle through bawines2.cpp's PortRenderEffects), as the Vulkan
// backend's RQVKEffects.cpp and Direct3D 11's RQD3D11Effects.cpp, in the
// frame's command list:
//
// - the depth: where the scene's depth is whole, before the post effects (the
//   heat haze's alpha mask clears it), the back buffer's D24S8 depth is copied
//   (CopyResource, the same typeless family) into the effects'
//   R24G8_TYPELESS one, which the effects sample as their DEPTH. A
//   multisampled depth (PC's Antialiasing) can't be copied into one sample
//   and isn't given: the effects are told there's none;
// - the effects: where the scene ends (the game's post effects and motion
//   blur in, no HUD yet), the back buffer's colour (the scene's at Render
//   Scale's size while its scene is open), resolved, is drawn turned over into
//   the effects' colour image, ReShade's runtime records its effects, and it's
//   drawn turned over back into what the HUD draws on (the multisampled image
//   with Antialiasing). ReShade binds its own descriptor heaps and root
//   signatures: the backend's are bound again after.
//
// The backend's images keep GL's row order (RQD3D12.h: the first row the
// bottom one); ReShade's effects expect the first row the top one, so the
// colour is turned over (d12::CopyTurnedOver, a draw) into the effects' image
// and back; the depth is copied as it is, which the effects are told
// (RESHADE_DEPTH_INPUT_IS_UPSIDE_DOWN=1 in the default ReShade.ini, as on
// Vulkan). The effects' images are ReShade's device's (reshade_host.h's
// PortReShadeD3D12EffectsImages), their states tracked here as the backend's
// own (the colour's given and left in RENDER_TARGET, the depth's in the shader
// resource states). Nothing is copied while no technique is on.
#if defined(GTASA_PORT_RESHADE)

#include "../../../../../reshade/reshade_host.h"
#include "RQD3D12.h"

namespace d12 {

// the effects' images, as the backend tracks its own resources (their states,
// and the colour's view in the shader-visible heap, which the copy back
// samples), and the depth copied this frame
class D12Effects {
public:
  static D12Resource ms_Colour, ms_Depth;
  static D3D12_CPU_DESCRIPTOR_HANDLE ms_ColourTarget;
  static bool ms_bDepthCopied;
  static unsigned ms_nDepthFrame; // d12FrameSerial of the copy

  // the images for the back buffer as it is; false if ReShade can't make them
  static bool Images();
  static void Forget();
};
D12Resource D12Effects::ms_Colour, D12Effects::ms_Depth;
D3D12_CPU_DESCRIPTOR_HANDLE D12Effects::ms_ColourTarget;
bool D12Effects::ms_bDepthCopied;
unsigned D12Effects::ms_nDepthFrame;

void D12Effects::Forget() {
  FreeDescriptor(HEAP_SRV, ms_Colour.srv);
  ms_Colour = D12Resource();
  ms_Depth = D12Resource();
  ms_ColourTarget = D3D12_CPU_DESCRIPTOR_HANDLE();
  ms_bDepthCopied = false;
}

bool D12Effects::Images() {
  D12Resource *colour = BackColor();
  if (!colour->resource)
    return false;
  PortReShadeD3D12Images images;
  if (!PortReShadeD3D12EffectsImages(colour->width, colour->height,
                                     (uint32_t)colour->format, &images))
    return false;
  if (images.colour != ms_Colour.resource) {
    // ReShade made them again (a new size or format): their states as it
    // gives them, and the colour's view for the copy back
    Forget();
    ms_Colour.resource = (ID3D12Resource *)images.colour;
    ms_Colour.state = D3D12_RESOURCE_STATE_RENDER_TARGET;
    ms_Colour.format = colour->format;
    ms_Colour.width = colour->width;
    ms_Colour.height = colour->height;
    ms_Colour.srv = AllocateDescriptor(HEAP_SRV);
    D3D12_SHADER_RESOURCE_VIEW_DESC view = {};
    view.Format = colour->format; // the typeless image's own
    view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    view.Texture2D.MipLevels = 1;
    device->CreateShaderResourceView(ms_Colour.resource, &view,
                                     CpuDescriptor(HEAP_SRV, ms_Colour.srv));
    ms_Depth.resource = (ID3D12Resource *)images.depth;
    ms_Depth.state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE |
                     D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    ms_Depth.format = DXGI_FORMAT_R24G8_TYPELESS;
    ms_Depth.width = colour->width;
    ms_Depth.height = colour->height;
  }
  ms_ColourTarget.ptr = (SIZE_T)images.colourTarget;
  return true;
}

void EffectsDepth() {
  if (!reshadeActive || !PortReShadeEffectsWanted())
    return;
  D12Resource *depth = BackDepth();
  if (!depth->resource || depth->samples > 1 || !D12Effects::Images())
    return;
  Transition(*depth, D3D12_RESOURCE_STATE_COPY_SOURCE);
  Transition(D12Effects::ms_Depth, D3D12_RESOURCE_STATE_COPY_DEST);
  FlushBarriers();
  Cmd()->CopyResource(D12Effects::ms_Depth.resource, depth->resource);
  Transition(D12Effects::ms_Depth,
             D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE |
                 D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
  FlushBarriers();
  D12Effects::ms_bDepthCopied = true;
  D12Effects::ms_nDepthFrame = d12FrameSerial;
  // the scene's depth back as the rest of the frame draws with it
  TargetChanged();
}

void EffectsRun() {
  if (!reshadeActive || !PortReShadeEffectsWanted())
    return;
  ResolveBack();
  if (!D12Effects::Images())
    return;
  // the scene turned over into the effects' image (their first row the top),
  // which is left in RENDER_TARGET, as ReShade takes it
  if (!CopyTurnedOver(*BackColor(), D12Effects::ms_Colour,
                      D12Effects::ms_ColourTarget))
    return;
  FlushBarriers();
  // the depth, if this frame's was copied
  const bool depth = D12Effects::ms_bDepthCopied &&
                     D12Effects::ms_nDepthFrame == d12FrameSerial;
  D12Effects::ms_bDepthCopied = false;
  PortReShadeD3D12RenderEffects(Cmd(), depth);
  // ReShade's heaps and root signature were bound: the backend's again
  ID3D12DescriptorHeap *heaps[2] = {ShaderHeap(HEAP_SRV),
                                    ShaderHeap(HEAP_SAMPLER)};
  Cmd()->SetDescriptorHeaps(2, heaps);
  InvalidateState();
  // back into the scene, turned over again: where the HUD draws (the
  // multisampled image with Antialiasing, which is then the resolve's again)
  D12Resource *draw = BackDraw();
  CopyTurnedOver(D12Effects::ms_Colour, *draw,
                 CpuDescriptor(HEAP_RTV, draw->rtv));
  BackDrawn();
  // the effects' image as ReShade takes it, for the next frame
  Transition(D12Effects::ms_Colour, D3D12_RESOURCE_STATE_RENDER_TARGET);
  FlushBarriers();
  TargetChanged();
}

// at the end, before ReShade's device goes: nothing of its images is kept
void EffectsClose() { D12Effects::Forget(); }

} // namespace d12

#endif
