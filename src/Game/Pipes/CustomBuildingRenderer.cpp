#include "CustomBuildingRenderer.h"
#include "../Core/Clock.h"
#include "../Core/KeyGen.h"
#include "../RwStuff/PipelinePlugin.h"
#include "MBR/CustomBuildingPipeline.h"
#include "PrelitOnlyModels.h"
#include <rpskin.h>
#include <stdlib.h>

// The numbers left bare in this file (#4452): none counted. Named since: the
// day and night balance's times (CustomBuildingRenderer.h)

CCustomBuildingRenderer::CCustomBuildingRenderer() {}

CCustomBuildingRenderer::~CCustomBuildingRenderer() {}

RwBool CCustomBuildingRenderer::Initialise() {
  if (!CCustomBuildingPipeline::CreatePipe())
    return FALSE;

  if (!CCustomBuildingDNPipeline::CreatePipe())
    return FALSE;

  return TRUE;
}

void CCustomBuildingRenderer::Shutdown() {
  CCustomBuildingPipeline::DestroyPipe();
  CCustomBuildingDNPipeline::DestroyPipe();
}

RwBool CCustomBuildingRenderer::PluginAttach() {
  if (!CCustomBuildingDNPipeline::ExtraVertColourPluginAttach())
    return FALSE;

  return TRUE;
}

RpAtomic *CCustomBuildingRenderer::AtomicSetup(RpAtomic *pAtomic) {
  RpGeometry *pGeom = RpAtomicGetGeometry(pAtomic);

  // Fix from SilentPatch (MIT, by Silent): a skinned atomic keeps its skin
  // pipeline. A clump model whose geometry has night vertex colours, as the
  // parachute's has, was given the day-night building pipeline below in place
  // of the skin one, which draws the mesh unskinned, so the parachute never
  // showed its animations
  RxPipeline *pPipeline;
  RpAtomicGetPipeline(pAtomic, &pPipeline);
  if (pPipeline && pPipeline->pluginId == rwID_SKINPLUGIN &&
      CCustomBuildingDNPipeline::GetExtraVertColourPtr(pGeom) &&
      pGeom->preLitLum)
    return pAtomic;

  // PC has no test of the geometry's prelit flags here, only the extra vertex
  // colours
  if (CCustomBuildingDNPipeline::GetExtraVertColourPtr(pGeom) &&
      pGeom->preLitLum)
    return CCustomBuildingDNPipeline::CustomPipeAtomicSetup(pAtomic);

  return CCustomBuildingPipeline::CustomPipeAtomicSetup(pAtomic);
}

RwBool CCustomBuildingRenderer::IsCBPCPipelineAttached(RpAtomic *pAtomic) {
  const uint32 pipelineID = GetPipelineID(pAtomic);
  RpGeometry *pGeom = RpAtomicGetGeometry(pAtomic);

  if (pipelineID == CUSTOM_BUILDING_PIPE_ID ||
      pipelineID == CUSTOM_BUILDING_DN_PIPE_ID)
    return TRUE;

  if (CCustomBuildingDNPipeline::GetExtraVertColourPtr(pGeom) &&
      pGeom->preLitLum)
    return TRUE;

  return FALSE;
}

static int CompareModelKeys(const void *a, const void *b) {
  const uint32 keyA = *(const uint32 *)a, keyB = *(const uint32 *)b;
  return keyA < keyB ? -1 : keyA > keyB ? 1 : 0;
}

// #5993: whether a model (its CBaseModelInfo::GetHashKey) is one of
// PrelitOnlyModels.h's, their keys sorted at the first call. Real name
// unknown: new
static bool IsPrelitOnlyModel(uint32 modelKey) {
  static const size_t NUM_MODELS =
      sizeof(PrelitOnlyModels) / sizeof(PrelitOnlyModels[0]);
  static uint32 keys[NUM_MODELS];
  static bool keysMade;
  if (!keysMade) {
    for (size_t i = 0; i < NUM_MODELS; i++)
      keys[i] = CKeyGen::GetUppercaseKey(PrelitOnlyModels[i]);
    qsort(keys, NUM_MODELS, sizeof(keys[0]), CompareModelKeys);
    keysMade = true;
  }
  return bsearch(&modelKey, keys, NUM_MODELS, sizeof(keys[0]),
                 CompareModelKeys) != nullptr;
}

// #5993: PC picks a building's pipeline from its DFF (IsCBPCPipelineAttached
// above): night vertex colours, or the pipeline plugin's id. A few hundred of
// PC 1.0's world models have prelight, day colours only, and no pipeline
// plugin, so they got RenderWare's default pipeline, and CEntity's
// CreateRwObject and CObject's constructor lit them as objects (bLightObject):
// in sweet2a, Sweet's fake entrance (sweet_faux_ent, black prelight) showed
// beige where the PS2 shows it black. The PS2's DFFs give those atomics a
// building pipeline (their right-to-render plugin), so an atomic of one of
// those models (PrelitOnlyModels.h, from both games' images) that has
// prelight, no night colours and no pipeline id is given the building
// pipeline's id here, before the model info's IsCBPCPipelineAttached: it's
// drawn with its prelight as every other building is, not lit as an object.
// The models the PS2 also lights (a held cigarette, the parachute pack...)
// aren't listed and stay as PC had them. Real name unknown: new
void CCustomBuildingRenderer::SetupPrelitOnlyAtomic(RpAtomic *pAtomic,
                                                    uint32 modelKey) {
  RpGeometry *pGeom = RpAtomicGetGeometry(pAtomic);
  if (GetPipelineID(pAtomic) != 0 ||
      !(RpGeometryGetFlags(pGeom) & rpGEOMETRYPRELIT) ||
      CCustomBuildingDNPipeline::GetExtraVertColourPtr(pGeom))
    return;

  if (IsPrelitOnlyModel(modelKey))
    SetPipelineID(pAtomic, CUSTOM_BUILDING_PIPE_ID);
}

void CCustomBuildingRenderer::UpdateDayNightBalanceParam() {
  float fBDN = 0.0f;
  const float minutes = CClock::GetMinutesSinceMidnight();

  // 1 is night and 0 day: night until 6:00, fading to day by 7:00, day until
  // 20:00, fading to night by 21:00
  if (minutes < BUILDING_DN_DAWN_START)
    fBDN = 1.0f;
  else if (minutes < BUILDING_DN_DAWN_END)
    fBDN = (BUILDING_DN_DAWN_END - minutes) / BUILDING_DN_FADE_MINUTES;
  else if (minutes < BUILDING_DN_DUSK_START)
    fBDN = 0.0f;
  else if (minutes < BUILDING_DN_DUSK_END)
    fBDN = 1.0f - (BUILDING_DN_DUSK_END - minutes) / BUILDING_DN_FADE_MINUTES;
  else
    fBDN = 1.0f;

  SetDayNightBalanceParam(fBDN);
}

void CCustomBuildingRenderer::Update() {
  UpdateDayNightBalanceParam();
  UpdateDNWorkingIndex(0);
}
