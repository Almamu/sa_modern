# 2026-12-21: synchronous LOADCOL loads re-measured, and fast flights' IPL reload loop (#5710)

**Done**
- Measured #5710 again on origin/main 31319d32a, which has #5717/#5718 (time budget, bounded wait), #5719/#5720/#5728
  (memory, sky streaming, look-ahead), #5735 (DrawDistance 4, DrawDistanceToFog, IPLs further out) and #5727/#5730.
- Method: smeas1's and ord1's scratch trace (never committed), x86-64 Linux port, Vulkan offscreen on an RX 5700 XT,
  1024x768. The trace logs each synchronous `CColStore::EnsureCollisionIsInMemory` / `CIplStore::EnsureIplsAreInMemory`
  load (time, slot, speed, whether the LOADCOL message was asked for) and every other outermost
  `LoadAllRequestedModels` in play, with its caller.
- Runs: a Hydra at 70, 100 and 140 m/s (LS, SF, LV, 11.6 km, 35 m and 12 m up, and the reverse way), a car on a 7 km
  highway loop at 60 and 70 m/s and on streets at 60, the train line (tracks.dat) at 45 m/s, a boat through the SF bay
  and the river at 40 m/s. On foot: warps to 10 places with and without LOAD_SCENE, deaths and respawns, and walking
  into and out of 41 entry-exits.
- Conditions: page cache, and ord1's hard-disk shim (+0.5 ms a read, seeks up to 12 ms); StreamingBudgetMs 3 and 0;
  DrawDistance 1.8 and 4; DrawDistanceToFog 1 and 0; 15, 30 and 144 fps. 90 runs in all.
- Fix: `CIplStore::LoadIpls` keeps the IPLs at the player's own position as well as those around the look-ahead point,
  unless sa.ini's `[Game] StreamingKeepCurrentIpls` is 0 (PC's).

**Learned**
- With the defaults (budget 3, DrawDistanceToFog 1) there were no Ensure loads in any vehicle run, at any speed, frame
  rate or draw distance, on the page cache or the hard-disk shim. smeas1's 3 to 12 at 120 m/s are gone: #5729's
  further IPL range keeps them required.
- The budget makes no difference. DrawDistanceToFog 0 at DrawDistance 1.8 (PC's IPL range) does.
- With it, a flight over about 119 m/s (190 m / 80 time steps) going west or south loops. `LoadIpls` keeps only the
  IPLs around a point 80 time steps of speed ahead (`Min(40, v * 80)` caps that at 40 m only going east or north). Once
  that point leaves an IPL while the player is still 190 m inside it, `LoadIpls` drops the IPL and
  `EnsureIplsAreInMemory` loads it again at once, with LOADCOL, on every frame until the player is out (7 to 30 frames,
  more at higher frame rates).
- The loop at 140 m/s: 84 loads (26 ms in all) at 30 fps and 410 (121 ms) at 144 fps on the page cache. On the
  hard-disk shim it was 44 to 519 loads of 3 to 38 ms each, 0.3 to 2.4 s in all. At 144 fps (7 ms frames) the worst frame
  was 42 ms, 25 ms with the fix. At 100 m/s and below there were none.
- At 30 fps the frame limiter's spare time hides most of each load. At 144 fps it's a stutter.
- `MessageScreen("LOADCOL")` draws into the frame being built, which is cleared before it's shown, so the message isn't
  seen. The load itself is what's felt.
- On foot all loads are PC's design: after a warp the collision (and with no LOAD_SCENE the IPLs) load in the next
  frame (up to 3.6 ms cached, 36 ms on the shim). LOAD_SCENE, respawns and interiors take 9 to 15 ms (cached) and
  144 to 224 ms (shim) behind the fade or the transition. `LoadScene` doesn't load collision, so a warp right after
  one still has its Ensure load, as on PC.
- The fix: no Ensure loads in its 13 runs of the conditions that had them (Hydra 140 three ways at 15, 30 and 144
  fps, and DrawDistanceToFog 0 at budget 3, cached and shim), and none new in the default runs. Blank entities a
  frame are the same (30 fps: 10.75 before, 10.94 after; 144 fps: 0.21 and 0.21). Setting 0 gives PC's loop back (104
  at 30 fps, 519 at 144).
- The train can't be made with `CCheat::VehicleCheat(538)` (crash at +0x267f1c), so the train line was run with a car.

**Decided**
- Collision's look-ahead (20 time steps, 110 m inset) can't loop below 275 m/s, so it stays PC's.
- No non-blocking Ensure path: in normal play no Ensure load happens, and after a warp the load is what keeps the
  player from falling through.
- The fix is a draft for the user: 100 m/s and below don't trigger the loop, and the default DrawDistanceToFog avoids
  it anyway. Closing #5710 like #5707 is the other option.

**Next**
- The user decides on the draft PR, or closes #5710.
