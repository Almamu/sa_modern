# 2026-12-31: #5731, models whose textures aren't in their dictionaries get them: the map fixes pack (datafix4)

**Done** (a draft for the user to test: it changes looks)
- **`tools/missing-textures.py --plan PLAN`** chooses a fix for each missing name the data can carry. 429 names
  are missing on 293 models: 292 are in another TXD, 10 are near a name of the model's own TXD, 127 are in no TXD.
  - **Copy** (238 textures into 87 dictionaries). The texture's Texture Native chunk goes into the model's TXD as it
    is. The source is the copy most TXDs have (the commonest data). For a LOD's dictionary (`lod*`) and a cutscene
    vehicle's, it's the smallest copy: vehicle.txd's copies are uncompressed, the other cutscene vehicles' are DXT.
    `CHANGEME`, the .ide's placeholder dictionary, is a real entry of gta3.img and takes its three models' textures
    like the others.
  - **txdp parent** (8 dictionaries, 9 names), where it's right:
    - the model's TXD has no parent;
    - one TXD of the same archive has all its missing names, and isn't one of its children;
    - that TXD is at most twice what the copies would add, so the link loads little more than the copies would.

    Not for vehicles, which look only in vehicle.txd and their own TXD. The lines are in
    `data/maps/sa_modern_txdp.ide`, read through the pack's `loader.txt` (`IDE DATA/MAPS/sa_modern_txdp.ide`,
    gtasamf's loader lines). gtasamf then makes its gta.dat (`DATA_GTA_DAT from=generated`).
  - **Typo** (10 materials): the model's material is renamed, in its DFF, to the near name its own TXD has.
  - **Left:** the 127 names no TXD has, and the hand objects' `blue2`/`blue3` (SHANDL, SHANDR, FHANDL, FHANDR).
    `CHandObject` takes its ped's texture at run time, so theirs never shows.
- **`tools/rwassets.py`:**
  - `dump`: sa_data_files' diff driver for `.txd`/`.dff`, and `data-files.py --diff`'s;
  - `txd-add`, `txd-new`, `dff-retexture`;
  - `apply PLAN GAME OUT`.

  A texture is copied as its chunk, and the dictionary's count and size follow. A renamed string is padded to 4,
  and every chunk around it takes the new size. Output is padded to whole sectors. Renaming and renaming back gives
  the original bytes.
- **sa_data_files:** "base, then fix" on 97 entries (87 TXDs, 10 DFFs; 59 in gta3.img, 11 in gta_int.img, 27 in
  cutscene.img), plus the txdp .ide and `loader.txt`. That's 12 MB in the pack: each changed dictionary ships whole,
  and the copied textures add 4.0 MB of it (7.6 MB is the dictionaries as PC has them).
- `datafiles/sources` pinned to it. The branch has #6226's `ArchiveName` fix, without which none of cutscene.img's
  27 entries was served.

**The fixes, by dictionary** (`missing-textures.py --plan`):

