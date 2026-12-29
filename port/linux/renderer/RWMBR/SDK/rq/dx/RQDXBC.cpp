// PC: the Direct3D renderers' DXBC table's lookup (#6018, RQDXBC.h). The
// stream is unpacked as the Vulkan backend's SPIR-V is (RQVKDevice.cpp's
// SPIRVStream: RQVKGLSL.h's tokens), once, at the first lookup.
#include "RQDXBC.h"

#include <vector>

namespace dx {

namespace {

std::vector<uint32_t> Unpack() {
  std::vector<uint32_t> stream;
  stream.reserve(dxbcStreamWords);
  for (unsigned at = 0; at < dxbcPackedWords;) {
    uint32_t token = dxbcPacked[at++];
    size_t count = token >> 1;
    if (token & 1) {
      // a copy: count words from the distance back in the stream
      if (at >= dxbcPackedWords || dxbcPacked[at] > stream.size())
        break;
      size_t from = stream.size() - dxbcPacked[at++];
      for (size_t i = 0; i < count; i++)
        stream.push_back(stream[from + i]);
    } else {
      // a literal run
      if (count > dxbcPackedWords - at)
        break;
      stream.insert(stream.end(), dxbcPacked + at, dxbcPacked + at + count);
      at += (unsigned)count;
    }
  }
  return stream;
}

} // namespace

const void *FindDXBC(uint64_t key, size_t *bytes) {
  *bytes = 0;
  static const std::vector<uint32_t> stream = Unpack();
  unsigned low = 0, high = dxbcTableSize;
  while (low < high) {
    unsigned middle = (low + high) / 2;
    if (dxbcTable[middle].key < key)
      low = middle + 1;
    else
      high = middle;
  }
  if (low >= dxbcTableSize || dxbcTable[low].key != key ||
      (size_t)dxbcTable[low].offset + dxbcTable[low].words > stream.size())
    return nullptr;
  *bytes = (size_t)dxbcTable[low].words * 4;
  return &stream[dxbcTable[low].offset];
}

} // namespace dx
