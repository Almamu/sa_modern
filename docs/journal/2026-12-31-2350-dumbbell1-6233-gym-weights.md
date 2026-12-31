# 2026-12-31: #6233, the gym's dumbbells and barbell get the gym's weight plates, not a crate's textures (dumbbell1)

**Done** (a draft for the user's test: it changes looks)
- **The report:** "the dumbbells are using the wrong texture, it's a shiny one instead". The user then said it's a
  known PC 1.0 issue.
- **Not #5731:** today's map fixes pack (#6230, sa_data_files#54) has none of these entries, and a frame of Santa Maria
  Beach's outdoor gym with the pack on is identical, round the dumbbells, to one with it off (0 pixels apart).
- **The cause, PC 1.0's data:**
  - `kmb_dumbbell`, `kmb_dumbbell2`, `kmb_dumbbell_L`, `kmb_dumbbell_R` and `kmb_bpress` (levelxre.ide, TXD
    `gym_weights`) name `cheerybox01` and `cheerybox03`.
  - `gym_weights.txd` holds just those two, and they're the wooden crate's textures (the same data as
    `kmb_cratex.txd`'s and `kmbjumpx.txd`'s, the "ice cream company" box).
  - No MatFX, environment map or reflection plugin on the materials. The look comes from the crate's pale wood under
    the models' prelighting (white and gold vertex colours), which reads as shiny gold.
  - **The PS2 disc** (PAL v1.03, the user's gtasa-ps2-matching `iso/`) has the same: the same material names, and a
    `gym_weights.txd` with two 4-bit textures of those names whose palettes are the crate's wood browns and red. Drawn
    with the PS2 disc's map pack in the port, the dumbbells are crate-textured too, just darker. So no version has
    the intended textures.
  - **The UVs show what was meant:** `cheerybox01`'s material is the plates' faces, UVs on a disc of radius 0.49 round
    (0.5, 0.5) that fills the texture, as a weight plate's texture does. `cheerybox03`'s (the rims, the handle, and
    all of `kmb_bpress`) wraps radially round (0, 0).
- **The fix (sa_data_files#56, pinned):** PC's own gym weight textures, made with `tools/rwassets.py` as #5731's were:
  - `gym_weights.txd` gets `weight1` (gta_int.img's `genintint_gym.txd`, the plate with "kg" on the gym bikes) and
    `weight4` (`dum1.txd`, the loose plates `kg5`-`kg50`), with `txd-add`;
  - the five models: `cheerybox01` becomes `weight1` and `cheerybox03` becomes `weight4`, with `dff-retexture`.
  - The other way round (`weight4` on the faces) was tried too. Both look like weight plates; the faces with "kg" won.
  - The crate textures stay in `gym_weights.txd`, unused (the tool adds and renames, nothing else).

**Checked** (Linux x86-64, the scene-hooked build in a scratch worktree, GL ES on the RX 5700 XT with SDL's offscreen
driver; scratch HOME, XDG and GTASA_USER_DIR, no input, no audio, the game read-only through symlink farms, the packs
from `data-files.py --stage`):
- Frames: Santa Maria Beach's outdoor gym (its `gym_mat1`, where `gymdumb.sc` makes the dumbbells), from 6 m and from
  2 m, and Ganton's gym (area 5) with the bench press's barbell: PC 1.0 without the pack, with today's pack, with the
  fix, and with PS2 Visuals on. Also the PS2 disc's map pack for the PS2's look.
- `data-files.py --check`: `matches`.

**Next**
- The user's test of the draft. After sa_data_files#56 is merged (rebase-merge), `datafiles/sources` is pinned to its
  commit on main.
