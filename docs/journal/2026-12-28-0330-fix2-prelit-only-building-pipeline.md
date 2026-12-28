# 2026-12-28: prelit-only world models get the building pipeline the PS2 gives them (#5993)

**Done**
- `CCustomBuildingRenderer::SetupPrelitOnlyAtomic` (`src/Game/Pipes/CustomBuildingRenderer.cpp`). It's called before `IsCBPCPipelineAttached` in `CAtomicModelInfo::SetAtomic`, `CDamageAtomicModelInfo::SetDamagedAtomic` and `CClumpModelInfo::SetClump`'s atomic callback. An atomic that has prelight, no night colours and no pipeline id, of a model listed in `data/prelit_buildings.dat`, gets the building pipeline's id (`CUSTOM_BUILDING_PIPE_ID`). From then on it's a building atomic everywhere: `AtomicSetup` gives it `CCustomBuildingPipeline`, `CEntity::CreateRwObject` and `CObject`'s constructor no longer set `bLightObject`, and clones copy the id.
- **The list is a data file** (the user's review of #6001): `data/prelit_buildings.dat`, 533 models, is a new file in sa_data_files (sa_data_files#34), and the releases ship it as `data/prelit_buildings.dat`.
  - Its header says what it is, where it comes from (the PS2 PAL v1.03 DFFs' building pipeline) and how it's written.
  - Format: one model name per line, in any case; `#` or `;` starts a comment.
  - `CCustomBuildingRenderer::LoadPrelitOnlyModels` reads it once, from `Initialise` (`CGame::InitialiseEssentialsAfterRW`, before any IDE or DFF is loaded), into a set of model keys (`CKeyGen::GetUppercaseKey`).
  - Without the file, a log line says so, nothing is listed, and every model is drawn as PC had it.
- `tools/prelit-models.py` writes the file from PC 1.0's and the PS2 disc's `gta3.img` and `gta_int.img`, both read only (`--check`, `--list`). `data-files.py --check` lists it as the tree's one new file, and `--stage` ships it like the others.

**Learned**
- **How PC picks a world model's pipeline.** It looks only at the DFF (`IsCBPCPipelineAttached`): night vertex colours (0x253F2F9), or the pipeline plugin's id (0x253F2F3). PC 1.0's DFFs barely use the plugin: 310 atomics of 18,181 in both images have it. Everything else is chosen by the night colours.
- **Sweet's fake entrance** (`sweet_faux_ent`, LAe2.ide 17926) has black prelight, no night colours, no pipeline plugin and no normals (geometry flags 0x1002f: tristrip, positions, textured, prelit, light). So:
  - It gets RenderWare's default pipeline.
  - `CEntity::CreateRwObject` sets `bLightObject` because it isn't a building atomic.
  - `SetupLighting` then lights it as an object with `SetLightColoursForPedsCarsAndObjects`. With no normals only the ambient counts, and the ambient turns the black plaster beige.
- **The PS2's copy** carries the right-to-render plugin (0x1F) with `rwID_PDSPLUGIN` and 0x53F20080, its building pipeline (the PS2's `IsCBPCPipelineAttached`, 4bfff0, takes 0x53F20080, 82, 8C, 8E and 90). So it's drawn with its prelight, which is black.
- **Android** decides by a PRELIT2 geometry flag that its own converted DFFs have. PC's don't have it, so Android's test doesn't help here.
- **The count** (my scan of both games' images):
  - 666 PC atomics are prelit-only with no pipeline plugin. The PS2 gives a building pipeline to 536 of them (533 models). It draws 118 with its default, lit pipeline.
  - 436 of the 533 models have the light flag, so their look changes. The other 97 weren't lit by D3D anyway. 66 of the 436 are dynamic objects (object.dat): crates, porches, beach towels, fish...
  - The ones the PS2 also lights can't be told apart from PC's data alone (IDE, object.dat, prelight, normals). Examples: the held cigarette, the parachute pack, the shooting range's targets, Sweet's door `cr1_door`, `cj_wheel_*`. Several of them have black prelight, so a rule without the PS2's list would have drawn them black. Hence the list.
- **Checked** on the x86-64 Linux port (Vulkan, headless sway, 1280x720, scratch HOME, XDG folders and GTASA_USER_DIR, no input devices, `GTASA_SCENE_REPEATABLE`), before and after on the same tree:
  - sweet2a at 19.5 s (the save of #5988, `GTASA_START_MISSION=SWEET3`), PS2 Visuals off and on: the doorway is black, as in PCSX2. The peds' lighting is the same in both runs. Without `GTASA_SCENE_REPEATABLE` it changes from run to run, before and after alike.
  - Normal play: the SF docks' freighter (`freighter_sfe`) and Bayside's crash barriers (`sfn_crashbar*`) lose the object lighting's brightness and draw like the buildings around them.
  - Grove Street at noon (the scene hook's grove-noon): only swaying palm leaves differ (106 pixels of 921,600 at 2%).

**Decided**
- A list from the PS2's own data rather than a rule on PC's data. A rule would turn the models the PS2 lights black or flat.
- The list is data, not code (the user, reviewing #6001): it lives with the other data files in sa_data_files, and a game without it falls back to PC's look.
- The id is set at the model info's setup, so every path that asks `IsCBPCPipelineAttached` agrees, the way a DFF with the plugin would.
- Draft PR, because it changes how several hundred models look in normal play.

**Next**
- Compare a few of the dynamic objects (crates, towels) with PCSX2.
