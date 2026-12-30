// RW's render states set to a number (#6074): RwRenderStateSet takes every
// value as a void *, so a blend mode, a cull mode, TRUE / FALSE or an alpha
// reference reached it only through a (void *) cast at each call. This takes
// the number and makes the one conversion here: intptr_t, so a signed value is
// widened as the cast did, and an unsigned one too. A pointer (a raster,
// nullptr) still goes to RwRenderStateSet itself. real name unknown: named
// after RwRenderStateSet (was a (void *) cast at each call)
#pragma once

#include <rwcore.h>
#include <stdint.h>

inline RwBool RwRenderStateSetValue(RwRenderState state, intptr_t value) {
  return RwRenderStateSet(state, reinterpret_cast<void *>(value));
}
