#include "RQShader.h"
#include "RenderQueue.h"

void RQDrawIndexed(RQShader *withShader, RQDrawMode mode, unsigned int count,
                   void *indexOffset) {
  // PC (#6075): the performance overlay's count
  renderQueue->stats.Draw(mode, count, false);
  withShader->Select();
  renderQueue->QueueCommand(rqDrawIndexed);
  {
    const unsigned int send = mode;
    renderQueue->QueueData(&send, sizeof(send));
  }
  {
    const unsigned int send = count;
    renderQueue->QueueData(&send, sizeof(send));
  }
  {
    const void *send = indexOffset;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
}

void RQDrawNonIndexed(RQShader *withShader, RQDrawMode mode,
                      unsigned int offset, unsigned int count) {
  renderQueue->stats.Draw(mode, count, false); // PC (#6075)
  withShader->Select();
  renderQueue->QueueCommand(rqDrawNonIndexed);
  {
    const unsigned int send = mode;
    renderQueue->QueueData(&send, sizeof(send));
  }
  {
    const unsigned int send = offset;
    renderQueue->QueueData(&send, sizeof(send));
  }
  {
    const unsigned int send = count;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
}

// PC (perf1, #6005): the instance data the rqDrawIndexedInstanced after it draw
// at (RenderQueue.h): count object matrices, RQ_INSTANCE_STRIDE bytes each, at
// most RQ_INSTANCE_MAX
void RQInstanceData(const float *matrices, unsigned int count) {
  const unsigned int bytes = count * RQ_INSTANCE_STRIDE;
  renderQueue->stats.nextInstances = count; // PC (#6075): the overlay's copies
  renderQueue->PrepareFor(bytes + 64);
  renderQueue->QueueCommand(rqInstanceData);
  {
    const unsigned int send = count;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->QueueDataAligned(matrices, bytes);
  renderQueue->ApplyQueued();
}

// PC (perf1, #6005): rqDrawIndexed's draw at each of the instance data's
// matrices, with a SHADERFLAG_INSTANCED shader
void RQDrawIndexedInstanced(RQShader *withShader, RQDrawMode mode,
                            unsigned int count, void *indexOffset) {
  renderQueue->stats.Draw(mode, count, true); // PC (#6075)
  withShader->Select();
  renderQueue->QueueCommand(rqDrawIndexedInstanced);
  {
    const unsigned int send = mode;
    renderQueue->QueueData(&send, sizeof(send));
  }
  {
    const unsigned int send = count;
    renderQueue->QueueData(&send, sizeof(send));
  }
  {
    const void *send = indexOffset;
    renderQueue->QueueData(&send, sizeof(send));
  }
  renderQueue->ApplyQueued();
}
