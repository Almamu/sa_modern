# 2026-12-30: the Graphics Preset row (gfx1, #6026 step 3)

**Done** (the user's table and rules, 2026-12-29). Graphics' first row is **Graphics Preset**: Very Low, Low, Medium
(Original), High, Ultra and Max. It sets every row of Graphics and View Distance at once, and nothing else. Screen
(Render Scale, the frame limiter) and Visual Style (PS2 Visuals, Vector Map and Icons) are left as they are.
- **Using it.** Left and right choose a preset, and Enter or a click applies it, as Anti Aliasing's row does: stepping
  through the presets doesn't reset the device on the way.
- **What it shows.** The row has no key of its own. It shows the preset the settings are, or **Custom** when they're
  none of them (Frontend_PC.cpp's `GetGraphicsPreset`, one table, `GraphicsPresets`). Changing any of its rows by hand
  therefore shows Custom.
- **Mip Mapping** only changes from the start-up menu, as its own row does. Every preset has it on.

**Medium (Original)** is PC 1.0 at Visual FX Very High with PC's other defaults: Draw Distance 1.2, no antialiasing,
mip mapping on, and Draw Into Fog and Grass Distance at PC's (off). The one deliberate exception is Smooth Gradients,
which is on at Medium and above (the user's choice, 2026-12-30) and off only at Low and Very Low. **A new sa.ini starts
at it**, also the user's choice: the defaults of `DrawDistanceToFog` and `GrassDistance` are now 0, and
`SmoothGradients` stays 1. An existing sa.ini keeps its values, and shows Custom when they match no preset (the old
defaults don't, because of Draw Into Fog and Grass Distance).

- **Low and Very Low** are PC at Visual FX Medium and Low; Very Low also has no shadows and the shortest draw
  distance.
- **High** is PC's menu at its most (its slider's 1.8, MSAA 4X) plus the port's additions that keep the look.
- **Ultra and Max** go further.
- Ultra and Max take Shadow Quality's shadow map (#6039): High and Very High. Until #6026's last step lands, High,
  Ultra and Max use Medium for Particle and Reflection Quality.
- The numbers above Medium are first guesses. tools/bench.py should measure them (#6005), which this work doesn't.

**Checked.**
- **Medium against main at the same settings:** Grove Street with main at FX Very High, Smooth Gradients on and the PC
  values above, and this branch with a new sa.ini. Not a pixel differs on the ground, in the shadows, the grass or the sky.
- **Menu shots** in both styles (a scratch hook opens the page, never committed): Medium (Original) on a new sa.ini,
  Custom after a change, and High chosen and applied.
- `ctest -R user_settings`.
