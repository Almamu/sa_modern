# 2026-12-16: stand-ins for what the streaming gave up on (#5711, #5712; draft)

**Done**
- `src/Game/Renderer/MissingAssets.cpp` (new), sa.ini `[Game] ShowMissingAssets` (1 by default; 0 is PC's). At
  `CStreaming::Init2` it builds:
  - a 64 x 64 black and magenta checker texture;
  - a 128 x 32 "MISSING" label, drawn from a 5 x 7 bitmap font into a texture;
  - an empty parent dictionary.
- **A TXD the streaming gives up on** (#5727: missing, corrupt or cut short, or refused as too big) gets a stand-in:
  an empty dictionary whose parent is that one (`CTxdStore::CreateStandIn`). `TxdStoreFindCB` gives the checker when a
  lookup reaches it. The TXD counts as loaded, so its models load and draw with the checker where their textures were.
- **An atomic model the streaming gives up on** gets a box the size of its collision bounds, with the label repeated
  about every 4 m. It is set up as `SetRelatedModelInfoCB` sets up a model's atomic and counts as loaded. Peds,
  vehicles and the other clump models get none: their code needs their frames and bones, so they stay not drawn.
- Stand-ins stay off the loaded list, so they're never let go to make room. If something removes one, the next
  `RequestModel` loads it again.

**Learned** (sbud2's harness: x86-64 port, RX 5700 XT, GL ES and Vulkan offscreen, 30 fps)
- 1.0's own data: some models name textures their TXD doesn't have, and PC draws those untextured. Lookups that found
  nothing: 30 names (57 lookups) in the 2.3-minute drive, and 48 names (85) in the 5.8-minute flight. They never reach
  a stand-in's parent, so they stay untextured: the checker only shows for a TXD that was given up.
- In a normal drive and flight no file was given up and no stand-in was made. The screenshots match main's, apart from
  traffic and peds.
- With three DFFs and two TXDs zeroed in an overlay gta3.img (Grove Street's liquor store, the houses' and the roads'
  TXDs), the checker and the MISSING box draw the same on GL ES and Vulkan. The D3D9 exe uses the same atomic pipeline
  as the custom roadsigns' plain atomics, so it was checked by reading; CI builds it.

**Next**
- The user's look at the draft. Metal is untested here (no Mac run): it takes the same RW atomic path as GL ES.
