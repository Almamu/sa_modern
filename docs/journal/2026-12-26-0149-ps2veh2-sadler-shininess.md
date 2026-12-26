# 2026-12-26: PS2 Visuals: the Sadler (and seven other models) glared orange (ps2veh2, #5791)

The user, with PS2 Visuals on: the Sadler looked oddly lit, too shiny, a red one orange.

**Learned.** PC 1.0's `sadler.dff` has MatFX env map materials (`xvehicleenv128`) but no env map pipeline chunk
(`rwID_CUSTOMENVMAPMATPLUGIN`) and no specular one. Its materials then take the pipeline's defaults
(`SetCustomEnvMapPipeMaterialDataDefaults`): shininess 1.0. PC's second environment map never reads the shininess, so
PC looked right; #5944's PS2 pass colours by it (192 x mult x shininess), so the "x" map went on at 1.5x, and red paint
turned orange-white. A survey of the 209 car DFFs: 218 such materials, all of sadler, sandking, supergt, uranus,
artict1, cargobob, tugstair and utiltr1, and one or so in bus, fbiranch, rancher, rnchlure and utility. The PS2's own
DFFs (its GTA3.IMG, read for the check) have the chunk on every one, Sadler's paint at 0.08 with a 0.3 specular map. No
real value, PC's or the PS2's, is above 0.5. Walton, Yosemite, Bobcat and Picador have their data and aren't affected.

**Done.** `VehicleShinePS2.cpp`'s `EnvMapShininess`: a shininess of 1.0 (only the default reaches it) becomes the PS2's
0.08. The PS2's specular map on those models isn't added (PC's files have no spec map for them).

**Checked.** PCSX2 (the Lovefist cheat's model patched to the Sadler through PINE), desert red (43/8), noon and
midnight, against the port's PC, PS2 Visuals before and after, 1440x1080, same camera. The lower door's RGB at noon: PC
52,25,21; before 155,108,51; after 45,14,8; PS2 33,5,1. Super GT, Sandking and Uranus before and after too.
