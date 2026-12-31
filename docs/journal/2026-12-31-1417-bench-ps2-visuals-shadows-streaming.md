# 2026-12-31: bench, what PS2 Visuals, the shadow map and the streaming budget cost

**Done:** measurements only, no code change. These are the numbers the journal had left for later: the shadow map's
(smap7: "Numbers: not yet") and the streaming budget's (#6066). PS2 Visuals (#5791) and the PS2 asset set (#5949)
were measured with them.

**How:**
- Main at 33aa802ed with `scene-hook.patch`, in a scratch worktree, built x86-64 Release. `tools/bench.py run` used
  the user's sa.ini (read only): 2560x1440, MSAA 4X + FXAA, Draw Distance 4, Draw Into Fog, Visual FX Very High,
  FrameLimit 0, no vsync. Each row changes one key with `--set`.
- Shadow Quality is absent from that file, so it took its default, 4 (Medium).
- Audio was off and the user folders were scratch ones.
- Rounds: each configuration ran once per scene, in turn (`--runs 1 --first-run N`). Round 0 was a 5 s warm-up that
  filled the shader caches and was left out. Then three measured rounds of 20 s each (30 s for the streaming rows).
- The machine: an RX 5700 XT on RADV (Mesa 26.3.1, Linux 7.3.7) and a Ryzen 9 3900X.
- Other sessions' builds and games ran meanwhile. bench.py waited for them and made a run again if one overlapped it.
  The cells' spreads are small: most rows' runs agree within 2-3%.

**Learned:**
- **PS2 Visuals** (Vulkan, Shadow Quality 4):
  - Street scenes cost 5-13% more frame time (+0.3-0.6 ms). San Fierro downtown costs +48% (+1.9 ms), and Chiliad
    +69% (+1.0 ms).
  - Two costs add up. The first is about 1 ms of GPU time at 2560x1440: the PS2's post effects, most likely the colour filter
    on every frame and radiosity's bright pass. Chiliad, GPU-bound, shows it whole: the main thread's wait
    on the render queue went from 0.16 to 1.27 ms. The second is more draws, 9-57% more, with 0.4-1.5 ms more
    main-thread CPU: SF downtown went from 1,465 to 2,295 draws.
  - At Shadow Quality 5 (High) it costs +3-28%. GL ES 2 behaves like Vulkan, +7-14%.
- **The PS2 asset set** (the disc's map, models and textures, from a farm of deps/game with the disc's files over it)
  is 8-20% faster than PC's. It needs fewer draws, and the main thread's CPU time drops by up to 1.2 ms at Grove Street.
- **The shadow map:**
  - High (5) costs 46-57% over Medium (4), +2.0-3.1 ms. It makes 2.2-3.3 times the draws (the casters), and the GPU
    is 96-99% busy in the fly-over and on the freeway.
  - Very High (6) costs 26-48% more than High, and about twice Medium's frame time (+4.2-5.8 ms): 8,700-12,900 draws
    and 0.9-2.5 ms more main-thread CPU than High.
  - At 2560x1440 on this card, Very High holds 93-118 fps in these scenes.
- **The streaming budget** (fly-ls at 42 m/s and at 141 m/s, and downtown at street level at 25 m/s):
  - `auto` began at 512 MB, never grew in these runs, and measured the same as a fixed 512.
  - PC's 50 MB was 7-51% slower: 1.8-3.9 MB read a frame against 3-15 KB, and 0.3-0.6 ms a frame waiting on the CD
    stream. It also limits the vehicle models to 22.
  - No configuration had a frame over 16.7 ms, because the images are in the page cache on this machine. The cost of
    a small budget here is steady re-reading, not hitches.

**Not done:**
- Frame times on a slow disk or with a cold page cache, where 50 MB's re-reading would hitch.
- An `auto` run long enough to make it grow (it starts at 512 MB and grows only when short).
- Windows and macOS.

The full tables are on #5791, #6025 and #6066.
