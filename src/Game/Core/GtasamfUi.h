#pragma once

// not PC's: gtasamf's UI (thirdparty/gtasamf, spec 005): the notice in the
// game's menus and the framework's window, drawn through RenderWare Im2D. The
// game gives it its RenderWare at start (CGtasamfUi::GetRwTable, in
// gtasamf_embed_host.rw) and calls it after CPad::UpdatePads and after the menu
// is drawn; on retail PC the same calls are hooks (docs/embedding.md there)
#include "gtasamf/embed.h"

// #6145: was GtasamfRwTable and file-scope entries
class CGtasamfUi {
public:
  static const gtasamf_embed_rw *GetRwTable();

private:
  // the table's entries (GtasamfUi.cpp)
  struct Entries;
};
