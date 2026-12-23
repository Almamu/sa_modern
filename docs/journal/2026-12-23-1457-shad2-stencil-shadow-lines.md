# 2026-12-23: stencil shadows end at the first surface along their own line (#5788, third part, draft #5805)

**Done**
- #5805 replaces #5804's floor. Each point of a building's or object's stencil shadow volume now ends 1.5 m past the
  first building or ground along its own line from the light (`CWorld::ProcessLineOfSight`, buildings only, the
  object itself left out), never longer than PC's. The lengths are kept per object and cast again when the light
  turns about 1.8° or the object moves 5 cm.
- **The floor stays as a fallback.** A point whose line meets nothing ends at #5804's floor, and so do the points not
  cast yet. A new object's shadow is therefore drawn from its first frame, with #5804's look, and refined as its lines
  are cast.
- **Lines a frame: 128 (was 384).** At 384 the worst frame's stencil shadow time after a scene starts was 3.2-4.4 ms
  against main's 0.5-1.1 ms. At 128 it is 2.3-3.0 ms (main 0.5-3.1 ms in the same batch).

**Why lines meet nothing** (SF's Calton Heights at 19:00, and the first frames in LS before the scene is applied)
- A scratch log walked each missed line in 2 m steps, testing for ground above and below each step. Every miss runs
  under the ground for its whole length, so its end never shows:
  - **It starts in the ground.** Most SF misses: trunk points of `veg` trees sunk into the slope, or a foot between a
    path's collision and the ground's collision under it (ground 0.1 m above the start and 0.6 m below).
  - **It slips in through a seam.** The rest: the line starts 0.5-1 m above the ground and crosses its plane exactly
    at a triangle's edge, where the next piece of ground is another model or a kerb with no riser in the collision.
- `CCollision::ProcessLineTriangle` is two-sided and was not at fault. A vertical line at the same place hits the
  same model; a 2 m slanted line across the seam hits nothing.
- The floor fallback is right for these lines. No other fix was needed.

**Frame rate** (x86-64 port, RX 5700 XT, the user's sa.ini at 2560×1440: DrawDistance 4, VisualFXQuality 3, AA 4)
- Downtown LS at 17:00, a 10 m/s walk, 3 runs per build per renderer, after the leaked headless sways were cleared
  (see Learned).
- The scene hook's settle window (frames 100-200 after the scene is applied):
  - Vulkan: main 285.0 fps, the PR 284.5 fps;
  - GLES2: main 346.2 fps, the PR 339.3 fps.
- The spread between runs is 328-360 fps, so there is no drop. The earlier single runs' drop (92 against 123 fps)
  was on lavapipe, and it does not repeat.
- `CStencilShadows__Process` time:
  - steady state: main 0.076 ms, the PR 0.045 ms (no ground test each time a volume is rebuilt);
  - the first 480 frames: about equal (Vulkan 0.139 against 0.143 ms, GLES2 0.126 against 0.117 ms).

**Evidence**
- Four spots, main (with #5804) against the PR:
  - the Queens tunnel at 00:00;
  - the Calton Heights slope's trees at 19:00;
  - a rooftop billboard (`BillBd2`, 1864, -1274, 41) at 17:00, whose volume the PR takes 11 m below #5804's floor;
  - the King's crossing at 12:00.
- No visible difference at any of them: at most about 200 pixels differ at 3% fuzz, and those are swaying trees and wires.
- A pre-#5804 build (PC's length) looks the same as main at the slope, the billboard and King's too. Those objects'
  stencil volumes darken the objects themselves (an amplified on/off difference shows that) but no ground near
  them. PC's stencil shadows only show where volumes come out unbalanced, as in the tunnel's bands. So #5804's cut
  was not visible at these spots, and the PR has nothing visible to restore there.

**Learned**
- The shad1 run harness left each run's headless sway and swaybg behind: the sway wrapper forks them, and stopping
  the wrapper does not stop them. About 45 pairs had built up. They were killed by PID, and `run.py` now starts sway
  and the game in sessions of their own and kills the whole process group.

**Decided**
- The PR stays a draft for the user to judge in game: it changes nothing visible at the spots tried, it costs a little
  more on the worst frame after a scene starts, and it costs less in the steady state.