| TXD (archive) | textures copied, from |
|---|---|
| ab_vegasgymlites (gta_int.img) | ceiling_light64 from genintrestrest2 |
| adjumpx (gta3.img) | Aascaff128 from landjump |
| barrier (gta3.img) | pierlegs from canalsg_law |
| bballvgnintlod (gta3.img) | bballconcrete1_256 from bballvgnint |
| buoy (gta3.img) | black64 from airportgnd_sfse |
| burg_ga (cutscene.img) | fries_cb from burger_tray |
| burg_pa (cutscene.img) | fries_cb from burger_tray |
| canalsg_law (gta3.img) | bevgrnd03b_lawLOD from lod_a_law |
| ce_lod_03 (gta3.img) | comptwall37 from beafron1_law2; comptwall36 from eastls4_lae2 |
| changeme (gta3.img) | cs_rockdetail2 from ce_ground01; CJ_PORNO_VIDS, CJ_PORNO_VIDS2, CJ_PORNO_VIDS3, CJ_PORNO_VIDS4 from cj_sex; CJ_POLISHED from des_byofficeint; gun_dildo2 from michgar; CJ_red_FELT from pick_up |
| chick_girla (cutscene.img) | fries_cb from burger_tray |
| chick_playa (cutscene.img) | fries_cb from burger_tray |
| csblender (cutscene.img) | cj_sheetmetal2 from 7_11_door; CJ_SPRUNK_FRONT, CJ_S_VENDOR from cj_commercial |
| csbobcat92 (cutscene.img) | vehiclegeneric256, vehiclegrunge256, vehiclelights128, vehiclesteering128, vehicletyres128 from csbravura |
| csbrgrtray (cutscene.img) | fries_cb from burger_tray |
| csburrito92 (cutscene.img) | vehicledash32, vehiclegeneric256, vehiclegrunge256, vehiclelights128, vehiclesteering128, vehicletyres128 from csbravura |
| cscopcarla (cutscene.img) | copcarla92wheel64 from copcarla; copcarla92interior128 from copcarsf; vehiclegeneric256, vehiclegrunge256, vehiclelights128, vehiclesteering128, vehicletyres128 from csbravura; vehiclepoldecals128 from cscopcarla92 |
| csgfpizzatray1 (cutscene.img) | fries_cb from burger_tray |
| csgfpizzatray2 (cutscene.img) | fries_cb from burger_tray |
| csglendale92 (cutscene.img) | vehiclegeneric256, vehiclegrunge256, vehiclelights128, vehicletyres128 from csbravura |
| csgreenwood (cutscene.img) | vehiclegeneric256, vehiclegrunge256, vehiclelights128, vehiclesteering128, vehicletyres128 from csbravura |
| cslegend566 (cutscene.img) | vehicledash32, vehiclegeneric256, vehiclelights128, vehicletyres128 from csbravura; elegy92interior128 from elegy |
| csmomsfurniture (cutscene.img) | door_pan1_64_128 from bikeskool; la_carp3 from burg_1; lw_seat2 from ce_racestart |
| csmonster (cutscene.img) | vehiclegeneric256, vehiclegrunge256, vehiclelights128, vehiclesteering128 from csbravura |
| csremington92 (cutscene.img) | vehicledash32, vehiclegeneric256, vehiclelights128, vehiclesteering128, vehicletyres128 from csbravura |
| csremote (cutscene.img) | cj_video3(TOP) from cj_electrical |
| cssabre92 (cutscene.img) | vehicledash32, vehiclegeneric256, vehiclegrunge256, vehiclelights128, vehiclesteering128, vehicletyres128 from csbravura |
| cssadler (cutscene.img) | vehiclegeneric256, vehiclegrunge256, vehiclelights128, vehicletyres128 from csbravura |
| cssavanna (cutscene.img) | vehiclegeneric256, vehiclelights128, vehicletyres128 from csbravura |
| cssecurica92 (cutscene.img) | vehicledash32, vehiclegeneric256, vehiclegrunge256, vehiclelights128, vehiclesteering128, vehicletyres128 from csbravura |
| cstaxi92 (cutscene.img) | vehiclegeneric256, vehiclegrunge256, vehiclelights128, vehiclesteering128, vehicletyres128 from csbravura |
| cswashington (cutscene.img) | vehiclegeneric256, vehiclegrunge256, vehiclelights128, vehicletyres128 from csbravura |
| cszerocupboard (cutscene.img) | 711_walltemp from genintint711_1 |
| destructo (gta_int.img) | black from hospital2 |
| dynpostbx (gta3.img) | black64 from airportgnd_sfse |
| dynrecycle (gta3.img) | green_64 from dkcargoshp_las2 |
| elegy (gta3.img) | sultan92stickers128 from sandking |
| fences (gta3.img) | black from hospital2 |
| flash (gta3.img) | sultan92stickers128 from sandking |
| gf4 (gta_int.img) | sadler92extra64 from sadler |
| gfpiz1 (cutscene.img) | fries_cb from burger_tray |
| gfpiz2 (cutscene.img) | fries_cb from burger_tray |
| hi_cutbnkcoch (gta_int.img) | chromepipe2_32hv from cj_office |
| jester (gta3.img) | sultan92stickers128 from sandking |
| jt_doorbx (gta3.img) | dodo92body8bit256 from dodo |
| kbmiscfrn1 (gta3.img) | bnk_dsk_2 from ottos2_sfw |
| laconchasign (gta3.img) | carparksignplate_64 from vgwsavehses |
| lod2_las (gta3.img) | lasunion2 from railway_las |
| lod2lae1 (gta3.img) | sanpedock7 from airport3_las; comptwall37 from beafron1_law2; adeta from bevcunto2_lahills; sjmlahus23 from bevmans01_la; ahoodgardr from burnsground; woodwarewall1 from contachou1_lae2; LAglaswall1 from cw2_cinemablockcs_t; LApinkwall1 from dingbat01_la; plaster256i from docg01_lahills; sjmpostback from dockcargo1_las; comptwall36 from eastls4_lae2; lasjmscruffwall1 from glenpark1x_lae; dirty256, hwtopwin01_law from glenpark6_lae; bigblue2 from paynspray_lae |
| lod3_las (gta3.img) | carlot1_LAn from newstuff_sfn |
| lod_boxhses_sfsx (gta3.img) | shingles1 from bigboxtemp1 |
| lod_countn2 (gta3.img) | concreteyellow256 copy from a51; sm_des_bush1 from beacliff_law2; stormdrain4_nt from cs_ebridge; des_pave_trackstart from des_s; ws_stoneblock from des_trainstuff |
| lod_dem_sfxrf (gta3.img) | woodfloor1 from sw_bankint |
| lod_mount_sfs (gta3.img) | ws_altz_wall6big from groundbit_sfse |
| lod_sfs2 (gta3.img) | ws_pink_wall1 from boxhses_sfsx; vegparking2_256 from pinkcarpark_sfs |
| lod_sfs3 (gta3.img) | ws_ammu-awning from queensammo_sfs |
| lod_sfs4 (gta3.img) | ws_alley_conc3 from alleys_sfs; bluapartwall1_256 from burnsground; dt_road_to_alley from hashblock3_sfs; vegparking2_256 from pinkcarpark_sfs |
| lod_sfse (gta3.img) | ws_stationgirder1 from dockroad_sfse; ws_altz_wall6big from groundbit_sfse |
| lod_sfse3 (gta3.img) | pierplanks_128 from cxref_desert; ws_whitewall2_bottom from ebeachcineblok; sf_road5 from sanfranroads |
| lodchem (gta3.img) | metpat64 from a51; yellowscum64 from airport1_sfse; fire_esc_fence from beafron2_law2; banding7_64HV from country_breakable; bluemetal03 from cw_tempstuffcs_t |
| lodhuge_lan2 (gta3.img) | gm_labuld1_b from lan2_gm1 |
| lodjetty_sfx (gta3.img) | pierlegs from canalsg_law |
| lodlawnsmall (gta3.img) | greyground256128 from ballys01; hedgealphad1 from glenpark1_lae; GB_nastybar03 from lawnbit |
| lodtnsfn (gta3.img) | ws_trans_concr from a51_ext; greyground256128 from ballys01; sf_backaley1 from bigoldbuild_sfe; sf_pave6 from sanfranroads |
| lodvegashse5 (gta3.img) | grassdry_128HV from airoads_las; Est_corridor_ceiling from vegashse4; vgnhseledgw1_64, vgnhsepsh7_128 from vegassvehse7; vgnlowbuild3_256 from vegirlfr01 |
| lodvegassvehse5 (gta3.img) | vgnhseledgw1_64, vgnhsepsh7_128 from vegassvehse7 |
| lodvegaswest1 (gta3.img) | brickred from barrio1_lae2; highshopwall1256 from coast_apts; ceaserwall03_256 from csrsfence01; ws_sandstone2b from station_sfse; badhousewall01_128 from vegashse2; badhousewall02_256 from vegashse8; vegaspavement2_256 from vegasroads |
| lodvegaswest2 (gta3.img) | greyground256128 from ballys01; bluapartwall1_256 from burnsground; alleywall3 from ce_bankalley1; ceaserwall03_256 from csrsfence01; ws_rooftarmac1 from gb_lageneric; sw_brewbrick01 from hashblock1_sfs; GB_nastybar20 from landsfe; cparkvgn2_256 from miragecasino1; miragedoor1_256, miragewall5_256 from miragecasino2; sw_wind12 from sw_apartflat; elcid3_256 from vgncorp1; vgnfirestat1_256 from vgnfirestat; vgnlowbildwal1_256 from vgnlowbild; garageledge01_64 from vgnretail3; vgnacmotel2_256, vgnacmotel5_128 from vgntamotel |
| lodvegaswest3 (gta3.img) | Grass from blokmodb; swimpoolbtm1_128 from cehillhse14; ws_rooftarmac1 from gb_lageneric; badhousewalld01_128 from vegashse2 |
| lodvegaswest4 (gta3.img) | Grass from blokmodb; vgngewall3_256 from vgngebuild; roof05L256 from vgnoutown2 |
| lodvgsslod (gta3.img) | GB_truckdepot18 from sw_block09; vgnwrehse1_256 from vgnfirestat |
| lodvgsslod01 (gta3.img) | ws_glass_balustrade from blacksky_sfse; Bow_church_grass_gen from canalsg_law |
| lodvgsslod02 (gta3.img) | hiwayinside4_256 from vegashiways |
| lodvgswestout (gta3.img) | ws_white_wall1 from airportroads_sfse; concpanel_la from carshow_sfse; dt_road_stoplinea from lae2roads; hiwayinside3_256, hiwayinside4_256, hiwayinside_256 from vegashiways; vegaspavement2_256 from vegasroads; vegasdirtypave1_256 from vgwstdirtyrd |
| lodvgwstcoast (gta3.img) | grassdry_128HV from airoads_las; shutters from corvinsign_sfse; marinawindow1_256 from cuntclub_law2; Est_corridor_ceiling from vegashse4; vgnlowbuild3_256 from vegirlfr01; hotel2base2_256 from vgnglfcrse1 |
| roadsfe (gta3.img) | sf_junction1 from carparkssfn; Heliconcrete from gang2hous1_lae |
| stadstunt (gta_int.img) | black from hospital2 |
| sumo (gta_int.img) | black from hospital2 |
| uranus (gta3.img) | sultan92stickers128 from sandking |
| vegaselod3 (gta3.img) | Grass from blokmodb; badhousewallc02_128 from vegashse8 |
| vegashselod1 (gta3.img) | Grass from blokmodb; golf_hedge1 from rodeo04_law2 |
| vgesvhouse01 (gta3.img) | carparksignplate_64 from vgwsavehses |
| vgs_stadium (gta3.img) | ws_whitewall2_botlod from lodvgsslod01 |
| vgsairprtlight (gta3.img) | carparksignplate_64 from vgwsavehses |
| vgshpground (gta3.img) | carparksignplate_64 from vgwsavehses |
| vgsssignage02 (gta3.img) | des_scrub1_dirt1_lod from lodvgwstcoast |
| vgsswarehse02c (gta3.img) | bailwall1_LAn_lod from vegaselod3 |

