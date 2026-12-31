#include "../../../../OSWrapper/OS_BASE/OS/OSSystem.h"
#include "../RQShader.h"
#include "RQES2.h"
#include <stdio.h>
#include <string.h>

struct ShaderCreator {
  char shaderSrc[32769]; // PC: four times Android's 8193, for the PC
                         // pipelines' lines (SHADERFLAG_PC*) and the shadow
                         // map's far cascades' taps (smap7)

  void Reset() { shaderSrc[0] = '\0'; }
  void AppendLine(const char *line) { strcat(shaderSrc, line); }
};

static ShaderCreator pixelSrc;
static ShaderCreator vertexSrc;

#define PXL(...)                                                               \
  {                                                                            \
    char buffer[512];                                                          \
    snprintf(buffer, 512, __VA_ARGS__);                                        \
    pixelSrc.AppendLine(buffer);                                               \
  }
#define VTX(...)                                                               \
  {                                                                            \
    char buffer[512];                                                          \
    snprintf(buffer, 512, __VA_ARGS__);                                        \
    vertexSrc.AppendLine(buffer);                                              \
  }

// #6025 (Shadow Quality High): the caster pass's pixel stage
// (SHADERFLAG_SHADOWCASTER): the light space depth, 0 to 1, as three base-255
// digits in red, green and blue, each a whole number of 255ths, so 8-bit and
// Smooth Gradients' 16-bit targets keep it exactly; alpha 1, so the draw's
// blend (source alpha) leaves it as it is. The texture's alpha is tested where
// the draw has the alpha test (fences, cables, leaves); nothing else of the
// colour matters
static void BuildShadowCasterPixelSource(unsigned int flags) {
  PXL("precision mediump float;");
  const bool cutout =
      (flags & SHADERFLAG_TEXTURE) && (flags & SHADERFLAG_ALPHATEST);
  if (cutout) {
    PXL("uniform sampler2D Diffuse;");
    PXL("varying mediump vec2 Out_Tex0;");
    PXL("uniform mediump float AlphaTestRef;");
  }
  PXL("varying highp float Out_ShadowDepth;");
  PXL("void main()");
  PXL("{");
  if (cutout)
    PXL("if (texture2D(Diffuse, Out_Tex0).a < AlphaTestRef) { discard; }");
  PXL("highp float sD = clamp(Out_ShadowDepth, 0.0, 1.0);");
  PXL("highp vec3 sE = floor(sD * vec3(255.0, 65025.0, 16581375.0));");
  PXL("sE.yz -= sE.xy * 255.0;");
  PXL("gl_FragColor = vec4(sE / 255.0, 1.0);");
  PXL("}");
}

// #6025: Shadow Quality High's comparison in the box (cascade 0) and the near
// cascade, two squares of the atlas: the box, fitted to the view's first
// slice, and the near one, ShadowCascade.x times smaller (32 m ahead of the
// camera: 0.78 cm a texel, so a palm leaf's slim parts and a wire stay a few
// texels wide), with a smaller depth bias (ShadowCascade.w). A point takes the
// near one inside its box, both mixed over a band at its edge, the far one
// beyond. Each cascade reads the 3x3 texels around the point's nearest (9
// reads, as High's near kernel) and weighs their comparisons two ways: a
// bilinear comparison of the 2x2 around the point (sharp, High's look) and a
// quadratic B-spline over all 9 (soft: a smooth falloff about three texels
// wide, 2.5 cm in the near cascade). The blocked texels' mean depth says how
// high the caster is over the point, and the soft weighing takes over as it
// rises (SHADOW_SOFT_HEIGHT metres for all of it), so a shadow is sharp where
// it touches its caster and softer further out, as the sun's is. Both weighings
// come from the same reads, so the edge is one continuous falloff: no blocker
// search that could disagree with the filter, no noise, no early outs (the
// user's test of an earlier PCSS here found a second border inside and outside
// the shadows, where its search's sparse disk and the filter disagreed; a 4x4
// block with a cubic B-spline looked the same as this 3x3 one at 16 reads).
// Each comparison gets a slope bias for its distance from the point.
// ShadowMap.cpp's atlas: 4096x4096 squares, the box's at its bottom left
// (SHADOW_MAP_SIZE); the far cascades' and the near cascade's squares, the
// atlas's width (ShadowParams.z) and height and the box's width this frame
// come in uniforms (ShadowTile0-2, ShadowNearTile, ShadowRings2)
static const int SHADOW_MAP_SIZE = 4096;                         // MAP_SIZE
static const int SHADOW_NEAR_SIZE = 4096;                        // NEAR_SIZE
static const float SHADOW_NEAR_TEXEL = 32.0f / SHADOW_NEAR_SIZE; // NEAR_HALF
static const float SHADOW_DEPTH_RANGE = 2000.0f; // MAP_DEPTH * 2
static const float SHADOW_SOFT_HEIGHT = 6.0f;    // a caster's height over the
                                                 // point for the soft edge

// the depth at a texel of the atlas (its centre, in the atlas's
// texels)
#define SHADOW_DEPTH_AT(t) "dot(texture2D(ShadowMap, (" t ") * sAt).xyz, sDec)"

static void BuildShadowSoftPixel() {
  // every value highp: a GL ES driver that runs mediump at 16 bits (Mesa's
  // radeonsi does) loses the texel coordinates' fractions
  PXL("highp vec2 sNear = (Out_ShadowPos.xy - ShadowCascade.yz) * "
      "ShadowCascade.x;");
  PXL("highp vec2 sNE = abs(sNear - 0.5);");
  // the near one's weight: 1 inside, to 0 over the band at its edge
  PXL("highp float sNW = 1.0 - smoothstep(0.42, 0.48, max(sNE.x, sNE.y));");
  // the receiver's slope across the light (its normal in the map's space,
  // sGeo, from the derivatives: BuildShadowReceiverPixel's): how much its
  // depth changes a metre across, so a texel so far from the point compares
  // with the surface's depth there, not the point's (no acne)
  PXL("highp float sSlope = min(length(sGeo.xy) / max(abs(sGeo.z), 1e-30), "
      "4.0) / %.1f;",
      SHADOW_DEPTH_RANGE);
  PXL("sLit = 0.0;");
  // the far cascade (k 0), then the near one (k 1): t, the point in the two
  // squares' texels; texel, a texel's width in metres; z, the point's depth
  // less the bias
  PXL("for (int k = 0; k < 2; k++) {");
  PXL("highp float sW = k == 0 ? 1.0 - sNW : sNW;");
  PXL("if (sW > 0.0) {");
  PXL("highp vec2 t = Out_ShadowPos.xy * %d.0;", SHADOW_MAP_SIZE);
  // smap7: the box's texel from its width this frame
  PXL("highp float texel = %.1f / ShadowRings2.z / %d.0;", SHADOW_DEPTH_RANGE,
      SHADOW_MAP_SIZE);
  PXL("highp float z = sZ;");
  PXL("if (k == 1) {");
  PXL("t = sNear * ShadowNearTile.z + ShadowNearTile.xy;");
  PXL("texel = %.6f;", SHADOW_NEAR_TEXEL);
  PXL("z = Out_ShadowPos.z - ShadowCascade.w;");
  PXL("}");
  PXL("highp float zs = sSlope * texel;");
  // the nearest texel (its index), the 3x3 block's first, and the point's
  // offset from the nearest texel's centre (-0.5 to 0.5) along each axis
  PXL("highp vec2 c = t - 0.5;");
  PXL("highp vec2 m = floor(c + 0.5);");
  PXL("highp vec2 q = c - m;");
  PXL("highp vec2 b = m - 1.0;");
  // the quadratic B-spline's weights of the three texels along each axis, and
  // the bilinear comparison's (the 2x2 around the point is in the block)
  PXL("highp vec3 wx = vec3(0.5 * (0.5 - q.x) * (0.5 - q.x), 0.75 - q.x * q.x, "
      "0.5 * (0.5 + q.x) * (0.5 + q.x));");
  PXL("highp vec3 wy = vec3(0.5 * (0.5 - q.y) * (0.5 - q.y), 0.75 - q.y * q.y, "
      "0.5 * (0.5 + q.y) * (0.5 + q.y));");
  PXL("highp vec3 bx = vec3(max(-q.x, 0.0), 1.0 - abs(q.x), max(q.x, 0.0));");
  PXL("highp vec3 by = vec3(max(-q.y, 0.0), 1.0 - abs(q.y), max(q.y, 0.0));");
  PXL("highp float soft = 0.0;");
  PXL("highp float sharp = 0.0;");
  PXL("highp float sum = 0.0;");
  PXL("highp float n = 0.0;");
  static const char *const axis[3] = {"x", "y", "z"};
  for (int j = 0; j < 3; j++)
    for (int i = 0; i < 3; i++) {
      PXL("{");
      PXL("highp float d = " SHADOW_DEPTH_AT("b + vec2(%d.5, %d.5)") ";", i, j);
      // the texel's distance from the point, a texel more for the map's own
      // rasterisation
      PXL("highp float l = step(z - zs * (length(vec2(%d.0, %d.0) - q) + "
          "1.0), d);",
          i - 1, j - 1);
      PXL("highp float w = 1.0 - l;");
      PXL("soft += wx.%s * wy.%s * l;", axis[i], axis[j]);
      PXL("sharp += bx.%s * by.%s * l;", axis[i], axis[j]);
      PXL("sum += d * w;");
      PXL("n += w;");
      PXL("}");
    }
  // how high the casters are over the point, and so how soft the edge is
  PXL("highp float h = n > 0.5 ? (z - sum / n) * %.1f : 0.0;",
      SHADOW_DEPTH_RANGE);
  PXL("sLit += sW * mix(sharp, soft, clamp(h / %.1f, 0.0, 1.0));",
      SHADOW_SOFT_HEIGHT);
  PXL("}");
  PXL("}");
}

