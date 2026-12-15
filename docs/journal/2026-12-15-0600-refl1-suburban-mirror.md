# 2026-12-15: SubUrban's mirror shows the reflection again (refl1, #5697, #4427)

The user, Linux x86-64 port on Vulkan (RADV, RX 5700 XT), current main: "the reflection on a [SubUrban] looks wrong on
vulkan".

**What it was.** The mirror at the end of the SubUrban shops' changing corridor (interior 1, `cull.ipl`'s mirror zone at
206, -43; the plane x = 216) showed a squashed, sideways picture of the reflection buffer with black around it, where
PC shows the corridor reflected with CJ in it. GL ES and Vulkan (RADV and lavapipe) were the same: it isn't Vulkan's;
the user plays on Vulkan.

**Cause.** `CMirrors::RenderMirrorBuffer` draws the reflection (`pBuffer`) over the whole screen first, then for
SubUrban alone an Im3D quad on the mirror's plane with vertex alpha off, `SRCBLEND ZERO` and `DESTBLEND ONE`, so that
only its depth is written and the shop behind the mirror isn't drawn over the reflection. The texture is still
`pBuffer` (an 888 camera texture, no alpha). On PC the colour stays as it was because D3D9's Im3D submit
(`nodeD3D9SubmitNoLight.c`'s `rxD3D9SubmitNode`) turns vertex alpha blending on for any draw not flagged
`rwIM3D_ALLOPAQUE`, whatever the caller set, and leaves it on. The port's Im3D submit (Android's
`nodeOpenGLSubmitNoLight.cpp`) kept the caller's state: blending off, the quad painted `pBuffer` (U along the height,
V along the width) over the reflection.

**Fix.** The port's Im3D submit sets `rwRENDERSTATEVERTEXALPHAENABLE` as D3D9's does: on unless the transform was
flagged `rwIM3D_ALLOPAQUE`, and left so. It is RenderWare's driver, shared by every port renderer (GL ES, Vulkan,
Metal, the Windows GL and Vulkan exes).

**Checked** (x86-64 port with the scene hook, isolated user and XDG folders, `GTASA_PORT_SELECT=skip`; the camera in the
corridor facing the mirror, 12:00): before and after on RADV (SDL offscreen with /dev/dri, and 2560x1440 on a private
headless weston + Xwayland), lavapipe and GL ES on radeonsi, and with a copy of the user's sa.ini (MSAA 4, FXAA, Smooth
Gradients, very high effects). The reference is the Windows x86 exe's D3D9 on the GTX 1050 laptop, the same scene
through the hook: after the fix the three port renderers show its reflection (the corridor, CJ and the shop beyond).
Other scenes (Grove Street noon and night, a car close up, the 24/7, the restaurant, Four Dragons, rain, shadows) were
taken before and after on RADV to check the wider change: the same frames, apart from what moves by itself (the casino's
lights, the rain's grain).

Along the way: the laptop's game stopped at "no sound card" when started by a scheduled task this time; OpenAL Soft's
`ALSOFT_DRIVERS=null` in the run's environment got past it.