| model (archive) | material texture renamed |
|---|---|
| lodens_03_sfs (gta3.img) | `lod_cinema2` to `lod_cinema` |
| nitelites_lae2 (gta3.img) | `nitwin01_LA_m` to `nitwin01_la` |
| noodlecart_prop (gta3.img) | `noodcart2` to `noodcart` |
| sanpdmdock3_las2 (gta3.img) | `dockwall3` to `dockwall1` |
| vgsselecfence15 (gta3.img) | `vgsSmetalgate02` to `vgssmetalgate01` |
| castable1top (gta_int.img) | `cl_hiball1` to `cl_hiball2` |
| cj_tele_3 (gta_int.img) | `CJ_TV4` to `cj_tv1` |
| int_kbsgarage3b (gta_int.img) | `ab_wallliteGuard` to `ab_walllite` |
| med_tv_2 (gta_int.img) | `CJ_TV4` to `cj_tv1` |
| tv_ward_low (gta_int.img) | `CJ_TV4` to `cj_tv1` |

| TXD | txdp parent | the names it has |
|---|---|---|
| cspolic | cspolicesa | policesatexpage128, policesawheel64 |
| cswuzchair | cswzkitch | ab_fabricRed |
| gta_rockcuntry | hosbibal2sfw | kb_ivy2_256 |
| lodcunty | rockdetail | rock_country128 |
| lodxrefhse1 | vgwesthseing1 | vgnhsewall1_256 |
| nitewin_las | nitelites_lae2 | nitwin01_LA |
| subpen2_sfse | ballysesc01 | steel256128 |
| sunstr_lawn | nitelites_lae2 | nitwin01_LA |