// #6025: a receiver's (SHADERFLAG_SHADOWMAP) darkening of fcolor, before the
// fog. The map's 3x3 texels around the point give a 2x2 kernel of bilinear
// comparisons (below); each texel's depth is read at its centre, so the linear
// filter returns it as it is. The box's shadow fades out over the map's last
// 15% (the box's edge) into the far cascades' (BuildShadowRingPixel), and on
// surfaces turned away from the light (lit by nothing there already), and a
// pre-lit colour already as dark as a shadow (the baked lighting has it) is
// darkened less
// smap7 (#6025): the far cascades (1-3), beyond the box, out to where the
// fog ends (ShadowMap.cpp's): each a square of the atlas fitted to a slice of
// the view, with its own camera. A cascade's coordinates come from the box's
// through its matrix (ShadowRing0-2); one that's off (indoors) has a matrix
// of zeroes, which puts every point at its edge. Each takes over from the one
// before linearly over the last 15% of it, so there's no seam; the last fades
// out over its own last 15%, in the fog. sRest is what of the shadow the box
// and the cascades before have left
static void BuildShadowRingPixel(int ring) {
  PXL("if (sRest > 0.0) {");
  PXL("highp vec3 r = (ShadowRing%d * vec4(Out_ShadowPos.xyz, 1.0)).xyz;",
      ring);
  PXL("highp vec2 e = abs(r.xy * 2.0 - 1.0);");
  PXL("highp float w = 1.0 - smoothstep(0.85, 1.0, max(e.x, e.y));");
  PXL("if (w > 0.0) {");
  // the depth bias and the slope bias for the cascade's texel, in its depth's
  // units (ShadowRings: cascade 1's in xy, cascade 2's in zw; ShadowRings2's
  // xy cascade 3's). Each far cascade's square from ShadowTile0-2
  static const char *const biasDepth[3] = {"ShadowRings.x", "ShadowRings.z",
                                           "ShadowRings2.x"};
  static const char *const biasSlope[3] = {"ShadowRings.y", "ShadowRings.w",
                                           "ShadowRings2.y"};
  PXL("highp float z = min(r.z - %s - %s * sSlopeM, 1.0);", biasDepth[ring],
      biasSlope[ring]);
  // smap7 (the user's test of the far rings and of a prototype at 8192: far
  // shadows that shimmered and stepped as they moved): far out a screen pixel
  // covers several of the map's texels, and a fixed 3x3 kernel there picked a
  // few of them, which flickered as the edges moved. The kernel's spacing
  // follows the pixel's footprint in the cascade's texels now (its coordinates'
  // screen derivatives, from the map's: sDx and sDy), so its 4x4 taps (binomial
  // weights, each a texel's centre) spread over the whole pixel
  PXL("highp vec2 dX = (ShadowRing%d * vec4(sDx.xy, sDx.z / ShadowRings2.z, "
      "0.0)).xy;",
      ring);
  PXL("highp vec2 dY = (ShadowRing%d * vec4(sDy.xy, sDy.z / ShadowRings2.z, "
      "0.0)).xy;",
      ring);
  // (at least ShadowTile%d.w texels apart: Very High's three quarters of a
  // texel, High's wider, so its far end is blurred rather than stepped)
  PXL("highp float sp = clamp(max(length(dX), length(dY)) * ShadowTile%d.z * "
      "0.5, ShadowTile%d.w, 6.0);",
      ring, ring);
  PXL("highp vec2 t = r.xy * ShadowTile%d.z + ShadowTile%d.xy;", ring, ring);
  PXL("highp vec4 kw = vec4(1.0, 3.0, 3.0, 1.0) / 8.0;");
  PXL("highp float lit = 0.0;");
  static const char *const axis[4] = {"x", "y", "z", "w"};
  for (int j = 0; j < 4; j++)
    for (int i = 0; i < 4; i++)
      PXL("{ highp vec2 o = vec2(%.1f, %.1f) * sp; lit += kw.%s * kw.%s * "
          "step(z - %s * sSlopeM * length(o), " SHADOW_DEPTH_AT(
              "floor(t + o) + 0.5") "); }",
          i - 1.5, j - 1.5, axis[i], axis[j], biasSlope[ring]);
  PXL("sDark += sRest * w * (1.0 - lit);");
  PXL("}");
  PXL("sRest *= 1.0 - w;");
  PXL("}");
}

