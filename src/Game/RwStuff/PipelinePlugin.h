#pragma once

#include <rpworld.h>
#include <rwcore.h>

#include "../Core/dma.h"

RwBool PipelinePluginAttach();
uint32 GetPipelineID(RpAtomic *pAtomic);
uint32 SetPipelineID(RpAtomic *pAtomic, uint32 pipelineID);

// Not PC's (#5949, #6145): sa_modern's own part of the pipeline plugin, whose
// PC code is the free functions above. Real names unknown: none of this is
// PC's.
class CPipelinePlugin {
  friend RwBool PipelinePluginAttach();

  // a PS2 atomic's PDS rights: its PS2 pipeline's PC one taken
  static RwBool PipelinePS2Rights(void *pObject, RwInt32 offset, RwInt32 size,
                                  RwUInt32 extraData);
};
