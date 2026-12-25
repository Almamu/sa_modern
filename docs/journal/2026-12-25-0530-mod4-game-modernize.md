# 2026-12-25: #5854 phase 4, the modernize pass in mod4's src/Game folders

**Done.** modernize-use-nullptr, -use-override and -use-using over skeleton, Renderer, FrontEnd, Collision,
SaveLoad, Text, RwStuff, Pipes, Maths, Clothes, win, jpeg, Templates and Bugstar (their units and headers).

**Learned.** clang-tidy's header filter sees a header's path as the include wrote it, so `Renderer/../Audio/x.h`
matches a filter for Renderer: the fixes outside the folders were taken back before committing (the other areas'
owners do theirs). src/RenderWare's headers are left out: C units include them, and C has neither nullptr nor
using.