static void BuildShadowReceiverPixel(unsigned int flags) {
  // what of a shadow would show here: none on a surface turned from the light
  // or on a pre-lit colour as dark as a shadow, and there the map isn't read
  // at all; the box's own shadow (sMainW) none past its edge, where the far
  // rings' take over
  PXL("vec2 sEdge = abs(Out_ShadowPos.xy * 2.0 - 1.0);");
  PXL("float sMainW = 1.0 - smoothstep(0.85, 1.0, max(sEdge.x, sEdge.y));");
  PXL("float sAmount = smoothstep(0.1, 0.3, Out_ShadowFacing);");
  // a surface the light grazes (a wall under a high sun, a building without
  // normals, Out_ShadowFacing 1 then) can't hold a shadow without acne: its
  // slope in the map's space (the map's depth runs SHADOW_DEPTH_RANGE over
  // its width, ShadowMap.cpp's MAP_DEPTH * 2 over MAP_HALF * 2) from the
  // derivatives
  PXL("highp vec3 sDx = dFdx(Out_ShadowPos.xyz) * vec3(1.0, 1.0, %.4f);", 1.0);
  PXL("sDx.z *= ShadowRings2.z;"); // smap7: the box's width this frame
  PXL("highp vec3 sDy = dFdy(Out_ShadowPos.xyz) * vec3(1.0, 1.0, %.4f);", 1.0);
  PXL("sDy.z *= ShadowRings2.z;");
  PXL("highp vec3 sGeo = cross(sDx, sDy);");
  PXL("sAmount *= smoothstep(0.02, 0.1, abs(sGeo.z) * "
      "inversesqrt(max(dot(sGeo, "
      "sGeo), 1e-20)));");
  if ((flags & SHADERFLAG_VERTEXCOLOR) || (flags & SHADERFLAG_LIGHTING)) {
    // PS2 Visuals' building colour comes halved (BuildPixelSource)
    PXL("float sBright = dot(Out_Color.xyz, vec3(0.299, 0.587, 0.114))%s;",
        (flags & SHADERFLAG_PS2BUILDING) ? " * 2.0" : "");
    // ShadowLight.w: the scene's lit level, 1 by day and lower at night and
    // indoors, where the pre-lit colours are all darker
    PXL("sAmount *= smoothstep(0.1 * ShadowLight.w, 0.4 * ShadowLight.w, "
        "sBright);");
  }
  // a ped's shadow on itself (the head's on the shoulders, an arm's on the
  // chest) lighter: its own lighting shades it already
  if (flags & SHADERFLAG_SKIN)
    PXL("sAmount *= 0.6;");
  // nor where the alpha test will throw the pixel away (foliage, grass,
  // fences: most of a forest's pixels)
  if (flags & SHADERFLAG_ALPHATEST)
    PXL("if (sAmount > 0.0 && fcolor.a >= AlphaTestRef) {")
  else
    PXL("if (sAmount > 0.0) {");
  // the atlas's height from ShadowRings2.w
  PXL("highp vec2 sAt = vec2(1.0 / ShadowParams.z, ShadowRings2.w);");
  PXL("highp vec3 sDec = vec3(1.0, 1.0 / 255.0, 1.0 / 65025.0);");
  PXL("float sDark = 0.0;");
  PXL("if (sMainW > 0.0) {");
  PXL("highp float sZ = Out_ShadowPos.z - ShadowParams.w;");
  PXL("float sLit;");
  BuildShadowSoftPixel();
  PXL("sDark = sMainW * (1.0 - sLit);");
  PXL("}");
  // the far cascades beyond the box (smap7): the receiver's slope across the
  // light in metres a metre (BuildShadowSoftPixel's sSlope's) for their slope
  // bias
  PXL("highp float sRest = 1.0 - sMainW;");
  PXL("if (sRest > 0.0) {");
  PXL("highp float sSlopeM = min(length(sGeo.xy) / max(abs(sGeo.z), 1e-30), "
      "4.0);");
  BuildShadowRingPixel(0);
  BuildShadowRingPixel(1);
  BuildShadowRingPixel(2);
  PXL("}");
  PXL("fcolor.xyz *= 1.0 - ShadowParams.x * sAmount * sDark;");
  PXL("}");
}

// perf (#5791): the fused draw's colour (RQShader.h's RQ_PS2SHINE_FUSED): what
// the mesh's draw and its two additive passes leave in the target, worked out
// in one draw. The mesh's draw has no blending, so it writes its colour,
// rounded to the target's levels (TargetLevels: 255, or 65535 with Smooth
// Gradients' 16-bit targets); each pass (the PS2SHINE lines' colour, fogged to
// black as the pass is) adds its own, clamped to 0-1 and rounded, as the
// target's blend does. A sum of whole levels rounds to itself, and the clamp
// at 1 of each addition is the clamp of the sum, so this is the passes' result
// whatever was under the mesh. Alpha: the passes' 1
static void BuildShineFusedPixel(unsigned int flags) {
  PXL("highp vec3 ps2Levels = TargetLevels.xyz;");
  PXL("highp vec3 ps2A = texture2D(EnvMap, Out_PCEnv.xy).xyz * "
      "(PCEnvCombine.x * Out_PCEnv.z);");
  PXL("highp vec3 ps2B = texture2D(ShineMap, Out_PS2Shine.xy).xyz * "
      "(PS2ShineCombine.x * Out_PS2Shine.z);");
  if (!RQHasCap(RQC_LowMemory) && (flags & SHADERFLAG_FOG)) {
    PXL("ps2A = mix(ps2A, vec3(0.0), clamp(Out_FogAmt, 0.0, 1.0));");
    PXL("ps2B = mix(ps2B, vec3(0.0), clamp(Out_FogAmt, 0.0, 1.0));");
  }
  PXL("highp vec3 ps2Sum = floor(clamp(fcolor.xyz, 0.0, 1.0) * ps2Levels + "
      "0.5);");
  PXL("ps2Sum += floor(clamp(ps2A, 0.0, 1.0) * ps2Levels + 0.5);");
  PXL("ps2Sum += floor(clamp(ps2B, 0.0, 1.0) * ps2Levels + 0.5);");
  PXL("fcolor = vec4(min(ps2Sum / ps2Levels, 1.0), 1.0);");
}

