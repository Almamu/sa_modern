// Not PC's (#6241): ReShade (embedded)'s effects on the Vulkan backend
// (docs/reshade.md), at the frame's two points (rqEffectsDepth, rqEffects:
// Main.cpp's Idle through bawines2.cpp's PortRenderEffects):
//
// - the depth: where the scene's depth is whole, before the post effects (the
//   heat haze's alpha mask clears it), the back buffer's depth is copied into
//   the effects' depth image (one sample: a multisampled one resolved first,
//   its first sample), which the effects sample as their DEPTH;
// - the effects: where the scene ends (the game's post effects and motion
//   blur in, no HUD yet), the back buffer's colour (the scene's at Render
//   Scale's size while its scene is open) is copied into the effects' colour
//   image, ReShade's runtime draws its effects on it in the frame's command
//   buffer, and it's copied back; a multisampled back buffer takes it back too
//   (RestoreMultisampled), so the HUD draws over the effects.
//
// The backend's images keep GL's row order (RQVK.h: the first row the bottom
// one); ReShade's effects expect the first row the top one, as Direct3D's and
// Vulkan's usual images are, so the colour is turned over (a blit) into the
// effects' image and back; the depth is copied as it is, which the effects are
// told (RESHADE_DEPTH_INPUT_IS_UPSIDE_DOWN=1 in the default ReShade.ini). The
// effects' images are ReShade's device's (reshade_host.h's
// PortReShadeVulkanEffectsImages), remade when the scene's size or a format
// changes. Nothing is copied while no technique is on.
#if defined(GTASA_PORT_RESHADE)

#include "../../../../../reshade/reshade_host.h"
#include "RQVK.h"

namespace vk {

// the effects' state for the frame: the images ReShade made, the depth copied
// this frame (its view given to the effects then), and the resolve a
// multisampled depth goes through
class VKEffects {
public:
  static VkImage ms_Colour, ms_Depth;
  static uint64_t ms_nDepthView;
  static bool ms_bDepthCopied;
  static unsigned ms_nDepthFrame; // vkFrameSerial of the copy
  static VKImage ms_DepthResolve;

