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
  - **Reads:** each cascade reads the 3x3 texels around the point's nearest (9 reads, as many as High's near kernel).
  - **Weights:** the comparisons are weighed two ways: a bilinear comparison of the 2x2 around the point (sharp,
    High's look), and a quadratic B-spline over all 9 (soft: a smooth falloff about three texels wide, about 2.5 cm in
    the near cascade).
  - **Height:** the blocked texels' mean depth gives the caster's height over the point. The soft weighing takes over
    as it rises (all of it at 6 m), so a shadow is sharp where it touches its caster and softer further out.
  - **One falloff:** both weighings come from the same reads, so the edge is one continuous falloff. There's no noise,
    no blocker search and no early outs.
  - **Slope bias:** each comparison gets one for its distance from the point, from the receiver's slope across the
    light (the derivatives' normal High already computes). Without it, wider kernels made acne on the road.
  - **Cascades:** the two are mixed over a band at the near box's edge (from 0.42 to 0.48 of its width).
  - **Biases:** normal offset 2 cm, depth bias 3 cm near and 8 cm far (High's are 4 cm and 12 cm).
  - **Precision:** every value in this block is highp.
- **The user asked whether fewer reads would do.** A 4x4 block with a cubic B-spline (16 reads) came first. The 3x3
  block with a quadratic B-spline looks the same in 4x crops (a lamp post's edge, a bridge's edge, the fronds near
  CJ, the wires) and reads 9 texels, so it replaced it. The first bench round put the 16-read version 1.0 ms (grove)
  and 2.2 ms (ls-downtown) over High.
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
- **GL ES, High too: large straight-edged dark regions** (Grove Street at noon: the plaza's right side and the road
  on the left; also #6039's first GL ES evidence at High).
  - The cause was Smooth Gradients' 16-bit targets. On Mesa's GL ES (radeonsi) the map's RGBA16 texture comes back from
    the sampler a little off, as if through a half float. The depth's top base-255 digit alone is then off by up to
    1/2000, which is 30 cm of depth, so whole regions of ground fell under their own depth. With SmoothGradients=0 the
    regions went away.
  - Vulkan's 16-bit targets read back exactly.
  - Fix, at High and Very High alike: the map's render target is a new colour type, `TCT_RGBA_8888_DATA`
    (RQRenderTarget.h). GL ES keeps it RGBA8 whatever Smooth Gradients says, and every other backend treats it as
    `TCT_RGBA_8888`.
  - **First try, replaced:** the receivers rounded each digit to a whole 255th (`floor(255 * texel + 0.5)`). That
    fixed GL ES, but the user then saw "a repeated line shadow that moves with the camera" at Very High on Vulkan
    (Grove Street at 18:00, PS2 Visuals on): a lattice of thin lines across the plaza. High had it too. Bisected on
    the drive scene, rounding only the top digit was enough to cause it, so Vulkan's map holds digits that aren't
    whole 255ths there (not understood). Reading the map back exactly, as before, and keeping GL ES's map 8-bit avoids
    both.
  - The near cascade's GL ES trouble ("in shadow beyond about 8 m" with a 3 cm bias) was the same 16-bit target, so
    the near depth bias went back to 3 cm.
- **Wires:** the overhead wires are thinner than a texel even in the near map (0.78 cm), so they rasterise into
  dashes. Keeping them continuous would need a conservative dilation in the caster pass. That isn't cheap here: there
  is no conservative rasterisation in the GL ES 2 path, and widening thin geometry in the vertex stage needs to know
  which meshes are wires. So it's left as at High.

**Numbers** (tools/bench.py, `--runs 1 --first-run 0..2`, High then Very High in each round; Vulkan, RX 5700 XT,
2560x1440, the user's sa.ini: Visual FX Very High, MSAA 4x + FXAA, PS2 Visuals on, Smooth Gradients on; f85faece1).
Each figure is the median frame of the rounds, High against Very High:
- grove: 6.53 against 6.33 ms (the GPU 70% busy at High: the main thread is the limit, so no cost shows);
- ls-downtown: 5.16 against 6.21 ms (+1.05 ms; GPU 97-99% busy);
- forest: 5.33 against 6.97 ms (+1.64 ms; GPU 99% busy; two rounds, the third kept waiting on other sessions' load).

The main thread costs the same (the second caster pass's scan is cheap). The GPU pays for the second 4096x4096 caster
pass and the receivers' reads. The first bench round of the 16-read kernel cost +2.2 ms at ls-downtown.

**Open question:** why do digits in Vulkan's map that aren't whole 255ths exist at all? The caster writes each
digit as a whole number of 255ths. An RGBA8 or R16G16B16A16_UNORM target holds those exactly, and the receivers read
texel centres. Yet rounding the top digit back to a whole 255th changed the result on Vulkan, at Grove Street at 18:00
with PS2 Visuals on: a lattice of lines across the plaza that slides with the box. Leads not followed yet:
- a caster drawn with a blend that isn't source-alpha (PS2 Visuals' second alpha pass, say), mixing two depths;
- Smooth Gradients' dither reaching the caster pass;
- an encode where `floor` of the scaled depth disagrees between digits (a middle digit of 255 or -1).

The exact read hides it, so nothing shows now. But it's the next thing to look at if Vulkan's shadows ever band.

**Known limitation (the user accepted it):** wires thinner than a texel, even in the near map, drop out of their
shadows in places. Possible later steps, not done: a higher-resolution map (a finer or third cascade), or keeping the
cables' stencil shadows at High and Very High.

**Not done:**
- A higher resolution far cascade: it doesn't help near CJ, and the atlas already holds 128 MiB of colour.
- Windows and macOS runs: CI builds them. Metal's shaders come from the same builder; nobody has tried them yet.