void BuildPixelSource(unsigned int flags) {
  if (flags & SHADERFLAG_SHADOWCASTER) {
    BuildShadowCasterPixelSource(flags);
    return;
  }
  // #6025: the receiver's surface slope from the screen-space derivatives
  // (BuildShadowReceiverPixel); every desktop GPU's GL ES 2 has them
  if (flags & SHADERFLAG_SHADOWMAP)
    PXL("#extension GL_OES_standard_derivatives : enable\n");
  PXL("precision mediump float;");
  if (flags & SHADERFLAG_TEXTURE) {
    PXL("uniform sampler2D Diffuse;");
    PXL("varying mediump vec2 Out_Tex0;");
  }
  if (flags & (SHADERFLAG_ENVMAP | SHADERFLAG_REFLECTION)) {
    PXL("uniform sampler2D EnvMap;");
    PXL("uniform lowp float EnvMapCoefficient;");
    if (flags & SHADERFLAG_ENVMAP)
      PXL("varying mediump vec2 Out_Tex1;")
    else
      PXL("varying mediump vec3 Out_Refl;")
  }
  // PC: no detail textures (docs/linux-port.md's Android differences, item 8):
  // they're the texture database's, which PC's RenderWare doesn't have
  // (driver/mbr/barstate.cpp), and SHADERFLAG_DETAILTEXTURE is never set PC:
  // PC's custom pipelines' texture stage 1 and specular light
  // (gl2toes2/ImplPCPipes.cpp), in EnvMap's slot
  if (flags & SHADERFLAG_PCENVMAPS) {
    if (!(flags & (SHADERFLAG_ENVMAP | SHADERFLAG_REFLECTION)))
      PXL("uniform sampler2D EnvMap;");
    PXL("varying mediump vec3 Out_PCEnv;");
    PXL("uniform lowp vec4 PCEnvCombine;");
    // perf (#5791): the fused draw's second pass (its texture on unit 2) and
    // the levels of the target's channels (the backend's, at each draw)
    if (RQ_PS2SHINE_FUSED(flags)) {
      PXL("uniform sampler2D ShineMap;");
      PXL("varying mediump vec3 Out_PS2Shine;");
      PXL("uniform lowp vec4 PS2ShineCombine;");
      PXL("uniform highp vec4 TargetLevels;");
    }
  }
  if (flags & SHADERFLAG_PCSPECULAR)
    PXL("varying lowp vec3 Out_PCSpec;");
  if (flags & SHADERFLAG_FOG) {
    PXL("varying mediump float Out_FogAmt;");
    PXL("uniform lowp vec3 FogColor;");
  }
  // Two tests, as the line table has them: the compare is on the `||` (column
  // 45 here, 46 a level deeper, 39 characters into the condition: longer than
  // `(flags & 0x10) `, a name of 28 characters in `(flags & NAME) `), and
  // BuildVertexSource reuses the first test's `flags & SHADERFLAG_VERTEXCOLOR`
  // (column 13). EarlyCSE merges only the single-compare spellings, so with one
  // `flags & (SHADERFLAG_VERTEXCOLOR | SHADERFLAG_LIGHTING)` the else arm's
  // branch below keeps its successor order and the literal pool its entries'
  // order the other way round.
  if ((flags & SHADERFLAG_VERTEXCOLOR) || (flags & SHADERFLAG_LIGHTING))
    PXL("varying lowp vec4 Out_Color;");
  // PC: no Out_Spec, Android's mobile specular on env-mapped and skinned meshes
  // (docs/linux-port.md's Android differences, item 3): PC's D3D9 matfx and
  // skin pipelines leave D3DRS_SPECULARENABLE off
  if (flags & SHADERFLAG_ALPHAMODULATE)
    PXL("uniform lowp float AlphaModulate;");
  // PC: D3D9's TFACTOR, the material's colour on an unlit mesh
  // (SHADERFLAG_PCMATERIALCOLOR), and the alpha test's reference
  // (D3DRS_ALPHAREF and D3DRS_ALPHAFUNC as a threshold,
  // driver/mbr/barstate.cpp)
  if (flags & SHADERFLAG_PCMATERIALCOLOR)
    PXL("uniform lowp vec4 PCMaterialColor;");
  if (flags & SHADERFLAG_ALPHATEST)
    PXL("uniform mediump float AlphaTestRef;");
  // #6025: the shadow map's (BuildShadowReceiverPixel)
  if (flags & SHADERFLAG_SHADOWMAP) {
    PXL("uniform highp sampler2D ShadowMap;");
    PXL("uniform highp vec4 ShadowParams;");
    PXL("uniform highp vec4 ShadowLight;");
    PXL("uniform highp vec4 ShadowCascade;");
    PXL("uniform highp mat4 ShadowRing0;"); // smap7: the far rings'
    PXL("uniform highp mat4 ShadowRing1;");
    PXL("uniform highp vec4 ShadowRings;");
    PXL("uniform highp mat4 ShadowRing2;"); // smap7: the far cascades'
    PXL("uniform highp vec4 ShadowRings2;");
    PXL("uniform highp vec4 ShadowTile0;");
    PXL("uniform highp vec4 ShadowTile1;");
    PXL("uniform highp vec4 ShadowTile2;");
    PXL("uniform highp vec4 ShadowNearTile;");
    PXL("varying highp vec4 Out_ShadowPos;");
    PXL("varying mediump float Out_ShadowFacing;");
  }
  // PC: no water detail shader (item 8): PC's CWaterLevel draws its water
  // through RenderWare's Im3D, with no emu_SetWater (Android's WaterLevel.cpp
  // calls it), so SHADERFLAG_WATER is never set (perf1, #6005: its bit is
  // SHADERFLAG_INSTANCED, BuildVertexSource's)

  PXL("void main()");
  PXL("{");
  PXL("lowp vec4 fcolor;");
  if (flags & SHADERFLAG_TEXTURE) {
    // PC: no mip LOD bias (item 6): D3D9's D3DSAMP_MIPMAPLODBIAS stays 0 on PC,
    // which neither RenderWare nor the game sets. Android's sampled with -0.5
    // (-1.5 with its enhanced detail, none on a slow GPU)
    PXL("lowp vec4 diffuseColor = texture2D(Diffuse, Out_Tex0);")
    PXL("fcolor = diffuseColor;");
    // PC: D3D9's texture times the diffuse colour (D3DTOP_MODULATE), with no
    // detail texture or water detail
    if ((flags & SHADERFLAG_VERTEXCOLOR) || (flags & SHADERFLAG_LIGHTING))
      PXL("fcolor *= Out_Color;")
    if (flags & SHADERFLAG_ENVMAP)
      // PC: added, as PC's D3D9 matfx environment map (D3DTOP_MULTIPLYADD:
      // what's drawn plus the map times the shinyness, effectPipesD3D9.c), not
      // Android's mix (also in the untextured arm below)
      PXL("fcolor.xyz += texture2D(EnvMap, Out_Tex1).xyz * EnvMapCoefficient;");
  } else {
    if ((flags & SHADERFLAG_VERTEXCOLOR) || (flags & SHADERFLAG_LIGHTING))
      PXL("fcolor = Out_Color;")
    else
      PXL("fcolor = 0.0;")
    if (flags & SHADERFLAG_ENVMAP)
      PXL("fcolor.xyz += texture2D(EnvMap, Out_Tex1).xyz * EnvMapCoefficient;");
  }
  // PS2 Visuals (#5791): the PS2's building colour comes halved (it goes to 2,
  // the GS's 255 over its 128)
  if (flags & SHADERFLAG_PS2BUILDING)
    PXL("fcolor.xyz *= 2.0;");
  // PC: D3D9pipe.c's unlit path modulates by D3DTA_TFACTOR after the texture
  // and the diffuse colour (stage 0 without a texture, stage 1 with one)
  if (flags & SHADERFLAG_PCMATERIALCOLOR)
    PXL("fcolor *= PCMaterialColor;");
  if (flags & SHADERFLAG_REFLECTION) {
    PXL("vec2 ReflPos = normalize(Out_Refl.xy) * (Out_Refl.z * 0.5 + 0.5);");
    PXL("ReflPos = (ReflPos * vec2(0.5,0.5)) + vec2(0.5,0.5);");
    PXL("lowp vec4 ReflTexture =  texture2D(EnvMap, ReflPos);");
    PXL("fcolor.xyz = mix(fcolor.xyz,ReflTexture.xyz, EnvMapCoefficient);");
    PXL("fcolor.w += ReflTexture.b * 0.125;");
  }
  // PC: D3D9's texture stage 1 of PC's custom pipelines: the map (its texture
  // coordinates divided by the third when the transform is projected,
  // D3DTTFF_PROJECTED) blended in by PCEnvCombine.z (D3DTOP_BLENDFACTORALPHA)
  // and added times PCEnvCombine.x plus the diffuse colour times PCEnvCombine.y
  // (D3DTOP_MULTIPLYADD with D3DTA_TFACTOR or D3DTA_DIFFUSE), saturated as a
  // stage's result is; then D3D9's specular, added after the stages PC: or, by
  // PCEnvCombine.w (gl2toes2/emuinternal.h's EmuPCStageOp), as PC's matfx
  // pipeline's other stage forms and ps_1_1 pixel shaders combine the map
  // (effectPipesD3D9.c, plugin/matfx/mbr/effectPipesMBR.cpp): a uniform's
  // branches, not shader flags, which are all taken
  // PS2 Visuals (#5791): one of the PS2's car effect passes
  // (SHADERFLAG_PS2SHINE): the texture times the pass's colour, PCEnvCombine.x,
  // and the vertex's, Out_PCEnv.z (the specular map's black where the light
  // reflects away from the camera), in place of whatever the draw had
  if (RQ_PS2SHINE_FUSED(flags)) {
    // the mesh's own colour, as the draw without the passes (BuildShineFused
    // adds them after the fog)
  } else if ((flags & SHADERFLAG_PS2SHINE) == SHADERFLAG_PS2SHINE) {
    PXL("lowp vec4 pcEnv = texture2D(EnvMap, Out_PCEnv.xy);");
    PXL("fcolor = vec4(pcEnv.xyz * (PCEnvCombine.x * Out_PCEnv.z), 1.0);");
  } else if (flags & SHADERFLAG_PCENVMAPS) {
    const char *diffuse =
        ((flags & SHADERFLAG_VERTEXCOLOR) || (flags & SHADERFLAG_LIGHTING))
            ? "Out_Color"
            : "vec4(1.0)";
    const char *base =
        (flags & SHADERFLAG_TEXTURE) ? "diffuseColor" : "vec4(1.0)";
    PXL("lowp vec4 pcEnv = texture2D(EnvMap, Out_PCEnv.xy / Out_PCEnv.z);");
    PXL("if (PCEnvCombine.w < 0.5) ");
    PXL("fcolor.xyz = clamp(mix(fcolor.xyz, pcEnv.xyz, PCEnvCombine.z) + "
        "pcEnv.xyz * (PCEnvCombine.x + "
        "PCEnvCombine.y * %s.xyz), 0.0, 1.0);",
        diffuse);
    PXL("else if (PCEnvCombine.w < 1.5) ");
    PXL("fcolor.xyz = clamp(fcolor.xyz + pcEnv.xyz * pcEnv.w * PCEnvCombine.x, "
        "0.0, 1.0);");
    PXL("else if (PCEnvCombine.w < 2.5) ");
    PXL("fcolor = vec4(pcEnv.xyz * PCEnvCombine.x, pcEnv.w);");
    PXL("else if (PCEnvCombine.w < 3.5) ");
    PXL("fcolor.xyz *= pcEnv.xyz;");
    PXL("else if (PCEnvCombine.w < 4.5) ");
    PXL("fcolor.xyz = clamp(fcolor.xyz * pcEnv.xyz * 2.0, 0.0, 1.0);");
    PXL("else if (PCEnvCombine.w < 5.5) ");
    PXL("fcolor.xyz *= pcEnv.w;");
    PXL("else if (PCEnvCombine.w < 6.5) ");
    PXL("fcolor = mix(%s, pcEnv, pcEnv.w) * %s;", base, diffuse);
    PXL("else if (PCEnvCombine.w < 7.5) ");
    PXL("fcolor = pcEnv * %s;", diffuse);
    PXL("else ");
    PXL("fcolor = clamp((%s * (1.0 - %s.w) + pcEnv * pcEnv.w) * %s, 0.0, 1.0);",
        base, base, diffuse);
  }
  if (flags & SHADERFLAG_PCSPECULAR)
    PXL("fcolor.xyz += Out_PCSpec;");
  if (flags & SHADERFLAG_SHADOWMAP)
    BuildShadowReceiverPixel(flags);
  if (!RQHasCap(RQC_LowMemory) && (flags & SHADERFLAG_FOG))
    // PC: table fog is per pixel (D3DRS_FOGTABLEMODE): the factor is clamped
    // here, on the interpolated depth
    PXL("fcolor.xyz = mix(fcolor.xyz, FogColor, clamp(Out_FogAmt, 0.0, 1.0));");
  if (RQ_PS2SHINE_FUSED(flags))
    BuildShineFusedPixel(flags);
  // PC: no 2D "gamma" boost (item 1): Android's game brightened the HUD, fonts
  // and messages by half (emu_GammaSet around them in its Main.cpp and
  // hud.cpp); PC's draws them as they are, and SHADERFLAG_GAMMA is never set
  // (its bit is PS2 Visuals' SHADERFLAG_PS2BUILDING, #5791)
  PXL("gl_FragColor = fcolor;");

  if (flags & SHADERFLAG_ALPHATEST) {
    PXL("/*ATBEGIN*/");
    // PC: D3D9's alpha test, at the reference and function RenderWare's states
    // set (AlphaTestRef, ImplShader.cpp), not Android's fixed 0.2, 0.5 or 0.8
    // (docs/linux-port.md's Android differences, item 5)
    PXL("if (gl_FragColor.a < AlphaTestRef) { discard; }");
    PXL("/*ATEND*/");
  }
  if (flags & SHADERFLAG_ALPHAMODULATE)
    PXL("gl_FragColor.a *= AlphaModulate;");
  PXL("}");
}

