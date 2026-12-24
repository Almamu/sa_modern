// not PC's: gtasamf's game table for mods (GtasamfGame.h). Every member works
// on the game's main thread, inside gtasamf's calls; each returns 0 (or -1, or
// nothing) when there's no such thing, and gtasamf then tells the mod so
#include "GtasamfGame.h"

#include "../Control/pickups.h"
#include "../Control/script.h"
#include "../Control/stuntjump.h"
#include "../Control/tag.h"
#include "../FrontEnd/Radar.h"
#include "../FrontEnd/hud.h"
#include "../Peds/PlayerPed.h"
#include "../Vehicles/Vehicle.h"
#include "ModelIndices.h"
#include "Stats.h"
#include "Wanted.h"
#include "World.h"
#include "player.h"
#include "zones.h"

#include <map>
#include <string.h>

namespace {

CPlayerPed *GtasamfPlayer() { return FindPlayerPed(); }

int GtasamfPlayerPosition(float out[3]) {
  CPlayerPed *ped = GtasamfPlayer();
  if (!ped)
    return 0;
  const CVector &pos = ped->GetPosition();
  out[0] = pos.x;
  out[1] = pos.y;
  out[2] = pos.z;
  return 1;
}

int GtasamfPlayerStatus(float *health, float *armour, gtasamf_i32 *money,
                        gtasamf_i32 *wanted) {
  CPlayerPed *ped = GtasamfPlayer();
  if (!ped)
    return 0;
  *health = ped->m_nHealth;
  *armour = ped->m_nArmour;
  *money = CWorld::Players[CWorld::PlayerInFocus].Score; // the money
  CPlayerPedData *data = ped->GetPlayerData();
  *wanted = data && data->m_Wanted ? data->m_Wanted->GetWantedLevel() : 0;
  return 1;
}

gtasamf_i32 GtasamfPlayerVehicleModel() {
  CPlayerPed *ped = GtasamfPlayer();
  if (!ped || !ped->m_nPedFlags.bInVehicle || !ped->m_pMyVehicle)
    return -1;
  return ped->m_pMyVehicle->GetModelIndex();
}

int GtasamfScriptGlobal(gtasamf_i32 index, gtasamf_i32 *out) {
  if (index < 0 || index >= SIZE_MAIN_SCRIPT / 4)
    return 0;
  memcpy(out, &CTheScripts::ScriptSpace[index * 4], 4);
  return 1;
}

int GtasamfStatGet(gtasamf_i32 id, float *out) {
  // the float stats, then the integer ones (Stats.h)
  if (!((id >= 0 && id < MAX_FLOAT_STATS) ||
        (id >= FIRST_INT_STAT && id < FIRST_INT_STAT + MAX_INT_STATS)))
    return 0;
  *out = CStats::GetStatValue((UInt16)id);
  return 1;
}

gtasamf_i32 GtasamfZoneCount() {
  return CTheZones::TotalNumberOfNavigationZones;
}

int GtasamfZoneInfo(gtasamf_i32 zone, float centre[2], gtasamf_u8 densities[10],
                    gtasamf_i32 *owner) {
  if (zone < 0 || zone >= CTheZones::TotalNumberOfNavigationZones)
    return 0;
  const CZone &z = CTheZones::NavigationZoneArray[zone];
  centre[0] = (z.x1 + z.x2) * 0.5f;
  centre[1] = (z.y1 + z.y2) * 0.5f;
  const CZoneInfo &info = CTheZones::ZoneInfoArray[z.ZoneInfoIndex];
  *owner = -1;
  int best = 0;
  for (int gang = 0; gang < 10; gang++) {
    densities[gang] = info.aGangStrengths[gang];
    if (info.aGangStrengths[gang] > best) {
      best = info.aGangStrengths[gang];
      *owner = gang;
    }
  }
  return 1;
}

// the pickups of a collectible's model, in the pool's order
UInt16 GtasamfPickupModel(gtasamf_i32 kind) {
  switch (kind) {
  case 1:
    return MI_PICKUP_CAMERA;
  case 2:
    return MI_HORSESHOE;
  case 3:
    return MI_OYSTER;
  default:
    return 0xffff;
  }
}

CPickup *GtasamfPickup(gtasamf_i32 kind, gtasamf_i32 index) {
  UInt16 model = GtasamfPickupModel(kind);
  gtasamf_i32 seen = 0;
  for (int i = 0; i < NUMPICKUPS; i++)
    if (CPickups::aPickUps[i].MI == model && seen++ == index)
      return &CPickups::aPickUps[i];
  return NULL;
}

CStuntJump *GtasamfJump(gtasamf_i32 index) {
  CStuntJumpPool *pool = CStuntJumpManager::mp_poolStuntJumps;
  if (!pool)
    return NULL;
  gtasamf_i32 seen = 0;
  for (int i = 0; i < pool->GetSize(); i++)
    if (!pool->GetIsFree(i) && seen++ == index)
      return pool->GetSlot(i);
  return NULL;
}

gtasamf_i32 GtasamfCollectibleCount(gtasamf_i32 kind) {
  gtasamf_i32 n = 0;
  if (kind == 0)
    return (gtasamf_i32)CTagManager::GetNumTags();
  if (kind == 4) {
    while (GtasamfJump(n))
      n++;
    return n;
  }
  while (GtasamfPickup(kind, n))
    n++;
  return n;
}

int GtasamfCollectibleGet(gtasamf_i32 kind, gtasamf_i32 i, float out[3],
                          gtasamf_i32 *collected) {
  CVector pos;
  if (i < 0)
    return 0;
  if (kind == 0) {
    if ((uint32)i >= CTagManager::GetNumTags())
      return 0;
    pos = CTagManager::GetTagPos(i);
    // the tag at that place: CTagManager keeps its table private
    CEntity *tag = CTagManager::GetNearestTag(pos);
    *collected = tag && CTagManager::GetAlpha(tag) > TAG_SPRAYED_ALPHA;
  } else if (kind == 4) {
    CStuntJump *jump = GtasamfJump(i);
    if (!jump)
      return 0;
    pos = (jump->m_bbStart.m_vecMin + jump->m_bbStart.m_vecMax) * 0.5f;
    *collected = jump->m_bPassed;
  } else {
    CPickup *pickup = GtasamfPickup(kind, i);
    if (!pickup)
      return 0;
    pos = pickup->GetCoors();
    *collected = pickup->Type == PICKUP_NONE; // removed once collected
  }
  out[0] = pos.x;
  out[1] = pos.y;
  out[2] = pos.z;
  return 1;
}

// Radar blips. CRadar has no call to move a coordinate blip or change its
// range, so a blip is made again: the ids gtasamf holds stay the same
struct GtasamfBlip {
  int32 game;
  CVector pos;
  gtasamf_i32 icon;
  UInt32 colour;
  bool always;
};
std::map<gtasamf_i32, GtasamfBlip> gtasamfBlips;
gtasamf_i32 gtasamfNextBlip = 1;

// the icons SA has no radar sprite for: coloured blips (RGBA)
UInt32 GtasamfIconColour(gtasamf_i32 icon, UInt32 rgba) {
  switch (icon) {
  case 2:
    return 0x4fa3ffff; // camera
  case 3:
    return 0xffd200ff; // horseshoe
  case 4:
    return 0xf0f0f0ff; // oyster
  case 5:
    return 0xff5a3cff; // unique jump
  default:
    return rgba;
  }
}

bool GtasamfBlipCreate(GtasamfBlip &b) {
  b.game = b.always
               ? CRadar::SetCoordBlip(BLIPTYPE_COORDS, b.pos, b.colour,
                                      BLIPDISPLAY_BLIPONLY, NULL)
               : CRadar::SetShortRangeCoordBlip(
                     BLIPTYPE_COORDS, b.pos, b.colour, BLIPDISPLAY_BLIPONLY,
                     NULL);
  if (b.game < 0)
    return false;
  if (b.icon == 1) // a tag
    CRadar::SetBlipSprite(b.game, RADAR_SPRITE_SPRAY);
  return true;
}

gtasamf_i32 GtasamfBlipAdd(const float xyz[3], gtasamf_i32 icon,
                           gtasamf_u32 rgba) {
  GtasamfBlip b;
  b.pos = CVector(xyz[0], xyz[1], xyz[2]);
  b.icon = icon;
  b.colour = GtasamfIconColour(icon, rgba);
  b.always = false;
  if (!GtasamfBlipCreate(b))
    return -1; // the radar is full
  gtasamf_i32 id = gtasamfNextBlip++;
  gtasamfBlips[id] = b;
  return id;
}

void GtasamfBlipRemake(gtasamf_i32 id, const CVector *pos, int always) {
  std::map<gtasamf_i32, GtasamfBlip>::iterator it = gtasamfBlips.find(id);
  if (it == gtasamfBlips.end())
    return;
  CRadar::ClearBlip(it->second.game);
  if (pos)
    it->second.pos = *pos;
  if (always >= 0)
    it->second.always = always != 0;
  if (!GtasamfBlipCreate(it->second))
    gtasamfBlips.erase(it);
}

void GtasamfBlipMove(gtasamf_i32 id, const float xyz[3]) {
  CVector pos(xyz[0], xyz[1], xyz[2]);
  GtasamfBlipRemake(id, &pos, -1);
}

void GtasamfBlipAlwaysVisible(gtasamf_i32 id, gtasamf_i32 on) {
  std::map<gtasamf_i32, GtasamfBlip>::iterator it = gtasamfBlips.find(id);
  if (it != gtasamfBlips.end() && it->second.always != (on != 0))
    GtasamfBlipRemake(id, NULL, on != 0);
}

void GtasamfBlipRemove(gtasamf_i32 id) {
  std::map<gtasamf_i32, GtasamfBlip>::iterator it = gtasamfBlips.find(id);
  if (it == gtasamfBlips.end())
    return;
  CRadar::ClearBlip(it->second.game);
  gtasamfBlips.erase(it);
}

void GtasamfHelpMessage(const char *utf8) {
  // the game copies the text into its own buffer (CHud::SetHelpMessage)
  CHud::SetHelpMessage(utf8, false, false, false);
}

} // namespace

const gtasamf_embed_game *GtasamfGameTable() {
  static const gtasamf_embed_game table = {sizeof(gtasamf_embed_game),
                                           GtasamfPlayerPosition,
                                           GtasamfPlayerStatus,
                                           GtasamfPlayerVehicleModel,
                                           GtasamfScriptGlobal,
                                           GtasamfStatGet,
                                           GtasamfZoneCount,
                                           GtasamfZoneInfo,
                                           GtasamfCollectibleCount,
                                           GtasamfCollectibleGet,
                                           GtasamfBlipAdd,
                                           GtasamfBlipMove,
                                           GtasamfBlipAlwaysVisible,
                                           GtasamfBlipRemove,
                                           GtasamfHelpMessage};
  return &table;
}
