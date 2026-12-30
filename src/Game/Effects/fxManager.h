// Partial: declarations are added as decompiled units need them.
#pragma once

#include <rwcore.h>

#include "../Core/dma.h"
#include "fxList.h"
#include "fxMem.h"
#include "fxSystem.h"

// names ours, not the original's (unconfirmed)
#define FX_NUM_TEMP_MATRICES 8        // FxRwMatrixCreate's matrices
#define FX_NUM_EMITTER_PARTICLES 1000 // the particles all emitters share
// #6063: PC's 1000 particles are the first block. When they're all in use,
// GetParticle takes another block of FX_NUM_EMITTER_PARTICLES from the effects'
// memory pool, up to FX_MAX_EMITTER_PARTICLES in all, where PC's emitters made
// none (or freed one of another system's, FreeUpParticle). The blocks go back
// with the pool when the effects project is unloaded. The name is ours
#define FX_MAX_EMITTER_PARTICLES 16000
// a random float in [-1, 1), as the effects write it (needs rand from
// stdlib.h). Its own parentheses are what FxInfoNoise_c::GetValue and
// FxInfoJitter_c::GetValue need (#1766), and the other matched users take it
// too; the product's own parentheses are what FxEmitter_c::CreateParticle
// (4a2580) and FxInfoGroundCollide_c::GetValue (4a7100), both matched now,
// need: Android's `(rand() % 10000) * 0.0002f - 1.0f` leaves them 33 bytes off
#define FX_RAND_SIGNED() (((rand() % 10000) * 0.0002f) - 1.0f)

class FxEmitterPrt_c;
class Particle_c;

// 0xbc bytes: FxSphere_c::operator new takes g_fxMan.m_fxMemPool at 0xac
class FxManager_c {
  // the particles come from, and go back to, the manager
  friend class FxEmitterBP_c;
  friend class FxEmitter_c;
  // the wind's direction and strength are the manager's
  friend class FxInfoWind_c;

  TList_c<FxSystemBP_c> m_fxSystemBPList;
  TList_c<FxSystem_c> m_fxSystemList;
  FxEmitterPrt_c *m_emitterParticles;
  TList_c<Particle_c> m_emitterParticleList;
  // #6063: the particles in the blocks taken so far (FX_MAX_EMITTER_PARTICLES)
  int32 m_nNumEmitterParticles;
  int32 m_txdIndex;
  RwV3d *m_windDir;
  float *m_windStrength;
  FxFrustumInfo_c m_frustumInfo;
  int32 m_currTempMatrix;
  // a stack: FxRwMatrixCreate takes the next, FxRwMatrixDestroy gives back the
  // last
  RwMatrix *m_pFxMatrices[FX_NUM_TEMP_MATRICES];

public:
  FxMemoryPool_c m_fxMemPool;
  bool8 m_foundHeatHazeInfo;
  // #6075: the emitters' particles free (the list they're taken from), and
  // (#6063) all there are, the blocks taken so far: the performance overlay's
  int32 GetNumFreeParticles() { return m_emitterParticleList.GetNumItems(); }
  int32 GetNumParticles() const { return m_nNumEmitterParticles; }
  FxManager_c();
  ~FxManager_c();
  bool8 Init();
  void Exit();
  void Update(RwCamera *camPtr, float deltaTime);
  void Render(RwCamera *camPtr, bool8 doHeatHaze);
  bool8 LoadFxProject(const char *filename);
  void UnloadFxProject();
  FxSystem_c *CreateFxSystem(const char *bpName, RwMatrix *offsetMat,
                             RwMatrix *parentMat, bool8 forceCreation);
  FxSystem_c *CreateFxSystem(const char *bpName, RwV3d *offsetPos,
                             RwMatrix *parentMat, bool8 forceCreation);
  FxSystem_c *CreateFxSystem(FxSystemBP_c *fxSysBPPtr, RwMatrix *offsetMat,
                             RwMatrix *parentMat, bool8 forceCreation);
  FxSystem_c *CreateFxSystem(FxSystemBP_c *fxSysBPPtr, RwV3d *offsetPos,
                             RwMatrix *parentMat, bool8 forceCreation);
  void DestroyFxSystem(FxSystem_c *fxSysPtr);
  void DestroyAllFxSystems();
  void DetachFromMatrices(RwMatrix *matrices, int32 numMatrices);
  FxSystemBP_c *FindFxSystemBP(const char *name);
  void SetWindData(RwV3d *dir, float *strength);
  FxFrustumInfo_c *GetFrustumInfo();
  RwMatrix *FxRwMatrixCreate();
  void FxRwMatrixDestroy(RwMatrix *pTempMatrix);

private:
  bool8 ShouldCreate(FxSystemBP_c *fxSysBPPtr, RwMatrix *offsetMat,
                     RwMatrix *parentMat, bool8 forceCreation);
  FxSystemBP_c *LoadFxSystemBP(const char *filename, s_native fileId);
  Particle_c *GetParticle(int8 primType);
  bool8 AddEmitterParticles(); // #6063: another block of particles
  void ReturnParticle(FxEmitterPrt_c *prtPtr);
  void CalcFrustumInfo(RwCamera *camPtr);
  void FreeUpParticle();
};

extern FxManager_c g_fxMan;