// PC: the uniform names of directional light i (0 is Android's DirLight..., 1
// and up DirLight2... and on)
static const char *DirLightName(unsigned int i, const char *what) {
  static char name[32];
  if (i == 0)
    snprintf(name, sizeof(name), "DirLight%s", what);
  else
    snprintf(name, sizeof(name), "DirLight%u%s", i + 1, what);
  return name;
}

// PS2 Visuals (#5791): one car effect pass's texture coordinates
// (VehicleShinePS2Pass) from the uniforms <name>U, <name>V, <name>W and
// <name>Combine (its kind in y) into the varying out (RQES2ShaderBuilder's
// PS2SHINE lines, the vertex stage's)
static void BuildShinePassVertex(const char *name, const char *out) {
  VTX("if (%sCombine.y < 0.5) {", name);
  VTX("vec4 ps2In = vec4(Normal, 1.0);");
  VTX("%s = vec3(dot(ps2In, %sU) + dot(TexCoord1, %sW.xy), "
      "dot(ps2In, %sV) + dot(TexCoord1, %sW.zw), 1.0);",
      out, name, name, name, name);
  VTX("} else {");
  VTX("vec3 ps2N = vec3(dot(Normal, %sU.xyz), dot(Normal, %sV.xyz), "
      "dot(Normal, %sW.xyz));",
      name, name, name);
  VTX("vec3 ps2L = vec3(%sU.w, %sV.w, %sW.w);", name, name, name);
  VTX("vec3 ps2R = ps2L - 2.0 * dot(ps2N, ps2L) * ps2N;");
  VTX("%s = vec3(ps2R.xy * 0.5 + 0.5, ps2R.z < 0.0 ? 1.0 : 0.0);", out);
  VTX("}");
}