**Checked** (Linux x86-64, the scene-hooked build, headless sway with Vulkan on the RX 5700 XT; scratch HOME, XDG
and GTASA_USER_DIR, no input, no audio, the game read-only through a symlink farm; the packs from `data-files.py
--stage`):
- `missing-textures.py`'s check, re-run with the pack's entries and txdp lines over the game's: 110 models and 131
  names left, which are the 127 in no TXD and the 4 hand objects.
- **The log:**
  - `PACK_ARCHIVES: overridden=97 added=0`;
  - `DATA_FILE key="name|sa_modern_txdp.ide" from=entry`, then `DATA_GTA_DAT from=generated ide_lines=1`;
  - each served dictionary shows as `PACK_SERVED kind=archive`, among them the cutscene ones (`csbobcat92.txd`,
    `cstaxi92.txd`, `gfpiz1.txd`; a scratch probe asked for some after the scene's start).
- **Frames:**
  - Sunset Boulevard at 23:30 (`ltssunset18_lawn`): the night windows were white boxes and are lit windows now
    (`nitwin01_LA`, through `sunstr_lawn` > `nitelites_lae2`).
  - The noodle carts' cups (`noodcart2` > `noodcart`), the East LS LOD (`lod2lae1`'s copies), the LV west LODs:
    small changes, in crops.
  - No crash in 15 runs (docks, Chinatown, Sunset, East LS, LV west, Grove Street).
- `data-files.py --check`: `matches`. `--diff` shows each dictionary's and model's change.

**Next**
- The user's test of the draft.
- **gtasamf:** cutscene.img's models (`.dff`) aren't served, because the game keeps them outside the streaming slots.
  None of these fixes needs one.
