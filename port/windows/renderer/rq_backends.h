// written by tools/windowsrender.py: the render queue backends the Windows exes link (rq/RQBackend.cpp; on
// Linux port/linux/CMakeLists.txt writes its own)
#define GTASA_RQ_BACKENDS RQ_BACKEND("gles2", gles2_) RQ_BACKEND("vulkan", vk_) RQ_BACKEND("d3d11", d3d11_) RQ_BACKEND("d3d12", d3d12_)
