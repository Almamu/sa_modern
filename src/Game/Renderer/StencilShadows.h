// PC only: StencilShadows.cpp's functions that other units call. libGTASA has
// no stencil shadows; these are their home, with StencilShadows.cpp's
// signatures.
#pragma once

class CEntity;
class CVector;

bool AreStencilShadowsEnabled();
bool InitStencilShadows();
bool SetStencilShadowLightDirection(const CVector &vecDirection);
void ShutdownStencilShadows();
bool RenderStencilShadows();
bool CStencilShadows__Process(const CVector &vecCentre);
// #6013: one entity's stencil shadow drawn at this fraction of its strength (a
// bike crossfading into its rider's real-time shadow); nullptr for none
void SetStencilShadowFade(CEntity *pEntity, float fade);
