# 2026-12-16: DrawDistanceToFog's fades take the range they're drawn to (#5734)

## Done

- `CVisibilityPlugins::CalculateFadingAtomicAlpha` takes the draw range `CRenderer::SetupMapEntityVisibility` draws to,
  through a new `CRenderer::GetMapEntityDrawDistance` that both use (the DrawDistanceToFog reach of #5729, and the
  procedural objects' 70 m).

## Learned

- With DrawDistanceToFog (#5729/#5735) an entity is drawn past PC's range (its `.ide` range times the Draw Distance
  setting), but the fade's alpha was still worked out from PC's range: `(range + 20 - dist) / fadeDist * alpha` went
  below 0, down to -5000. `RenderAtomicWithAlpha` stores it in the material colour's 8-bit alpha, so it wrapped round:
  an entity in its last 20 m (the fade band, where its LOD is drawn too), a model fading in after it loaded, and every
  procedural plant at 70-90 m were drawn at an alpha that jumped between 0 and 255 from frame to frame as the distance
  changed.
- A scratch trace (never committed) of every faded draw, over Back o' Beyond at 00:25 (the user's recording), Vulkan,
  2560x1440, Draw Distance 4: 2.4-6.7 draws a frame with an alpha below 0 and 2.9-7.9 alpha jumps of more than 64
  between consecutive frames per 100 frames; after: none below 0 and 0-0.1 jumps. With DrawDistanceToFog 0 there are
  none, as on PC (the two ranges are the same there).
- What it looks like: procedural bushes popped in whole at about 90 m instead of fading in, and things far out flashed
  over their LODs, in the fog. The rest of #5734's shimmer is vkflk1's: aliasing of textures without mipmaps on the
  detailed models now drawn further out, as PC does them.

## Next

- The user's test of the draft on their flight over Back o' Beyond (#5734).
