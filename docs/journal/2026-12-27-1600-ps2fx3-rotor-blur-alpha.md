# 2026-12-27: PS2 Visuals: the Maverick's and Skimmer's rotor blur texture gets its alpha back (ps2fx3, #5791)

**The problem** (found for #5981's rotor and propeller crossfade): PC 1.0's `maverick.txd` and `skimmer.txd` hold
`cargobobrotorblack128`, the blurred disc's texture, as DXT1 with no alpha. Its raster format is 565, and it has no
punch-through texel. PC's 9 other copies of it (in beagle, cargobob, hunter, leviathn, polmav, raindanc, seaspar,
sparrow and vcnmav) are DXT3 with alpha, as are the 12 other rotor and propeller textures and every copy on the PS2.
PC never shows the disc, so nobody saw it. With PS2 Visuals' crossfade, the Maverick's and Skimmer's discs would draw
as grey squares, so #5981 kept PC's blades for them.

**The user's choice:** a run-time fix in code over a shipped copy of the TXDs, under PS2 Visuals.

**Done:** `CTxdStore::LoadTxd` and `FinishLoadTxd` call `GiveRotorBlurAlpha`. With PS2 Visuals on, when
`maverick` or `skimmer` loads with that texture without alpha, `polmav.txd` is read from its image
(`CStreaming::OpenResourceStream`, a file stream at a resource's start). Its copy takes the place of theirs.
- Polmav's copy is the same picture: the colours match the Maverick's to within DXT's rounding (0.49 a channel on
  average). vcnmav's, cargobob's and the others are identical to polmav's, alpha included.
- A copy that already has alpha is kept, so the PS2's files (#5949) are left alone.
- With PS2 Visuals off nothing changes. A TXD loaded before the setting was turned on keeps PC's texture until it
  streams in again; its blades then simply stay PC's.

**Checked:**
- Headless Vulkan, x86-64, 1440×1080, PC's files, PS2 Visuals on with #5981's crossfade.
- The Maverick at rotor speeds 0, 0.12 and 0.22, and the Skimmer at engine speeds 0, 0.15 and 0.25, against PCSX2 from
  the same camera. Before the fix they keep PC's blades; after it they crossfade as the PS2's do.
- The x86-64 build with warnings as errors, clang-tidy on the changed units, the headless null build,
  `tools/format.py`.
