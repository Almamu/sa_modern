// PC: the Direct3D renderers' shaders (#6018), shared by the render queue's
// Direct3D 11 and Direct3D 12 backends of the Windows exes: the DXBC (shader
// model 5.0) of every shader the Vulkan backend has SPIR-V for, precompiled by
// tools/dxbc.py into port/windows/renderer/dx_dxbc_table.cpp from the same
// Vulkan GLSL (../vulkan/RQVKGLSL.h's TranslateGLSL, through glslc's SPIR-V and
// SPIRV-Cross's HLSL), and looked up by that GLSL's key (vk::SPIRVKey). Not
// Android's. Common code (rwmbr.vcxproj), outside the backends' sets: rq/dx is
// what the Direct3D backends share.
//
// The shaders' interface, which a backend binds:
// - DX_UNIFORM_REGISTER (b0): the uniforms, one constant buffer for both
//   stages, laid out as the Vulkan block (VKGLSL's uniforms and blockSize:
//   std140, the offsets SPIRV-Cross's packoffsets have);
// - DX_ATTRIB_SCALE_REGISTER (b1): DXAttribScale, a float for each vertex input
//   location: Direct3D has no USCALED or SSCALED vertex formats (GL's integers
//   read as floats without normalising), so a non-normalised byte or short
//   attribute is bound as UNORM or SNORM and its location's scale set
//   (DXAttributeScale's): the shader takes the input times it, rounded. 0 (an
//   unbound buffer's) leaves an input as it is: floats and normalised
//   attributes. Only the VAT_ locations (0-7) are scaled;
// - texture unit i (0-2) at texture and sampler register DX_TEXTURE_REGISTER
//   + i (t1-t3, s1-s3: the Vulkan bindings 1-3);
// - vertex input location n, a VAT_ attribute or the instance matrix's columns
//   (RQ_INSTANCE_LOCATION's 8-11), at semantic "TEXCOORD" index n.
// Each vertex's y is flipped (SPIRV-Cross's flip_vert_y): the images keep GL's
// row order, as on Metal (../metal/RQMTL.h): a render target's first row is the
// bottom one, viewports and scissors have GL's numbers, GL's counter-clockwise
// front faces are clockwise, and only the swap's pass turns the back buffer the
// right way up. The depth range is already 0..1 (RQVKGLSL.cpp's).
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "../RQEnums.h"

namespace dx {

enum {
  DX_UNIFORM_REGISTER = 0,
  DX_ATTRIB_SCALE_REGISTER = 1,
  DX_TEXTURE_REGISTER = 1,
  // the scaled inputs (VAT_MAX), and the scales' buffer: a float for each of
  // the 12 locations, as 3 float4s
  DX_ATTRIB_SCALED = VAT_MAX,
  DX_ATTRIB_SCALES = 12,
};

// b1's contents
struct DXAttribScale {
  float scale[DX_ATTRIB_SCALES];
};

// the scale an attribute of this format is read with
// (DX_ATTRIB_SCALE_REGISTER): 0 for floats and normalised ones, else the
// largest value of its UNORM or SNORM format (255, 127, 65535, 32767)
inline float DXAttributeScale(RQVertexAttributeFormat format, bool normalized) {
  if (normalized)
    return 0.0f;
  switch (format) {
  case VAF_Byte:
    return 127.0f;
  case VAF_UByte:
    return 255.0f;
  case VAF_Short:
    return 32767.0f;
  case VAF_UShort:
    return 65535.0f;
  default:
    return 0.0f;
  }
}

// the DXBC of the shader whose Vulkan GLSL has this key (vk::SPIRVKey(source,
// vertex)) and its size in bytes; NULL (and 0) when the table hasn't got it.
// The table is unpacked at the first call (thread-safe)
const void *FindDXBC(uint64_t key, size_t *bytes);

// the table (dx_dxbc_table.cpp, tools/dxbc.py's), sorted by key: each shader
// is `words` words at `offset` in the stream that dxbcPacked holds compressed,
// as vk::spirvPacked (RQVKGLSL.h's tokens)
struct DXBCEntry {
  uint64_t key;
  unsigned offset;
  unsigned words;
};
extern const DXBCEntry dxbcTable[];
extern const unsigned dxbcTableSize;
extern const uint32_t dxbcPacked[];
extern const unsigned dxbcPackedWords;
extern const unsigned dxbcStreamWords;

} // namespace dx
