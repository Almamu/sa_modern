# 2026-12-27: the flamethrower's stream shows at high frame rates (flame1, #5978)

**Done.**
- **#5978:** `CWeapon::Update`'s READY case stops an area weapon's effect (flamethrower, spray can, extinguisher) only
  once its last shot (`m_nTimer`, which `Fire` keeps for them, `IsAreaEffectShotDue`) is more than
  2 × `AREA_WEAPON_SHOT_INTERVAL_MS` (80 ms) old. Other weapons are unchanged. So is the weapon state.

**Learned.**
- **The cause isn't in the renderer.** The report came with Vulkan at 2560x1440 and PS2 Visuals on, but the flames
  are missing with PS2 Visuals off, on GL ES 2 and on v0.3.2 too. A flamethrower FX played on its own (the hook's
  `DoWeaponEffect` at a fixed spot) draws fine. At 25 fps (`GTASA_SCENE_FPS=25`) CJ's stream shows; uncapped
  (70-130 fps) it doesn't.
- **Traced at ~100 fps:** `CTaskSimpleUseGun` fires a continuous-fire weapon on every second frame. `Fire` gives an
  area weapon no timer, so the frame after a shot `Update` moves it FIRING → READY. The next frame, `Update`'s default
  case calls `StopWeaponEffect` just before that frame's `Fire` → `FireAreaEffect` → `DoWeaponEffect` makes a new
  system: 122 kills in 124 shots over 2.5 s. Each system lived two frames, too short for its particles to build up.
  At PC's 25 fps `Fire` comes every frame, so the READY case is only reached after the trigger is let go.
- **Why 80 ms:** while firing, a shot is due in each new 40 ms of the clock, so the last due shot is never more than
  40 ms plus the gap between shots old (≤ 60 ms at 50 shots a second). At 25 fps, the effect ends on the second frame
  after the last shot, as PC's does (or one frame later when the frame is a touch over 40 ms).
- **No new member.** `CWeapon` is part of `CPed` and of the saves, so the last shot's time already kept in `m_nTimer`
  serves.

**Checked** (x86-64 headless Linux port with the scene hook, sway headless, scratch HOME, XDG and GTASA_USER_DIR, no
input devices; CJ given the flamethrower in Grove Street, Left Ctrl held):
- **Before:** Vulkan with PS2 Visuals on (~126 fps) and off (~131 fps): no stream, only the ground fires. v0.3.2's
  source with the same hook (~70 fps): the same. Capped at 25 fps: the stream shows.
- **After:** Vulkan ~99 fps and GL ES 2 at 2560x1440 ~90 fps: the stream shows. One kill in 5 s of firing, 87 ms
  after Left Ctrl is let go.
- Frames: the wiki's `images/5978/`.