void BuildVertexSource(unsigned int flags) {
  VTX("#version 100\n");
  VTX("precision highp float;");
  VTX("uniform mat4 ProjMatrix;");
  VTX("uniform mat4 ViewMatrix;");
  // perf1 (#6005): instanced, the object matrix's columns are per-instance
  // attributes (RQShader.h's SHADERFLAG_INSTANCED), made ObjMatrix again at
  // main's start, so the body is the same
  if (flags & SHADERFLAG_INSTANCED) {
    for (int i = 0; i < RQ_INSTANCE_COLUMNS; i++)
      VTX("attribute vec4 InstanceMatrix%d;", i);
  } else
    VTX("uniform mat4 ObjMatrix;");
  if (flags & SHADERFLAG_LIGHTING) {
    VTX("uniform lowp vec3 AmbientLightColor;");
    VTX("uniform lowp vec4 MaterialEmissive;");
    VTX("uniform lowp vec4 MaterialAmbient;");
    VTX("uniform lowp vec4 MaterialDiffuse;");
    // PC: as many directional lights as are on (SHADERFLAG_DIRLIGHTCOUNT), with
    // no back light (Android's at its mobile effect setting 3:
    // docs/linux-port.md's Android differences, item 4)
    for (unsigned int i = 0; i < SHADERFLAG_DIRLIGHTCOUNT(flags); i++) {
      VTX("uniform lowp vec3 %s;", DirLightName(i, "DiffuseColor"));
      VTX("uniform vec3 %s;", DirLightName(i, "Direction"));
    }
  }
  VTX("attribute vec3 Position;");
  VTX("attribute vec3 Normal;");
  if (flags & SHADERFLAG_TEXTURE) {
    if (flags & SHADERFLAG_TEXCOORDPROJECTED)
      VTX("attribute vec4 TexCoord0;")
    else
      VTX("attribute vec2 TexCoord0;")
  }
  VTX("attribute vec4 GlobalColor;");
  if (flags & SHADERFLAG_SKIN) {
    VTX("attribute vec4 BoneWeight;");
    VTX("attribute vec4 BoneIndices;");
    VTX("uniform highp vec4 Bones[%d];", RQMaxBones * 3);
  }
  if (flags & SHADERFLAG_TEXTURE)
    VTX("varying mediump vec2 Out_Tex0;");
  if (flags & SHADERFLAG_TEXMATRIX)
    VTX("uniform mat3 NormalMatrix;");
  if (flags & (SHADERFLAG_ENVMAP | SHADERFLAG_REFLECTION)) {
    if (flags & SHADERFLAG_ENVMAP)
      VTX("varying mediump vec2 Out_Tex1;")
    else
      VTX("varying mediump vec3 Out_Refl;")
    VTX("uniform lowp float EnvMapCoefficient;");
  }
  // perf1 (#6005): Android's list had SHADERFLAG_WATER too, whose bit is
  // SHADERFLAG_INSTANCED's (PC never set it)
  if (flags &
      (SHADERFLAG_ENVMAP | SHADERFLAG_SKIN | SHADERFLAG_CAMERANORMALS |
       SHADERFLAG_FOG | SHADERFLAG_RENDERSPHERE | SHADERFLAG_REFLECTION))
    VTX("uniform vec3 CameraPosition;");
  if (flags & SHADERFLAG_FOG) {
    VTX("varying mediump float Out_FogAmt;");
    VTX("uniform vec3 FogDistances;");
  }
  // PC: no water detail shader (item 8, BuildPixelSource)
  if (flags & SHADERFLAG_COLOR2) {
    VTX("attribute vec4 Color2;");
    VTX("uniform lowp float ColorInterp;");
  }
  // two tests as in BuildPixelSource: the original's line 509 test reuses this
  // one's `flags & SHADERFLAG_VERTEXCOLOR`
  if ((flags & SHADERFLAG_VERTEXCOLOR) || (flags & SHADERFLAG_LIGHTING))
    VTX("varying lowp vec4 Out_Color;");
  // PC: PC's custom pipelines' (gl2toes2/ImplPCPipes.cpp): the env map's
  // texture transform as three rows (u, v and the projection's divisor) and the
  // specular light (its direction to the light, the material's specular times
  // the light's, and the light's ambient, diffuse and the material's power)
  if (flags & SHADERFLAG_PCENVMAPS) {
    VTX("uniform vec4 PCEnvU;");
    VTX("uniform vec4 PCEnvV;");
    VTX("uniform vec4 PCEnvW;");
    VTX("varying mediump vec3 Out_PCEnv;");
    if (flags & SHADERFLAG_PCENVMAP2)
      VTX("attribute vec2 TexCoord1;");
    // PS2 Visuals (#5791): the pass's colour (x) and kind (y: 1 the specular
    // map), the pixel shader's uniform too
    if ((flags & SHADERFLAG_PS2SHINE) == SHADERFLAG_PS2SHINE)
      VTX("uniform lowp vec4 PCEnvCombine;");
    // perf (#5791): the fused draw's second pass
    if (RQ_PS2SHINE_FUSED(flags)) {
      VTX("uniform vec4 PS2ShineU;");
      VTX("uniform vec4 PS2ShineV;");
      VTX("uniform vec4 PS2ShineW;");
      VTX("uniform lowp vec4 PS2ShineCombine;");
      VTX("varying mediump vec3 Out_PS2Shine;");
    }
  }
  // PS2 Visuals (#5791): the building colour's ambient term and largest value
  // (PCEnvU) and the material's colour (PCEnvV), never with an env map
  if ((flags & SHADERFLAG_PS2BUILDING) && !(flags & SHADERFLAG_PCENVMAPS)) {
    VTX("uniform vec4 PCEnvU;");
    VTX("uniform vec4 PCEnvV;");
  }
  // #6025: the shadow map's caster depth and receiver position
  if (flags & SHADERFLAG_SHADOWCASTER)
    VTX("varying highp float Out_ShadowDepth;");
  if (flags & SHADERFLAG_SHADOWMAP) {
    VTX("uniform mat4 ShadowMatrix;");
    VTX("uniform vec4 ShadowParams;");
    VTX("uniform vec4 ShadowLight;");
    VTX("varying highp vec4 Out_ShadowPos;");
    VTX("varying mediump float Out_ShadowFacing;");
  }
  if (flags & SHADERFLAG_PCSPECULAR) {
    VTX("uniform vec3 PCSpecDirection;");
    VTX("uniform vec3 PCSpecColor;");
    VTX("uniform vec3 PCSpecLight;");
    VTX("varying lowp vec3 Out_PCSpec;");
  }

  VTX("void main() {");
  {
    if (flags & SHADERFLAG_INSTANCED)
      VTX("\tmat4 ObjMatrix = mat4(InstanceMatrix0, InstanceMatrix1, "
          "InstanceMatrix2, InstanceMatrix3);");
    if (flags & SHADERFLAG_SKIN) {
      VTX("\tivec4 BlendIndexArray = ivec4(BoneIndices);");
      VTX("\tmat4 BoneToLocal;");
      VTX("\tBoneToLocal[0] = Bones[BlendIndexArray.x*3] * BoneWeight.x;");
      VTX("\tBoneToLocal[1] = Bones[BlendIndexArray.x*3+1] * BoneWeight.x;");
      VTX("\tBoneToLocal[2] = Bones[BlendIndexArray.x*3+2] * BoneWeight.x;");
      VTX("\tBoneToLocal[3] = vec4(0.0,0.0,0.0,1.0);");
      VTX("\tBoneToLocal[0] += Bones[BlendIndexArray.y*3] * BoneWeight.y;");
      VTX("\tBoneToLocal[1] += Bones[BlendIndexArray.y*3+1] * BoneWeight.y;");
      VTX("\tBoneToLocal[2] += Bones[BlendIndexArray.y*3+2] * BoneWeight.y;");
      VTX("\tBoneToLocal[0] += Bones[BlendIndexArray.z*3] * BoneWeight.z;");
      VTX("\tBoneToLocal[1] += Bones[BlendIndexArray.z*3+1] * BoneWeight.z;");
      VTX("\tBoneToLocal[2] += Bones[BlendIndexArray.z*3+2] * BoneWeight.z;");
      if (flags & SHADERFLAG_SKIN4WEIGHTS) {
        VTX("\tBoneToLocal[0] += Bones[BlendIndexArray.w*3] * BoneWeight.w;");
        VTX("\tBoneToLocal[1] += Bones[BlendIndexArray.w*3+1] * BoneWeight.w;");
        VTX("\tBoneToLocal[2] += Bones[BlendIndexArray.w*3+2] * BoneWeight.w;");
      }
      VTX("\tvec4 WorldPos = ObjMatrix * (vec4(Position,1.0) * BoneToLocal);");
    } else
      VTX("\tvec4 WorldPos = ObjMatrix * vec4(Position,1.0);")

    if (flags & SHADERFLAG_RENDERSPHERE) {
      VTX("    vec3 ReflVector = WorldPos.xyz - CameraPosition.xyz;");
      VTX("\tvec3 ReflPos = normalize(ReflVector);");
      VTX("    ReflPos.xy = normalize(ReflPos.xy) * (ReflPos.z * 0.5 + 0.5);");
      VTX("\tgl_Position = vec4(ReflPos.xy, length(ReflVector) * 0.002, 1.0);");
    } else {
      VTX("\tvec4 ViewPos = ViewMatrix * WorldPos;");
      VTX("\tgl_Position = ProjMatrix * ViewPos;");
    }
    // #6025: GL's depth (the Vulkan GLSL's remap is after main's last line),
    // 0 to 1, of the map's orthographic projection
    if (flags & SHADERFLAG_SHADOWCASTER)
      VTX("Out_ShadowDepth = gl_Position.z / gl_Position.w * 0.5 + 0.5;");
    // #6025: the receiver's point in the map (0 to 1 in x, y and depth),
    // moved along its world normal by ShadowParams.y (none without normals:
    // the attribute is 0 then), and how much it faces the light (1 without
    // normals)
    if (flags & SHADERFLAG_SHADOWMAP) {
      if (flags & SHADERFLAG_SKIN)
        VTX("vec3 sN = mat3(ObjMatrix) * (Normal * mat3(BoneToLocal));")
      else
        VTX("vec3 sN = (ObjMatrix * vec4(Normal, 0.0)).xyz;")
      VTX("float sLen = length(sN);");
      VTX("vec3 sUnit = sLen > 0.0001 ? sN / sLen : vec3(0.0);");
      VTX("Out_ShadowFacing = sLen > 0.0001 ? dot(sUnit, ShadowLight.xyz) : "
          "1.0;");
      VTX("vec4 sP = ShadowMatrix * vec4(WorldPos.xyz + sUnit * "
          "ShadowParams.y, 1.0);");
      VTX("Out_ShadowPos = vec4(sP.xyz / sP.w * 0.5 + 0.5, gl_Position.w);");
    }

    if (flags & SHADERFLAG_LIGHTING) {
      if ((flags & (SHADERFLAG_ALPHATEST | SHADERFLAG_CAMERANORMALS)) ==
              (SHADERFLAG_ALPHATEST | SHADERFLAG_CAMERANORMALS) &&
          (flags & SHADERFLAG_DIRLIGHTS))
        VTX("vec3 WorldNormal = normalize(vec3(WorldPos.xy - "
            "CameraPosition.xy, 0.0001)) * 0.85;")
      else if (flags & SHADERFLAG_SKIN)
        VTX("vec3 WorldNormal = mat3(ObjMatrix) * (Normal * "
            "mat3(BoneToLocal));")
      else
        VTX("vec3 WorldNormal = (ObjMatrix * vec4(Normal,0.0)).xyz;")
    } else if (flags & (SHADERFLAG_PCENVMAP | SHADERFLAG_PCSPECULAR))
      // PC: D3D9's camera-space normal is there unlit too (PC's buildings are
      // prelit and unlit)
      VTX("vec3 WorldNormal = (ObjMatrix * vec4(Normal,0.0)).xyz;")
    else if (flags & (SHADERFLAG_ENVMAP | SHADERFLAG_REFLECTION))
      VTX("vec3 WorldNormal = vec3(0.0, 0.0, 0.0);")

    // PC: the env map's texture coordinates (gl2toes2/ImplPCPipes.cpp): D3D9's
    // camera-space normal is the view space's with z the other way
    // (D3DTSS_TCI_CAMERASPACENORMAL, as _rwD3D9CameraBeginUpdate's view
    // matrix), or the second texture coordinates as (u, v, 1), through the
    // transform's rows
    // PS2 Visuals (#5791): the PS2's VU1 program's texture coordinates
    // (VehicleShinePS2Pass): an environment map's from the object-space normal
    // through PCEnvU and PCEnvV plus the second texture coordinates through
    // PCEnvW; the specular map's from the normal taken into the camera's space
    // by the three rows' xyz and the light's direction there (their w),
    // reflected, with Out_PCEnv.z 0 where the reflection goes away from the
    // camera
    // perf (#5791): the fused draw (RQShader.h's RQ_PS2SHINE_FUSED) works
    // out both of its passes' coordinates, the second's from the PS2Shine
    // uniforms into Out_PS2Shine
    if ((flags & SHADERFLAG_PS2SHINE) == SHADERFLAG_PS2SHINE) {
      BuildShinePassVertex("PCEnv", "Out_PCEnv");
      if (RQ_PS2SHINE_FUSED(flags))
        BuildShinePassVertex("PS2Shine", "Out_PS2Shine");
    } else if (flags & SHADERFLAG_PCENVMAPS) {
      if (flags & SHADERFLAG_PCENVMAP2)
        VTX("vec4 pcEnvIn = vec4(TexCoord1, 1.0, 1.0);")
      else
        VTX("vec4 pcEnvIn = vec4((ViewMatrix * vec4(WorldNormal, 0.0)).xyz * "
            "vec3(1.0, 1.0, -1.0), 1.0);")
      VTX("Out_PCEnv = vec3(dot(pcEnvIn, PCEnvU), dot(pcEnvIn, PCEnvV), "
          "dot(pcEnvIn, PCEnvW));");
    }

    // PC: D3D9's specular from one directional light with a viewer at infinity
    // (D3DRS_LOCALVIEWER FALSE): the half vector of the direction to the light
    // and to the viewer in view space, where nothing faces away from it
    if (flags & SHADERFLAG_PCSPECULAR) {
      VTX("vec3 pcN = normalize((ViewMatrix * vec4(WorldNormal, 0.0)).xyz);");
      VTX("vec3 pcL = normalize((ViewMatrix * vec4(PCSpecDirection, "
          "0.0)).xyz);");
      VTX("vec3 pcH = normalize(pcL + vec3(0.0, 0.0, 1.0));");
      VTX("Out_PCSpec = dot(pcN, pcL) > 0.0 ? PCSpecColor * pow(max(dot(pcN, "
          "pcH), 0.0), PCSpecLight.z) : "
          "vec3(0.0);");
    }

    if (!RQHasCap(RQC_LowMemory) && (flags & SHADERFLAG_FOG))
      // PC: D3D9's linear table fog over the depth (D3DRS_FOGTABLEMODE with
      // W-based fog, the eye-space z that gl_Position.w is), from the camera's
      // fog plane to its far plane, to full fog (Android's was the distance
      // from the camera, clamped to 0.90: docs/linux-port.md's Android
      // differences, item 7). Table fog is computed per pixel, so the vertex
      // passes the unclamped ratio, linear in eye z and so exact when
      // interpolated, and the pixel clamps it: clamped here, a triangle
      // reaching nearer than the fog plane (the ground under clear weather's
      // fog plane of hundreds of units) was fogged across its whole width
      VTX("Out_FogAmt = (gl_Position.w - FogDistances.x) * FogDistances.z;");

    if (flags & SHADERFLAG_TEXTURE) {
      char texSrcBuffer[256];
      if (flags & SHADERFLAG_TEXCOORDPROJECTED)
        snprintf(texSrcBuffer, 256, "TexCoord0.xy / TexCoord0.w");
      else if (flags & SHADERFLAG_TEXCOORDFIXED)
        snprintf(texSrcBuffer, 256, "TexCoord0 / 512.0");
      else
        snprintf(texSrcBuffer, 256, "TexCoord0");
      if (flags & SHADERFLAG_TEXMATRIX)
        VTX("Out_Tex0 = (NormalMatrix * vec3(%s, 1.0)).xy;", texSrcBuffer)
      else
        VTX("Out_Tex0 = %s;", texSrcBuffer)
    }

    if (flags & (SHADERFLAG_ENVMAP | SHADERFLAG_REFLECTION)) {
      VTX("vec3 reflVector = normalize(WorldPos.xyz - CameraPosition.xyz);");
      VTX("reflVector = reflVector - 2.0 * dot(reflVector, WorldNormal) * "
          "WorldNormal;");
      if (flags & SHADERFLAG_REFLECTION)
        VTX("Out_Refl = reflVector;")
      else
        // PC: matfx's environment map (the only SHADERFLAG_ENVMAP user in the
        // port) as PC's D3D9 one (effectPipesD3D9.c's
        // ApplyEnvMapTextureMatrix): the camera-space normal through its
        // texture matrix, x * 0.5 + 0.5, y * -0.5 + 0.5 (was Android's
        // vec2(length(reflVector.xy), reflVector.z * 0.5 + 0.25))
        VTX("Out_Tex1 = (ViewMatrix * vec4(WorldNormal, 0.0)).xy * vec2(0.5, "
            "-0.5) + vec2(0.5, 0.5);")
    }

    char colorSource[512];
    if (flags & SHADERFLAG_COLOR2) {
      VTX("lowp vec4 InterpColor = mix(GlobalColor, Color2, ColorInterp);");
      strcpy(colorSource, "InterpColor");
    } else
      strcpy(colorSource, "GlobalColor");

    // PC: D3D9's fixed-function lighting (the D3DMATERIAL9 that
    // RwD3D9SetSurfaceProperties sets, D3D9lights.c's lights): the emissive and
    // ambient terms, each the material's or the vertex colour
    // (D3DRS_COLORVERTEX with D3DMCS_COLOR1: COLORMATERIAL, as ambient with
    // COLORMATERIALAMBIENT), the ambient times D3DRS_AMBIENT
    // (AmbientLightColor), each light's diffuse times the material's,
    // saturated, and the material's diffuse alpha (D3DRS_DIFFUSEMATERIALSOURCE
    // is D3DMCS_MATERIAL). Android's added the vertex colour ×1.5, multiplied
    // the ambient by the material's diffuse and kept the vertex alpha
    // (docs/linux-port.md's Android differences, item 2)
    if (flags & SHADERFLAG_LIGHTING) {
      const bool colorAmbient = (flags & SHADERFLAG_COLORMATERIAL) &&
                                (flags & SHADERFLAG_COLORMATERIALAMBIENT);
      const bool colorEmissive = (flags & SHADERFLAG_COLORMATERIAL) &&
                                 !(flags & SHADERFLAG_COLORMATERIALAMBIENT);
      VTX("vec3 matAmbient = %s%s;",
          colorAmbient ? colorSource : "MaterialAmbient", ".xyz");
      VTX("vec3 Out_LightingColor = %s%s + AmbientLightColor * matAmbient;",
          colorEmissive ? colorSource : "MaterialEmissive", ".xyz");
      if (SHADERFLAG_DIRLIGHTCOUNT(flags)) {
        VTX("vec3 lightDiffuse = vec3(0.0);");
        for (unsigned int i = 0; i < SHADERFLAG_DIRLIGHTCOUNT(flags); i++) {
          char direction[32];
          strcpy(direction, DirLightName(i, "Direction"));
          VTX("lightDiffuse += max(dot(%s, WorldNormal), 0.0) * %s;", direction,
              DirLightName(i, "DiffuseColor"));
        }
        VTX("Out_LightingColor += lightDiffuse * MaterialDiffuse.xyz;");
      }
      // PC: the specular light's own ambient and diffuse (PC's car pipeline
      // enables it as light 1, a D3DLIGHT9 with all three colours)
      if (flags & SHADERFLAG_PCSPECULAR)
        VTX("Out_LightingColor += PCSpecLight.x * matAmbient + "
            "max(dot(PCSpecDirection, WorldNormal), 0.0) * "
            "PCSpecLight.y * MaterialDiffuse.xyz;");
      VTX("Out_Color = vec4(clamp(Out_LightingColor, 0.0, 1.0), "
          "MaterialDiffuse.w);");
    } else if ((flags & SHADERFLAG_PS2BUILDING) &&
               (flags & SHADERFLAG_VERTEXCOLOR)) {
      // PS2 Visuals (#5791): the PS2's building colour
      // (src/Game/Pipes/BuildingLightingPS2.h): the prelit colour kept under
      // 230/255, times the material's, plus the ambient term, at most
      // PCEnvU.w, halved for the varying (the pixel doubles it)
      VTX("vec3 ps2Colour = min(%s.xyz, vec3(%.6f)) * PCEnvV.xyz + PCEnvU.xyz;",
          colorSource, 230.0 / 255.0);
      VTX("Out_Color = vec4(min(ps2Colour, vec3(PCEnvU.w)) * 0.5, %s.w * "
          "PCEnvV.w);",
          colorSource);
    } else if (flags & SHADERFLAG_VERTEXCOLOR)
      VTX("Out_Color = %s;", colorSource)
  }
  VTX("}");
}

