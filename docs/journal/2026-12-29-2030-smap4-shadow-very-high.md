# 2026-12-29: smap4 (#6025, #6039), Shadow Quality Very High: a near cascade and soft edges

**Asked:** after testing #6039's High, the user wanted "a higher shadow quality setting to make edges a bit softer;
right now they look a bit weird". The coordinator then passed on what "weird" means: near CJ, the thin parts of a
shadow disappear. A palm leaf's shadow loses its slim parts, so pieces of it look like they float. High stays as it
is, and Very High should fix this. So the priority is keeping thin detail near the camera, with only a modest,
distance-aware softening on top.

**What High does to thin casters** (seen in Grove Street close-ups): one 4096x4096 map over a 128 m box is 3.1 cm a
texel. A palm leaflet or a wire is about that wide or less, so in the map it becomes a broken row of single texels. With
High's 2x2 (or 1x1 beyond 30 m) bilinear PCF, those give dotted, broken shadows: a frond's stem and leaflets come apart
into dots and blobs that float. This is a resolution problem, not a filtering one. High is left as it is; the user is
fine with it.

**Done:** Shadow Quality has a fifth value, `4` **Very High** (shown as Visual FX Quality's `FED_FXV`, "Very High"; no
new text). `ShadowQuality=0` to `3` mean what they did.

- **The near cascade** (`ShadowMap.cpp`):
  - A second 4096x4096 map over a 32 m box (0.78 cm a texel, four times finer) whose centre is 8 m ahead of the camera,
    so CJ is inside. It's snapped to its own texels, as the far box is.
  - It sits beside High's map in one 8192x4096 raster, so no backend needs a fourth texture unit. Each caster pass draws
    into its own square: `PortShadowMapBeginCasters` takes the viewport's x and size, and a size of 0 means the whole
    raster, as at High.
  - The boxes share the light's axes and their depth (the near box's centre is moved to the far one's depth along the
    light), so the receivers get the near map's coordinates from the far one's with a scale and an offset.
  - The offset comes from where both cameras' matrices put one point, so each camera's half-texel shift is kept. It goes
    in a new uniform, `ShadowCascade` (`SCV_ShadowCascade`, in every backend's name list): the scale, the corner and the
    near depth bias. Its x is 0 at High, which keeps High's shader path.
  - The casters are scanned again for the near box and drawn a second time.
- **Thin casters:** at 0.78 cm a texel, a leaflet or a wire is several texels wide. The casters' cut-out textures are
  sampled near mip 0 there, so their alpha doesn't fade under the 128/255 test as it does on minified mips. No caster
  change was needed.
- **The soft edges** (`RQES2ShaderBuilder.cpp`'s `BuildShadowSoftPixel`):
  - **Reads:** each cascade reads the 4x4 texels around the point (16 reads).
  - **Weights:** the comparisons are weighed two ways: a bilinear comparison of the middle 2x2 (sharp, High's look),
    and a cubic B-spline over all 16 (soft: a smooth falloff about three texels wide, about 2.5 cm in the near
    cascade).
  - **Height:** the blocked texels' mean depth gives the caster's height over the point. The soft weighing takes over
    as it rises (all of it at 6 m), so a shadow is sharp where it touches its caster and softer further out.
  - **One falloff:** both weighings come from the same reads, so the edge is one continuous falloff. There's no noise,
    no blocker search and no early outs.
  - **Slope bias:** each comparison gets one for its distance from the point, from the receiver's slope across the
    light (the derivatives' normal High already computes). Without it, wider kernels made acne on the road.
  - **Cascades:** the two are mixed over a band at the near box's edge (from 0.42 to 0.48 of its width).
  - **Biases:** normal offset 2 cm, depth bias 6 cm near and 8 cm far (High's are 4 cm and 12 cm).
  - **Precision:** every value in this block is highp.
- **First version, replaced after the user's test:** a cheap PCSS. A 16-read blocker search (the 2x2 texels at the
  point and a 12-tap Vogel disk) was followed by 8 bilinear taps on a disk as wide as the caster's height, turned per
  pixel by a fixed screen noise, with early outs (no blocker lit, all blocked dark).
  - The user found "a second border, both inside and outside the shadows". It was a dotted line at the search
    radius on each side of an edge.
  - The cause: the search's 12 taps are sparse, so on one pixel they found a blocker within the filter's reach, and on
    its neighbour they missed it and took the early out. One pixel got the filter's value and the next exactly 1
    (or 0), and that drew a ring of dots.
  - In the far cascade it was worse: the widest penumbra (2.5 cm) was under a texel (3.1 cm), so `clamp(r, 1.0,
    wide)` had its bounds crossed and its result undefined.
  - Wider weights at the rim and a wider search moved the ring but didn't remove it. Reading a fixed block and
    weighing it twice does.
  - The cost: the wires' shadows, under a texel thick even in the near map, are dashed again (the PCSS's turned
    disks had smeared them into lines). The fronds stay whole.
- **The menu, sa.ini and docs:** the row cycles through five values. UserSettings' range is 0-4, and its comment and
  docs/settings.md describe Very High. D3D9, D3D11 and D3D12 draw Medium at High and Very High alike
  (`IsShadowMapChosen`).
- **The tables:** tools/vkspirv.py and tools/dxbc.py were run again. Every receiver changed (High's has the uniform
  branch), so the SPIR-V table packs to 3.0 MiB (was 2.0 MiB).

**Found on the way:**
- **GL ES:** with a 3 cm near depth bias, Mesa's GL ES (radeonsi) put the near cascade's ground in shadow beyond about
  8 m from the camera, while Vulkan was clean. A single-tap check showed the GL map's ground a few centimetres closer to
  the light than the receivers there, where Vulkan's matched. The cause wasn't found: the viewports were right (logged),
  and so was the near map's content at 20 cm resolution. A 6 cm near bias covers it in every scene tried. If it shows
  again somewhere, the next lead is the GL caster pass's vertex positions.
- **GL ES, at High too:** at Grove Street at noon, Mesa's GL ES draws large straight-edged dark regions (the plaza's
  right side, the road on the left) that Vulkan doesn't. High shows them as well, so this isn't Very High's, and
  turning instancing off ($GTASA_PORT_INSTANCING=0) doesn't change them. Either the GL map has casters Vulkan's
  hasn't, or the other way round (Vulkan skips a draw whose flags its SPIR-V table lacks). Not investigated further.

**Numbers:** below (tools/bench.py, `--first-run`, High against Very High).

**Not done:**
- A higher resolution far cascade: it doesn't help near CJ, and the atlas already holds 128 MiB of colour.
- Windows and macOS runs: CI builds them. Metal's shaders come from the same builder; nobody has tried them yet.
