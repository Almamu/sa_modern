#pragma once

// Not PC's (#6026): PC's Visual FX Quality (g_fx's FxQuality_e) split into one
// setting for each thing it decided, each kept in sa.ini's [Display]. The
// user's levels (2026-12-29): Medium is PC at FX Very High, and PC's lower FX
// levels are the levels below it, where they differ; above Medium is the port's
// own. Shadow Quality (ShadowQuality.h) is one of them. A sa.ini from before
// has VisualFXQuality only: CGraphicsQualityMgr::Load takes them from it, once
// (UserSettings.cpp's CUserSettings::ReadGraphicsQuality). The settings show at
// once.

// Particle Quality ([Display] ParticleQuality): FxManager_c::CreateFxSystem's
// rate, FxSystem_c::AddParticle's skips, Fx_c::AddWheelSand/AddWheelDust's
// frames
enum eParticleQuality {
  PARTICLE_QUALITY_VERY_LOW, // FX Low: rate 0.5, half the particles skipped
  PARTICLE_QUALITY_LOW,      // FX Medium: rate 0.75, a quarter skipped
  PARTICLE_QUALITY_MEDIUM,   // FX High and Very High: all of them
  PARTICLE_QUALITY_HIGH,     // the port's: and the wheels' dust and sand on
                             // every frame (Fx_c::AddWheelSand/AddWheelDust)
  NUM_PARTICLE_QUALITIES,
};

// Vegetation ([Display] VegetationQuality): the grass (CPlantMgr::Render,
// CGrassRenderer::DrawTriPlants)
enum eVegetationQuality {
  VEGETATION_QUALITY_OFF,    // FX Low: no grass
  VEGETATION_QUALITY_LOW,    // FX Medium: to half its range
  VEGETATION_QUALITY_MEDIUM, // FX High and Very High: its whole range
  NUM_VEGETATION_QUALITIES,
};

// Reflections ([Display] ReflectionQuality): the mirror's buffer
// (CMirrors::CreateBuffer) and the cars' specular pass on their LODs
// (CustomCarEnvMapPipeline)
enum eReflectionQuality {
  REFLECTION_QUALITY_VERY_LOW, // FX Low: a 512x256 mirror buffer
  REFLECTION_QUALITY_LOW,      // FX Medium: 1024x512
  REFLECTION_QUALITY_MEDIUM,   // FX High and Very High: and the LODs' specular
  REFLECTION_QUALITY_HIGH,     // the port's: a 2048x1024 mirror buffer
  NUM_REFLECTION_QUALITIES,
};

// Cloud Quality ([Display] CloudQuality): the share of the volumetric clouds
// drawn (CClouds::VolumetricCloudsRender)
enum eCloudQuality {
  CLOUD_QUALITY_VERY_LOW, // FX Low: 50%
  CLOUD_QUALITY_LOW,      // FX Medium: 66%
  CLOUD_QUALITY_MEDIUM,   // FX High and Very High: all of them
  NUM_CLOUD_QUALITIES,
};

// Texture Filtering ([Display] Anisotropy): the textures' anisotropy
// (RwTextureGtaStreamRead). 0 the card's maximum, PC's at FX High and Very
// High; 1 none, PC's below; 2, 4, 8 or 16 that many (the card's maximum at
// most)
#define TEXTURE_ANISOTROPY_MAX 0
#define TEXTURE_ANISOTROPY_OFF 1

struct CGraphicsQuality;
struct RwTexture;

// #6145: was free functions (GetParticleQuality and the others; Load was
// LoadGraphicsQuality, SetFromFx SetGraphicsQualityFromFx, ToFx
// GraphicsQualityToFx) and file-scope state. CGraphicsQuality (UserSettings.h)
// is the settings' values
class CGraphicsQualityMgr {
public:
  // GraphicsQuality.cpp's Shadow Quality (ShadowQuality.h): sa.ini's value
  // (SHADOW_QUALITY_MEDIUM without one), and the row's change, written back
  static int GetShadowQuality();
  static void SetShadowQuality(int quality);

  static int GetParticleQuality();
  static void SetParticleQuality(int quality);
  static int GetVegetationQuality();
  static void SetVegetationQuality(int quality);
  static int GetReflectionQuality();
  static void SetReflectionQuality(int quality);
  static int GetCloudQuality();
  static void SetCloudQuality(int quality);
  static int GetTextureAnisotropy();
  static void SetTextureAnisotropy(int anisotropy);
  // the anisotropy a texture is given: none (1) to the card's maximum
  static int TextureAnisotropyLevel();
  // the Texture Filtering row's (#6026): the level it shows (1 off, else the
  // samples; the default, the card's most, as 16 where the card says nothing),
  // the next or the one before (step 1 or -1, wrapping), and whether the
  // renderer has anisotropic filtering at all (Direct3D 9)
  static int TextureAnisotropyShown();
  static int NextTextureAnisotropy(int anisotropy, int step);
  static bool IsTextureAnisotropyAvailable();

  // CMenuManager::LoadSettings: sa.ini's settings, or (a sa.ini from before
  // #6026) Visual FX Quality's, written in their place. True if there were no
  // settings at all (a new sa.ini): Medium's
  static bool Load();
  // every setting at an FX level's (the Visual FX Quality row's)
  static void SetFromFx(int fxQuality);
  // the FX level the settings are closest to, for sa.ini's VisualFXQuality
  static int ToFx();

private:
  // the settings in use: Medium's until Load reads sa.ini's
  static CGraphicsQuality ms_Chosen;

  static void Save();
  static void FreeMirrorBuffer();
  static RwTexture *SetTextureAnisotropyCB(RwTexture *pTexture, void *pLevel);
  static void ApplyAnisotropyToLoadedTextures();
  static int MaxAnisotropyShown();
};