const char *contrastVShader = "precision highp float;"
                              "attribute vec3 Position;"
                              "attribute vec2 TexCoord0;"
                              "varying mediump vec2 Out_Tex0;"
                              "varying mediump float Out_Z;"
                              "void main() {"
                              "\tgl_Position = vec4(Position.xy, 0.0, 1.0);"
                              "\tOut_Z = Position.z;"
                              "\tOut_Tex0 = TexCoord0;"
                              "}";

const char *contrastPShader =
    "precision mediump float;"
    "uniform sampler2D Diffuse;"
    "varying mediump vec2 Out_Tex0;"
    "uniform mediump vec3 ContrastMult;"
    "uniform mediump vec3 ContrastAdd;"
    "void main(){"
    "\tgl_FragColor = texture2D(Diffuse, Out_Tex0);"
    "\tgl_FragColor.xyz = gl_FragColor.xyz * ContrastMult + ContrastAdd;"
    "}";

const char *gradingPShader = "precision mediump float;"
                             "uniform sampler2D Diffuse;"
                             "varying mediump vec2 Out_Tex0;"
                             "uniform mediump vec4 RedGrade;"
                             "uniform mediump vec4 GreenGrade;"
                             "uniform mediump vec4 BlueGrade;"
                             "void main(){"
                             "\tvec4 color = texture2D(Diffuse, Out_Tex0);"
                             "\tgl_FragColor.x = dot(color, RedGrade);"
                             "\tgl_FragColor.y = dot(color, GreenGrade);"
                             "\tgl_FragColor.z = dot(color, BlueGrade);"
                             "}";

