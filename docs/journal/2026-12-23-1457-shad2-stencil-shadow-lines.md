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

## Later the same day: the user's reports, closed volumes and a measured end (04f184eb3)

**What the user saw** (main + #5796 + #5799 + #5801 + #5805 at 2b0dc9bc2, Vulkan):
- shadows through walls and ground;
- a dark wedge with a straight lower edge over a hedge, and on the parapet beside it;
- two shadows that "subtract" where they overlap.

Two exact views came from their running game through a scratch hook: camera position, look, time and weather. I
reproduced both headless in six builds: PC length, main (#5804), #5805 at 2b0dc9bc2 + #5796, the same with a scratch
switch for closed volumes, the final code, and stencil shadows off.

**The open-volume cause**
- PC's building volume builder joins only the outline of the triangles facing away from the light to the far cap, and
  makes the far cap from the other triangles pushed away. That is a closed volume only for a closed shadow mesh, and
  many aren't. The far cap's open edges got no sides, so the z-fail count leaked onto whatever lay near the volume's
  end:
  - hard-edged dark patches;
  - pale cut-outs where two shadows meet, like #5804's pale V on the trench's road;
  - a quadrilateral on the tunnel's parapet at 01:48 (the user's second view).
- The length decides where the leak lands. PC's 90 m put it deep underground. #5804's floor and #5805's 1.5 m put it
  right next to the object, so the user saw it "much closer now".
- The ports' stencil mapping is not at fault. The ops (INCR/DECR wrap), the compare (LESSEQUAL with ref 1), the two
  cull passes and the depth state all match D3D9's. #5796's far plane changes nothing here.

**The fix**
- **Closed volumes:** the far cap is now the same triangles as the near cap, pushed away and turned round. That closes
  the volume for any mesh, and shades the same for a closed one.
  - In the user's second view, the parapet's patch goes: 34 pixels differ from stencil off, against 345 with main.
  - The user tested 04f184eb3 in their game: "the fix works for the shadows".
- **A measured end:** a second line goes on from the surface hit to where the line leaves it (the next surface met
  from behind; surfaces met from the front on the way, such as a road laid on the ground, are passed through). The
  point ends halfway there, 1.5 m at most, so it can't reach through a thin parapet, roof or slab.
  - A line that starts inside something ends 5 cm before that thing's far side.
  - Around the tunnel, about 5% of lines end short of 1.5 m: wires against telegraph poles and walls, and oaks over
    1 m slabs. About 0.7% start inside something.

**Not stencil shadows**
- The patches the user pointed at in both views, on the road ahead of CJ and on the pavement behind him toward the
  wall, are CJ's own real-time shadow from the street lamp. They are there with the stencil shadows off and in a
  build from before #5800, and they go when CJ is moved 40 m away. PC's look.
- Inside the tunnel at 20:11, nothing is drawn by the stencil shadows in any build. The dark line along the wall top
  under the ceiling is there with them off: it's the texture.
- The slab over the tunnel is 3.4-9 m thick inside, thinning to about 2.4 m at the north-east mouth (-2395, 260).

**Learned**
- A volume's end has to sit inside solid matter, and the volume has to be closed. With an open volume, a z-fail
  stencil shadow shows wherever the open part's back faces lie behind something visible.

**Frame rate with 04f184eb3** (the same batch as above, 3 runs each)
- One round ran while the user played on the same GPU. It was dropped and run again.
- Settle window:
  - Vulkan: main 287.4 fps, #5805 293.0 fps;
  - GLES2: main 330.7 fps, #5805 342.7 fps.
- `CStencilShadows__Process`:
  - steady: main 0.075 ms, #5805 0.044 ms;
  - first 480 frames: about equal (0.139/0.141 against 0.145/0.133 ms);
  - worst frame: 1.7-3.9 ms against main's 0.6-3.0 ms.

## Later still: overhead cables, and a closed volume for each triangle (4b5b04b9f, 569bdb3c5)

**The user's report** on 04f184eb3: "overhead cables don't cast any shadow on grovestreet", and "just the moment you
go out of grove street you can see them for a split second and they disappear".

**Cause**
- A cable's shadow mesh (`telwire_01_LAe2`, `hubst*alpha`) is a tube about 8 cm across, with points only at its two
  ends, at the poles, up to 58 m apart.
- The end points' lines hit those poles, so the volume, a straight join of the two ends, ended in the air above the
  street.
- With the floor (the look of the first frames, before the lines are cast) the ends reach the ground under the whole
  cable. That is the shadow the user saw for a moment.
- A log of every cable line ruled out the other suspects: the end points hit poles, and the mid-span lines hit the
  road about 12 m away and end 1.5 m past it.

**Fix**
- **Floor as a minimum:** a point now never ends shorter than #5804's floor. The line can only take it further
  (slopes, roof edges). The tunnel stays as clean as #5804 left it.
- **A closed volume for each triangle.** 04f184eb3's volumes only came from the triangles facing away from the light,
  and a cable's tube can face either way.
  - First try, 4b5b04b9f: each facing set made a volume of its own. That drew 1-pixel outlines on the tunnel's
    parapet, because the meshes aren't consistently wound and the two sets disagreed (a scratch switch with the
    light-facing set off removed them).
  - 569bdb3c5: each triangle makes its own closed volume, its points taken in the order whose normal points away from
    the light. The top sits 5 cm behind the triangle, the bottom is pushed away, and each edge gets a side.
    Neighbours' shared sides are the same face drawn both ways round and cancel, and overlapping volumes only add.
  - That is 24 points a triangle against PC's 15.

**Results**
- Grove Street at 12:00: the cables shade the street, as on main.
- The user's 01:48 parapet view: 31 pixels differ from stencil off (main: 345).

## Last: back to one closed volume per mesh (0d7b18576)

- **The per-triangle volumes cost too much.** 569bdb3c5 drew every triangle's volume, and they overlap, so stencil
  fill went up a lot. Settle window, 2-3 runs, the user's game closed: Vulkan 195 fps against main's 274, GLES2 265
  against 353. Stencil CPU time was lower than main's, so it is all GPU.
- **0d7b18576** goes back to 04f184eb3's closed volumes (the triangles facing away from the light, the same pushed
  away as the far cap, the sides along their outline) and keeps 4b5b04b9f's floor minimum. The floor minimum alone
  is what brought the cables back.
- **Headless results:**
  - Grove Street at 12:00: the cables are on the street, as on main;
  - the user's 01:48 parapet view: 39 pixels differ from stencil off (main 345).
  - 4b5b04b9f's 1-pixel outlines on the parapet came from its second, light-facing set, which is gone.
- **Frame rate** (settle window):
  - Vulkan: main 273.8 fps (291/283/248), 0d7b18576 280.8 (266/288/288);
  - GLES2: main 343.4 fps (366/340/317/350), 0d7b18576 325.6 (336/327/299/341).
  - One GLES2 run at 142 fps, taken while another agent was compiling and recording, is left out.
  - Main's own runs spread over 317-366 fps, so both renderers are within noise.