  // the images for the back buffer as it is; false if ReShade can't make them
  static bool Images();
  // a barrier of one of ReShade's images (not a VKImage: its layout is what
  // ReShade made it in and what the effects leave it in)
  static void Barrier(VkImage image, VkImageAspectFlags aspect,
                      VkImageLayout from, VkImageLayout to,
                      VkPipelineStageFlags srcStages, VkAccessFlags srcAccess,
                      VkPipelineStageFlags dstStages, VkAccessFlags dstAccess);
};
VkImage VKEffects::ms_Colour, VKEffects::ms_Depth;
uint64_t VKEffects::ms_nDepthView;
bool VKEffects::ms_bDepthCopied;
unsigned VKEffects::ms_nDepthFrame;
VKImage VKEffects::ms_DepthResolve;

bool VKEffects::Images() {
  const VKImage &colour = *BackColor();
  uint64_t colourImage = 0, depthImage = 0, depthView = 0;
  if (!PortReShadeVulkanEffectsImages(colour.width, colour.height,
                                      colour.format, depthFormat, &colourImage,
                                      &depthImage, &depthView))
    return false;
  ms_Colour = FromBits<VkImage>(colourImage);
  ms_Depth = FromBits<VkImage>(depthImage);
  ms_nDepthView = depthView;
  return true;
}

void VKEffects::Barrier(VkImage image, VkImageAspectFlags aspect,
                        VkImageLayout from, VkImageLayout to,
                        VkPipelineStageFlags srcStages, VkAccessFlags srcAccess,
                        VkPipelineStageFlags dstStages,
                        VkAccessFlags dstAccess) {
  VkImageMemoryBarrier barrier = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  barrier.srcAccessMask = srcAccess;
  barrier.dstAccessMask = dstAccess;
  barrier.oldLayout = from;
  barrier.newLayout = to;
  barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex =
      VK_QUEUE_FAMILY_IGNORED;
  barrier.image = image;
  barrier.subresourceRange.aspectMask = aspect;
  barrier.subresourceRange.levelCount = 1;
  barrier.subresourceRange.layerCount = 1;
  vkCmdPipelineBarrier(Cmd(), srcStages, dstStages, 0, 0, nullptr, 0, nullptr,
                       1, &barrier);
}

void EffectsDepth() {
  if (!reshadeActive || !PortReShadeVulkanEffectsWanted())
    return;
  VKImage *depth = BackDepth();
  if (!depth->image || !VKEffects::Images())
    return;
  Cmd();
  EndRendering();
  VKImage *source = depth;
  if (BackSamples() > VK_SAMPLE_COUNT_1_BIT) {
    // a multisampled depth: its first sample (the one the colour's resolve
    // doesn't average, but near enough) resolved into an image of one sample,
    // by a rendering with nothing drawn (Vulkan 1.2's depth resolve)
    VKImage &resolve = VKEffects::ms_DepthResolve;
    if (resolve.image &&
        (resolve.width != depth->width || resolve.height != depth->height ||
         resolve.format != depth->format))
      DestroyImage(resolve);
    if (!resolve.image)
      CreateImage(resolve, depth->width, depth->height, 1, depth->format,
                  VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                  VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT);
    Transition(resolve, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
    VkRenderingAttachmentInfo attachment = {
        VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    attachment.imageView = depth->view;
    attachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    attachment.resolveMode = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
    attachment.resolveImageView = resolve.view;
    attachment.resolveImageLayout =
        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    attachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo info = {VK_STRUCTURE_TYPE_RENDERING_INFO};
    info.renderArea.extent.width = depth->width;
    info.renderArea.extent.height = depth->height;
    info.layerCount = 1;
    info.pDepthAttachment = &attachment;
    info.pStencilAttachment = &attachment;
    vkCmdBeginRendering(Cmd(), &info);
    vkCmdEndRendering(Cmd());
    source = &resolve;
  }
  // the depth into the effects' image as it is, upside down (RQVK.h's row
  // order): the default ReShade.ini says so to the effects
  // (RESHADE_DEPTH_INPUT_IS_UPSIDE_DOWN=1). Turning it over row by row cost
  // about 2.5 ms a frame on RADV (a draw for each row's copy). Its barriers
  // name both its aspects, as a depth and stencil format's must
  const VkImageAspectFlags depthAspects =
      VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
  const VkImageLayout sourceLayout = source->layout;
  Transition(*source, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  VKEffects::Barrier(VKEffects::ms_Depth, depthAspects,
                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0,
                     VK_PIPELINE_STAGE_TRANSFER_BIT,
                     VK_ACCESS_TRANSFER_WRITE_BIT);
  VkImageCopy copy = {};
  copy.srcSubresource.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
  copy.srcSubresource.layerCount = 1;
  copy.dstSubresource = copy.srcSubresource;
  copy.extent.width = source->width;
  copy.extent.height = source->height;
  copy.extent.depth = 1;
  vkCmdCopyImage(Cmd(), source->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                 VKEffects::ms_Depth, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                 &copy);
  VKEffects::Barrier(
      VKEffects::ms_Depth, depthAspects, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT,
      VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
      VK_ACCESS_SHADER_READ_BIT);
  // the scene's depth back as the rest of the frame draws with it
  Transition(*source, sourceLayout == VK_IMAGE_LAYOUT_UNDEFINED
                          ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
                          : sourceLayout);
  VKEffects::ms_bDepthCopied = true;
  VKEffects::ms_nDepthFrame = vkFrameSerial;
  TargetChanged();
}

void EffectsRun() {
  if (!reshadeActive || !PortReShadeVulkanEffectsWanted())
    return;
  Cmd();
  EndRendering();
  ResolveBack();
  if (!VKEffects::Images())
    return;
  VKImage &colour = *BackColor();
  const int32_t width = (int32_t)colour.width, height = (int32_t)colour.height;
  // the scene's drawing (or its resolve) before it's copied
  Barrier(VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
              VK_PIPELINE_STAGE_TRANSFER_BIT,
          VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT,
          VK_PIPELINE_STAGE_TRANSFER_BIT,
          VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT);
  VKEffects::Barrier(VKEffects::ms_Colour, VK_IMAGE_ASPECT_COLOR_BIT,
                     VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                     VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                     VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                     VK_PIPELINE_STAGE_TRANSFER_BIT,
                     VK_ACCESS_TRANSFER_WRITE_BIT);
  // turned over (RQVK.h's row order): the effects' first row the top one
  VkImageBlit flip = {};
  flip.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  flip.srcSubresource.layerCount = 1;
  flip.dstSubresource = flip.srcSubresource;
  flip.srcOffsets[1] = {width, height, 1};
  flip.dstOffsets[0] = {0, height, 0};
  flip.dstOffsets[1] = {width, 0, 1};
  vkCmdBlitImage(Cmd(), colour.image, VK_IMAGE_LAYOUT_GENERAL,
                 VKEffects::ms_Colour, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                 &flip, VK_FILTER_NEAREST);
  VKEffects::Barrier(
      VKEffects::ms_Colour, VK_IMAGE_ASPECT_COLOR_BIT,
      VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT,
      VK_ACCESS_TRANSFER_WRITE_BIT,
      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
          VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
          VK_PIPELINE_STAGE_TRANSFER_BIT,
      VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
          VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT |
          VK_ACCESS_TRANSFER_READ_BIT);
  // the depth, if this frame's was copied
  const bool depth =
      VKEffects::ms_bDepthCopied && VKEffects::ms_nDepthFrame == vkFrameSerial;
  VKEffects::ms_bDepthCopied = false;
  PortReShadeVulkanRenderEffects(Cmd(), HandleBits(VKEffects::ms_Colour),
                                 depth ? VKEffects::ms_nDepthView : 0);
  // ReShade's commands bound their own state
  InvalidateState();
  // back into the scene, turned over again
  VKEffects::Barrier(
      VKEffects::ms_Colour, VK_IMAGE_ASPECT_COLOR_BIT,
      VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
      VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
      VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
          VK_PIPELINE_STAGE_TRANSFER_BIT,
      VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT,
      VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT);
  flip.srcOffsets[0] = {0, height, 0};
  flip.srcOffsets[1] = {width, 0, 1};
  flip.dstOffsets[0] = {0, 0, 0};
  flip.dstOffsets[1] = {width, height, 1};
  vkCmdBlitImage(Cmd(), VKEffects::ms_Colour,
                 VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, colour.image,
                 VK_IMAGE_LAYOUT_GENERAL, 1, &flip, VK_FILTER_NEAREST);
  VKEffects::Barrier(VKEffects::ms_Colour, VK_IMAGE_ASPECT_COLOR_BIT,
                     VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                     VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                     VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                     VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
  // the copy before whatever reads or draws the scene next
  Barrier(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
          VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
              VK_PIPELINE_STAGE_TRANSFER_BIT |
              VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
          VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT |
              VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
              VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
  colour.recorded = vkFrameSerial;
  colour.sampled = false;
  RestoreMultisampled();
  TargetChanged();
}

} // namespace vk

#endif
