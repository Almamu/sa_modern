# 2026-12-27: the Dune's square shadow and its headlight pools under it (dune1, #5948)

**Done.**
- **Shadow:** `CStencilShadowObject::Init` finds the holes in a vehicle's shadow mesh once, when the vehicle gets its
  stencil shadow (`FindStencilShadowMeshCaps`), and `BuildVehicleStencilShadowVolume` builds the volume from the mesh's
  triangles plus the caps that close them. A mesh whose open edges don't form simple loops is left as it was.
- **Headlights:** `CVehicle::DoHeadLightReflectionTwin` sizes the light pool from `Abs(x)` of the headlights dummy, as
  `DoHeadLightReflectionSingle` already does.

**Learned.**
- **Both are bugs in the original game data, not in the ports.** PC 1.0, the PS2 and Android have the same code. The
  Dune's DFF has the same dummies on PC and the PS2 (only PC has stencil shadows).
- **The square** is a leak in the Dune's stencil shadow volume. PC draws stencil shadows depth-fail
  (`RenderStencilShadows`: back faces increment, front faces decrement where the depth test fails). That only works for
  a closed volume. The Dune's COL3 shadow mesh (`duneride.dff`, 468 triangles, 274 points) has a hole: a 2.14 × 1.97 m
  rectangle at y 1.27 where the cab meets the cargo box. Its six open edges join points 17, 19, 21, 27, 25 and 23.
  Wherever the hole falls on screen, the count comes out wrong, so a square shows over the ground, walls and the Dune
  itself. Monster and Sandking have closed meshes. Of the 209 vehicle DFFs, 23 have open edges that make simple loops
  (small holes, closed with 1-12 caps). 31 have open edges that don't (mostly triangles wound the wrong way), and
  those are left alone.
- **The pools:** the Dune's `headlights` dummy is the only one at a negative x (-0.821, on the left). `Twin`
  multiplies x by 4 for the pool's width, then derives its length and its shift ahead of the lights from that width.
  All three came out negative, so the pool landed 2.5 m behind the truck's middle.

**Checked** (x86-64 headless Linux port with the scene hook, sway headless, scratch HOME, XDG and GTASA_USER_DIR, no
input devices; a Dune in Grove Street with sa.ini's graphics settings copied, VisualFXQuality 3):
- **Before:** Vulkan and GL ES 2 by day: the square leaks over the ground in front of the camera. At night, with the
  engine and lights forced on: the pool lies under the truck.
- **After:** no square on either renderer (the Dune gets 4 caps). The pool lies in front of the truck, as the
  Sandking's does. Monster and Sandking look the same as before.
- clang 21.1.8 with warnings as errors, and clang-tidy, found nothing in the two files.
- Frames: the wiki's `images/5948/`.
