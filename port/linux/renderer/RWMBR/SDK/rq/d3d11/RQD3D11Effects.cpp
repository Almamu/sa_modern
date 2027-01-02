// Not PC's (#6241): ReShade (embedded)'s effects on the Direct3D 11 backend
// (docs/reshade.md), at the frame's two points (rqEffectsDepth, rqEffects:
// Main.cpp's Idle through bawines2.cpp's PortRenderEffects), as the Vulkan
// backend's RQVKEffects.cpp:
//
// - the depth: where the scene's depth is whole, before the post effects (the
//   heat haze's alpha mask clears it), the back buffer's D24S8 depth is copied
//   (CopyResource, the same typeless family) into the effects' R24G8_TYPELESS
//   one, which the effects sample as their DEPTH through its
//   R24_UNORM_X8_TYPELESS view. A multisampled depth (PC's Antialiasing) can't
//   be copied into one sample and isn't given: the effects are told there's
//   none;
// - the effects: where the scene ends (the game's post effects and motion
//   blur in, no HUD yet), the back buffer's colour (the scene's at Render
//   Scale's size while its scene is open), resolved, is drawn turned over into
//   the effects' colour image, ReShade's runtime draws its effects on it on the
//   immediate context, and it's drawn turned over back into what the HUD draws
//   on (the multisampled image with Antialiasing).
//
// The backend's images keep GL's row order (RQD3D11.h: the first row the
// bottom one); ReShade's effects expect the first row the top one, so the
// colour is turned over (d11::CopyTurnedOver, a draw: Direct3D 11 copies
// can't flip) into the effects' image and back; the depth is copied as it is,
// which the effects are told (RESHADE_DEPTH_INPUT_IS_UPSIDE_DOWN=1 in the
// default ReShade.ini, as on Vulkan). The effects' images are ReShade's
// device's (reshade_host.h's PortReShadeD3D11EffectsImages), made again when
// the scene's size or format changes. Nothing is copied while no technique is
// on.
#if defined(GTASA_PORT_RESHADE)

#include "../../../../../reshade/reshade_host.h"
#include "RQD3D11.h"

namespace d11 {

// the effects' images for the frame, and the depth copied this frame
class D11Effects {
public:
  static PortReShadeD3D11Images ms_Images;
  static bool ms_bDepthCopied;
  static unsigned ms_nDepthFrame; // FrameSerial of the copy

  // the images for the back buffer as it is; false if ReShade can't make them
  static bool Images();
};
PortReShadeD3D11Images D11Effects::ms_Images;
bool D11Effects::ms_bDepthCopied;
unsigned D11Effects::ms_nDepthFrame;

bool D11Effects::Images() {
  ID3D11Texture2D *colour = BackColor();
  if (!colour)
    return false;
  D3D11_TEXTURE2D_DESC desc;
  colour->GetDesc(&desc);
  return PortReShadeD3D11EffectsImages(desc.Width, desc.Height,
                                       (uint32_t)desc.Format, &ms_Images);
}

void EffectsDepth() {
  if (!reshadeActive || !PortReShadeEffectsWanted())
    return;
  ID3D11Texture2D *depth = BackDepthTexture();
  if (!depth || BackSamples() > 1 || !D11Effects::Images())
    return;
  context->CopyResource((ID3D11Resource *)D11Effects::ms_Images.depth, depth);
  D11Effects::ms_bDepthCopied = true;
  D11Effects::ms_nDepthFrame = FrameSerial();
}

void EffectsRun() {
  if (!reshadeActive || !PortReShadeEffectsWanted())
    return;
  ResolveBack();
  if (!D11Effects::Images())
    return;
  D3D11_TEXTURE2D_DESC desc;
  BackColor()->GetDesc(&desc);
  // the scene turned over into the effects' image (their first row the top)
  if (!CopyTurnedOver(BackColorView(),
                      (ID3D11RenderTargetView *)D11Effects::ms_Images.colourTarget,
                      desc.Width, desc.Height))
    return;
  // the depth, if this frame's was copied
  const bool depth = D11Effects::ms_bDepthCopied &&
                     D11Effects::ms_nDepthFrame == FrameSerial();
  D11Effects::ms_bDepthCopied = false;
  PortReShadeD3D11RenderEffects(depth ? D11Effects::ms_Images.depthView
                                      : nullptr);
  // ReShade's draws bound their own state (its state block put the context's
  // bindings back; the backend's caches are stale)
  InvalidateState();
  // back into the scene, turned over again: where the HUD draws (the
  // multisampled image with Antialiasing, which is then the resolve's again)
  CopyTurnedOver((ID3D11ShaderResourceView *)D11Effects::ms_Images.colourView,
                 BackTarget(), desc.Width, desc.Height);
  BackDrawn();
  TargetChanged();
}

// at the end, before ReShade's device goes: nothing of its images is kept
void EffectsClose() { D11Effects::ms_Images = {}; }

} // namespace d11

#endif
