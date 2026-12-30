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

// the settings in use: Medium's until LoadGraphicsQuality reads sa.ini's
static CGraphicsQuality Chosen = {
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

static void Save() {
  CUserSettings::WriteGraphicsQuality(Chosen, CUserSettings::GetDocument());
  CUserSettings::Save();
}

// the mirror's buffer is made at its size when a mirror is next in view
// (CMirrors::BeforeMainRender's CreateBuffer)
static void FreeMirrorBuffer() {
  if (CMirrors::pBuffer) {
    RwRasterDestroy(CMirrors::pBuffer);
    CMirrors::pBuffer = nullptr;
  }
  if (CMirrors::pZBuffer) {
    RwRasterDestroy(CMirrors::pZBuffer);
    CMirrors::pZBuffer = nullptr;
  }
}

static RwTexture *SetTextureAnisotropyCB(RwTexture *pTexture, void *pLevel) {
  if (RpAnisotTextureGetMaxAnisotropy(pTexture) >= 1)
    RpAnisotTextureSetMaxAnisotropy(pTexture, (RwInt8)(intptr_t)pLevel);
  return pTexture;
}

// PC gave a texture its anisotropy as it was read (RwTextureGtaStreamRead): the
// ones loaded already are given the new one too, so it shows at once
static void ApplyAnisotropyToLoadedTextures() {
  if (!AnisoAvailable)
    return;
  void *pLevel = (void *)(intptr_t)TextureAnisotropyLevel();
  for (int32 i = 0; i < CTxdStore::GetNumSlots(); i++) {
    if (CTxdStore::IsValidSlot(i) && CTxdStore::GetTxd(i))
      RwTexDictionaryForAllTextures(CTxdStore::GetTxd(i),
                                    SetTextureAnisotropyCB, pLevel);
  }
}

int GetShadowQuality() { return Chosen.shadow; }
void SetShadowQuality(int quality) {
  Chosen.shadow = quality;
  Save();
}

int GetParticleQuality() { return Chosen.particle; }
void SetParticleQuality(int quality) {
  Chosen.particle = quality;
  Save();
}

int GetVegetationQuality() { return Chosen.vegetation; }
void SetVegetationQuality(int quality) {
  Chosen.vegetation = quality;
  Save();
}

int GetReflectionQuality() { return Chosen.reflection; }
void SetReflectionQuality(int quality) {
  if (quality != Chosen.reflection)
    FreeMirrorBuffer();
  Chosen.reflection = quality;
  Save();
}

int GetCloudQuality() { return Chosen.cloud; }
void SetCloudQuality(int quality) {
  Chosen.cloud = quality;
  Save();
}

int GetTextureAnisotropy() { return Chosen.anisotropy; }
void SetTextureAnisotropy(int anisotropy) {
  bool8 bChanged = anisotropy != Chosen.anisotropy;
  Chosen.anisotropy = anisotropy;
  Save();
  if (bChanged)
    ApplyAnisotropyToLoadedTextures();
}

int TextureAnisotropyLevel() {
  int maximum = AnisoAvailable ? RpAnisotGetMaxSupportedMaxAnisotropy() : 1;
  if (Chosen.anisotropy == TEXTURE_ANISOTROPY_MAX ||
      Chosen.anisotropy > maximum)
    return maximum;
  return Chosen.anisotropy;
}

// the row's levels: off, 2, 4 and 8 samples below the card's most, then its
// most (TEXTURE_ANISOTROPY_MAX, PC's at FX High and Very High)
static const int AnisotropyLevels[] = {TEXTURE_ANISOTROPY_OFF, 2, 4, 8,
                                       TEXTURE_ANISOTROPY_MAX};
#define NUM_ANISOTROPY_LEVELS                                                  \
  ((int)(sizeof(AnisotropyLevels) / sizeof(AnisotropyLevels[0])))

static int MaxAnisotropyShown() {
  int maximum = AnisoAvailable ? RpAnisotGetMaxSupportedMaxAnisotropy() : 16;
  return maximum > 1 ? maximum : 16;
}

int TextureAnisotropyShown() {
  if (Chosen.anisotropy == TEXTURE_ANISOTROPY_MAX ||
      Chosen.anisotropy > MaxAnisotropyShown())
    return MaxAnisotropyShown();
  return Chosen.anisotropy;
}

int NextTextureAnisotropy(int anisotropy, int step) {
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

bool IsTextureAnisotropyAvailable() { return AnisoAvailable; }

bool LoadGraphicsQuality() {
  int result =
      CUserSettings::ReadGraphicsQuality(CUserSettings::GetDocument(), &Chosen);
  if (result != GRAPHICS_QUALITY_READ)
    Save(); // written in their place, once
  return result == GRAPHICS_QUALITY_NEW;
}

void SetGraphicsQualityFromFx(int fxQuality) {
  CGraphicsQuality quality;
  CUserSettings::GraphicsQualityFromFx(fxQuality, &quality);
  if (quality.reflection != Chosen.reflection)
    FreeMirrorBuffer();
  bool8 bAnisotropy = quality.anisotropy != Chosen.anisotropy;
  Chosen = quality;
  Save();
  if (bAnisotropy)
    ApplyAnisotropyToLoadedTextures();
}

int GraphicsQualityToFx() { return CUserSettings::GraphicsQualityToFx(Chosen); }