const char *blurPShader =
    "precision mediump float;"
    "uniform sampler2D Diffuse;"
    "varying mediump vec2 Out_Tex0;"
    "varying mediump float Out_Z;"
    "uniform mediump vec4 RedGrade;"
    "uniform mediump vec4 GreenGrade;"
    "uniform mediump vec4 BlueGrade;"
    "void main(){"
    "\tvec4 color = texture2D(Diffuse, Out_Tex0) * 0.25;"
    "   mediump vec2 dist = vec2(0.001, 0.001) * Out_Z;"
    "\tcolor += texture2D(Diffuse, Out_Tex0 + dist) * 0.175;"
    "\tcolor += texture2D(Diffuse, Out_Tex0 - dist) * 0.175;"
    "\tcolor += texture2D(Diffuse, Out_Tex0 + vec2(dist.x, -dist.y)) * 0.2;"
    "\tcolor += texture2D(Diffuse, Out_Tex0 + vec2(-dist.x, dist.y)) * 0.2;"
    "\tgl_FragColor.x = dot(color, RedGrade);"
    "\tgl_FragColor.y = dot(color, GreenGrade);"
    "\tgl_FragColor.z = dot(color, BlueGrade);"
    "}";

const char *shadowResolvePShader =
    "precision mediump float;"
    "uniform sampler2D Diffuse;"
    "varying mediump vec2 Out_Tex0;"
    "uniform mediump vec4 RedGrade;"
    "void main(){"
    "\tvec4 color = texture2D(Diffuse, Out_Tex0);"
    "\tgl_FragColor = vec4(0, 0, 0, (1.0 - color.x) * RedGrade.a);"
    "}";

bool RQShader::BuildSource(unsigned int flags, const char **pixelSource,
                           const char **vertexSource) {
  pixelSrc.Reset();
  vertexSrc.Reset();
  BuildPixelSource(flags);
  BuildVertexSource(flags);
  *pixelSource = pixelSrc.shaderSrc;
  *vertexSource = vertexSrc.shaderSrc;
  return true;
}
