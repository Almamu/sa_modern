// Not PC's (#6026): Visual FX Quality's split settings (GraphicsQuality.h) and
// Shadow Quality (ShadowQuality.h), kept in sa.ini's [Display]
// (UserSettings.cpp's CUserSettings::ReadGraphicsQuality and
// CUserSettings::WriteGraphicsQuality)
#include "GraphicsQuality.h"
#include "../Core/UserSettings.h"
#include "../RwStuff/TxdStore.h"
#include "ShadowQuality.h"
#include "specialfx.h"
#include <rpanisot.h>
#include <rwcore.h>
#include <stdint.h>

extern bool AnisoAvailable; // TxdLoad.cpp's: the card has anisotropy

// the settings in use: Medium's until Load reads sa.ini's
CGraphicsQuality CGraphicsQualityMgr::ms_Chosen = {
    SHADOW_QUALITY_MEDIUM,     PARTICLE_QUALITY_MEDIUM,
    VEGETATION_QUALITY_MEDIUM, REFLECTION_QUALITY_MEDIUM,
    CLOUD_QUALITY_MEDIUM,      TEXTURE_ANISOTROPY_MAX};

static_assert(NUM_SHADOW_QUALITIES == USER_SETTINGS_NUM_SHADOW_QUALITIES &&
                  SHADOW_QUALITY_MEDIUM == USER_SETTINGS_SHADOW_QUALITY_MEDIUM,
              "UserSettings.h's shadow levels");
static_assert(NUM_PARTICLE_QUALITIES == USER_SETTINGS_NUM_PARTICLE_QUALITIES &&
                  NUM_VEGETATION_QUALITIES ==
                      USER_SETTINGS_NUM_VEGETATION_QUALITIES &&
                  NUM_REFLECTION_QUALITIES ==
                      USER_SETTINGS_NUM_REFLECTION_QUALITIES &&
                  NUM_CLOUD_QUALITIES == USER_SETTINGS_NUM_CLOUD_QUALITIES,
              "UserSettings.h's levels");

void CGraphicsQualityMgr::Save() {
  CUserSettings::WriteGraphicsQuality(ms_Chosen, CUserSettings::GetDocument());
  CUserSettings::Save();
}

// the mirror's buffer is made at its size when a mirror is next in view
// (CMirrors::BeforeMainRender's CreateBuffer)
void CGraphicsQualityMgr::FreeMirrorBuffer() {
  if (CMirrors::pBuffer) {
    RwRasterDestroy(CMirrors::pBuffer);
    CMirrors::pBuffer = nullptr;
  }
  if (CMirrors::pZBuffer) {
    RwRasterDestroy(CMirrors::pZBuffer);
    CMirrors::pZBuffer = nullptr;
  }
}

RwTexture *CGraphicsQualityMgr::SetTextureAnisotropyCB(RwTexture *pTexture,
                                                       void *pLevel) {
  if (RpAnisotTextureGetMaxAnisotropy(pTexture) >= 1)
    RpAnisotTextureSetMaxAnisotropy(pTexture, (RwInt8)(intptr_t)pLevel);
  return pTexture;
}

// PC gave a texture its anisotropy as it was read (RwTextureGtaStreamRead): the
// ones loaded already are given the new one too, so it shows at once
void CGraphicsQualityMgr::ApplyAnisotropyToLoadedTextures() {
  if (!AnisoAvailable)
    return;
  void *pLevel =
      reinterpret_cast<void *>(static_cast<intptr_t>(TextureAnisotropyLevel()));
  for (int32 i = 0; i < CTxdStore::GetNumSlots(); i++) {
    if (CTxdStore::IsValidSlot(i) && CTxdStore::GetTxd(i))
      RwTexDictionaryForAllTextures(CTxdStore::GetTxd(i),
                                    SetTextureAnisotropyCB, pLevel);
  }
}

int CGraphicsQualityMgr::GetShadowQuality() { return ms_Chosen.shadow; }
void CGraphicsQualityMgr::SetShadowQuality(int quality) {
  ms_Chosen.shadow = quality;
  Save();
}

int CGraphicsQualityMgr::GetParticleQuality() { return ms_Chosen.particle; }
void CGraphicsQualityMgr::SetParticleQuality(int quality) {
  ms_Chosen.particle = quality;
  Save();
}

int CGraphicsQualityMgr::GetVegetationQuality() { return ms_Chosen.vegetation; }
void CGraphicsQualityMgr::SetVegetationQuality(int quality) {
  ms_Chosen.vegetation = quality;
  Save();
}

