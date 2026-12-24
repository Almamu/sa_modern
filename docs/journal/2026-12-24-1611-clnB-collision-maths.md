# 2026-12-24: Collision and Maths without their matching-only forms (#5854, clnB)

**Done**
- `src/Game/Collision/` and `src/Game/Maths/`: every FAKEMATCH tag and "was FAKEMATCH" note (17) is gone, with the
  code that only held the original's bytes: TestSphereTriangle's two dead debug blocks (#2721), CColAccel::startCache's
  dead `new` (#3017), the IL-only includes of ColModel.cpp, Matrix.cpp and Quaternion.cpp (#4918),
  `__declspec(align(4))` on ms_colModelCutObj (#3377), the brackets on MultNorm's and the wheel offsets' products
  (#2818, #2344), the uncalled MatrixReturnThis (#3016), CBoundingBox::GetBoundRadius defined after CColModel (in the
  class now, as Android has it, #4863), and the matching logs ahead of TestSphereTriangle and ProcessColModels.

**Learned**
- **Behaviour-neutral, checked by the compiler:** each changed unit built as the port builds it, to LLVM IR at -O2,
  before and after: Collision.cpp, ColModel.cpp, ColAccel.cpp and Quaternion.cpp give the same IR; Matrix.cpp differs
  by MatrixReturnThis alone.
- **The frames are the same:** the scene hook's 8 scenes (gles2 on llvmpipe, Vulkan on the GPU) differ from main's no
  more than two runs of main do.