int CGraphicsQualityMgr::GetReflectionQuality() { return ms_Chosen.reflection; }
void CGraphicsQualityMgr::SetReflectionQuality(int quality) {
  if (quality != ms_Chosen.reflection)
    FreeMirrorBuffer();
  ms_Chosen.reflection = quality;
  Save();
}

int CGraphicsQualityMgr::GetCloudQuality() { return ms_Chosen.cloud; }
void CGraphicsQualityMgr::SetCloudQuality(int quality) {
  ms_Chosen.cloud = quality;
  Save();
}

int CGraphicsQualityMgr::GetTextureAnisotropy() { return ms_Chosen.anisotropy; }
void CGraphicsQualityMgr::SetTextureAnisotropy(int anisotropy) {
  bool bChanged = anisotropy != ms_Chosen.anisotropy;
  ms_Chosen.anisotropy = anisotropy;
  Save();
  if (bChanged)
    ApplyAnisotropyToLoadedTextures();
}

int CGraphicsQualityMgr::TextureAnisotropyLevel() {
  int maximum = AnisoAvailable ? RpAnisotGetMaxSupportedMaxAnisotropy() : 1;
  if (ms_Chosen.anisotropy == TEXTURE_ANISOTROPY_MAX ||
      ms_Chosen.anisotropy > maximum)
    return maximum;
  return ms_Chosen.anisotropy;
}

// the row's levels: off, 2, 4 and 8 samples below the card's most, then its
// most (TEXTURE_ANISOTROPY_MAX, PC's at FX High and Very High)
static const int AnisotropyLevels[] = {TEXTURE_ANISOTROPY_OFF, 2, 4, 8,
                                       TEXTURE_ANISOTROPY_MAX};
#define NUM_ANISOTROPY_LEVELS                                                  \
  ((int)(sizeof(AnisotropyLevels) / sizeof(AnisotropyLevels[0])))

int CGraphicsQualityMgr::MaxAnisotropyShown() {
  int maximum = AnisoAvailable ? RpAnisotGetMaxSupportedMaxAnisotropy() : 16;
  return maximum > 1 ? maximum : 16;
}

int CGraphicsQualityMgr::TextureAnisotropyShown() {
  if (ms_Chosen.anisotropy == TEXTURE_ANISOTROPY_MAX ||
      ms_Chosen.anisotropy > MaxAnisotropyShown())
    return MaxAnisotropyShown();
  return ms_Chosen.anisotropy;
}

int CGraphicsQualityMgr::NextTextureAnisotropy(int anisotropy, int step) {
  const int maximum = MaxAnisotropyShown();
  int i = NUM_ANISOTROPY_LEVELS - 1; // the most, or a value past it
  for (int j = 0; j < NUM_ANISOTROPY_LEVELS - 1; j++)
    if (AnisotropyLevels[j] == anisotropy && anisotropy < maximum)
      i = j;
  do // past a level the card hasn't (8 where its most is 4)
    i = (i + step + NUM_ANISOTROPY_LEVELS) % NUM_ANISOTROPY_LEVELS;
  while (AnisotropyLevels[i] != TEXTURE_ANISOTROPY_MAX &&
         AnisotropyLevels[i] >= maximum);
  return AnisotropyLevels[i];
}

bool CGraphicsQualityMgr::IsTextureAnisotropyAvailable() {
  return AnisoAvailable;
}

bool CGraphicsQualityMgr::Load() {
  int result = CUserSettings::ReadGraphicsQuality(CUserSettings::GetDocument(),
                                                  &ms_Chosen);
  if (result != GRAPHICS_QUALITY_READ)
    Save(); // written in their place, once
  return result == GRAPHICS_QUALITY_NEW;
}

void CGraphicsQualityMgr::SetFromFx(int fxQuality) {
  CGraphicsQuality quality;
  CUserSettings::GraphicsQualityFromFx(fxQuality, &quality);
  if (quality.reflection != ms_Chosen.reflection)
    FreeMirrorBuffer();
  bool bAnisotropy = quality.anisotropy != ms_Chosen.anisotropy;
  ms_Chosen = quality;
  Save();
  if (bAnisotropy)
    ApplyAnisotropyToLoadedTextures();
}

int CGraphicsQualityMgr::ToFx() {
  return CUserSettings::GraphicsQualityToFx(ms_Chosen);
}
