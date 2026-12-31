#include "font.h"

#include <rwcore.h>
#include <stdio.h>
#include <string.h>

#include "../Control/script.h"
#include "../Core/FileLoader.h"
#include "../Core/FileMgr.h"
#include "../FrontEnd/Frontend.h"
#include "../FrontEnd/hud_colour.h"
#include "../Maths/Rect.h"
#include "../RwStuff/TxdStore.h"
#include "../Text/messages.h"
#include "../skeleton/skeleton.h"
#include "sprite2d.h"
// Android's include: with it, ParseToken comes out in the original's place
// (#3750)
#include "../Text/text.h"
// the original's file works out Camera.h's constants at startup (854d80, #383)
#include "../Core/Camera.h"
#include "../Core/Debug.h"

#include "../RwStuff/RenderState.h"
#include "../Text/Utf8.h"
#include "FontGlyphs.h"
#include "PadGlyphs.h"
#include "Sprite.h"

// The numbers left bare in this file (#4452) are Android's literals too (the
// font buffer's 52 is twice Android's 26), most explained where they're used:
// PrintChar's texture insets, the 3-character tokens, the text buffers, the
// font buffer's room kept free and its 4-byte alignment (& 3), the subscripts
// of fonts.dat's widths (num[0] to num[7], a line's FONT_PROP_WIDTHS_PER_LINE),
// FindSubFontCharacter's character map, foreign_table and
// RemapCharacterWithoutGraphic; 255 is a colour's or the alpha fade's full
// value

bool8 CFont::NewLine;
uint8 CFont::PS2Symbol;
CFontDetails CFont::Details;
CFontRenderState CFont::RenderState;
CSprite2d CFont::Sprite[NUM_FONT_TEXTURES];
CSprite2d CFont::PS2Sprite[FO_MAX_PS2_SYMBOLS];
// Android's (font.cpp), after the sprites; the original's .bss has it between
// fontBuffer and PS2Symbol (c718b0), as the precompiled header lays the plain
// ones out last defined first
CFontSize CFont::Size[NUM_FONT_TEXTURES];

// Android's (font.cpp), defined here: PC's entry 0x30 is 0 where Android's is
// 0x5f. The original's .data has it at 8d5bd8, this file's only .data
extern "C" UInt16 foreign_table[128] = {
    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,
    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,
    0,    0,    0,    0,    0,    0,    0,    0,    0,    0xb0, 0,    0,
    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,
    0,    0,    0,    0,    0xb1, 0,    0,    0,    0,    0,    0x5f, 0,
    0,    0,    0,    0xaf, 0x80, 0x81, 0x82, 0,    0x83, 0,    0x84, 0x85,
    0x86, 0x87, 0x88, 0x89, 0x8a, 0x8b, 0x8c, 0x8d, 0,    0xad, 0x8e, 0x8f,
    0x90, 0,    0x91, 0,    0,    0x92, 0x93, 0x94, 0x95, 0,    0,    0x96,
    0x97, 0x98, 0x99, 0,    0x9a, 0,    0x9b, 0x9c, 0x9d, 0x9e, 0x9f, 0xa0,
    0xa1, 0xa2, 0xa3, 0xa4, 0,    0xae, 0xa5, 0xa6, 0xa7, 0,    0xa8, 0,
    0,    0xa9, 0xaa, 0xab, 0xac, 0,    0,    0,
};

static char fontBuffer[FONT_BUFFER_SIZE];
static char *pFontBufferPosn;

void AsciiToGxtChar(const Char *aStr, char *pOutput) {
  while (*aStr)
    *pOutput++ = *aStr++;
  *pOutput = 0;
}

char *GxtCharStrcat(char *Base, char *Tail) {
  char *base = Base;
  char *tail = Tail;
  char *ptr = base;
  while (*ptr)
    ptr++;
  while (*tail)
    *ptr++ = *tail++;
  *ptr = 0;
  return Base;
}

char *GxtCharStrcpy(char *Dest, const char *Src) {
  char *dest = Dest;
  const char *src = Src;
  while (*src)
    *dest++ = *src++;
  *dest = 0;
  return Dest;
}

uint32 GxtCharStrlen(const char *str) {
  uint32 i = 0;
  while (*str) {
    i++;
    str++;
  }
  return i;
}

char *GxtCharOvrStr(char *Base, char *Tail, int place) {
  char *base = Base;
  char *tail = Tail;
  char *ptr = base;
  int count;
  for (count = 0; count < place; count++)
    ptr++;
  while (*tail)
    *ptr++ = *tail++;
  *ptr = 0;
  return Base;
}

char *GxtCharMakeUpperCase(char *Dest, const char *Src) {
  char *dest = Dest;
  const char *src = Src;
  while (*src) {
    if (*src >= 'a' && *src <= 'z')
      *dest = *src - ('a' - 'A');
    else
      *dest = *src;
    dest++;
    src++;
  }
  *dest = 0;
  return Dest;
}

void MakeUpperCase(char *pString) {
  while (*pString) {
    if (*pString >= 'a' && *pString <= 'z')
      *pString -= 'a' - 'A';
    pString++;
  }
}

void MakeLowerCase(char *pString) {
  while (*pString) {
    if (*pString >= 'A' && *pString <= 'Z')
      *pString += 'a' - 'A';
    pString++;
  }
}

// A glyph's width at a ScaleX of 1: fonts.dat's for a cell, the base font's
// advance (fitted to fonts.dat's widths) for a character no cell has (#5865)
float CFont::GlyphWidth(const CFontSize &size, int32 face, bool proportional,
                        uint32 Glyph) {
  if (!proportional)
    return size.NonProportionalWidth;
  if (Glyph & FONT_GLYPH_VECTOR)
    return CFontGlyphs::VectorAdvance(face, Glyph & ~FONT_GLYPH_VECTOR);
  if (Glyph == '?')
    Glyph = 0;
  // Style is one of the font's styles
  // NOLINTNEXTLINE(clang-analyzer-security.ArrayBound)
  return size.x[Glyph];
}

float CFont::GetRenderedCharacterWidth(uint32 Glyph) {
  return GlyphWidth(Size[RenderState.Style],
                    FaceOf(RenderState.Style, RenderState.ExtraFont),
                    RenderState.Proportional, Glyph);
}

// The script text line being set up, whose settings the scripts' string
// measures use. PC read it at the frame's counter, past the list once it was
// full (#6141); the frame's last line is read then. Not a function of PC's:
// real name unknown, named from its use in GetCharacterSizeFromScript
const intro_text_line &CFont::ScriptTextLineThisFrame() {
  if (const intro_text_line *pLine = CTheScripts::GetIntroTextLineThisFrame())
    return *pLine;
  return CTheScripts::IntroTextLines[NUM_INTRO_TEXT_LINES - 1];
}

// Glyph is the script text's next character's, for its style (CFont::NextGlyph)
float CFont::GetCharacterSizeFromScript(uint32 Glyph) {
  uint8 new_font;
  uint8 extrafont;
  float scale;
  int8 edge;
  bool8 proportional;

  const intro_text_line &line = ScriptTextLineThisFrame();
  proportional = line.ScriptTextProportional;
  scale = line.ScriptTextXScale;
  edge = line.ScriptTextEdge;
  switch (line.ScriptTextFontStyle) {
  case FO_FONT_STYLE_HEADING:
    new_font = FO_FONT_STYLE_STANDARD;
    extrafont = SUBFONT_STANDARD;
    break;
  case FO_FONT_STYLE_SPACEAGE:
    new_font = FO_FONT_STYLE_BANK;
    extrafont = SUBFONT_LETTERS_ONLY;
    break;
  default:
    new_font = line.ScriptTextFontStyle;
    extrafont = SUBFONT_NOT_USED;
    break;
  }

  return (GlyphWidth(Size[new_font], FaceOf(new_font, extrafont), proportional,
                     Glyph) +
          edge) *
         scale;
}

// Glyph is a cell (after the sub-font's map: CFont::NextGlyph) or a vector
// glyph; PC's took the character less ' ' and mapped it here
float CFont::GetCharacterSize(uint32 Glyph) {
  return (GlyphWidth(Size[Details.Style],
                     FaceOf(Details.Style, Details.ExtraFont),
                     Details.Proportional, Glyph) +
          Details.EdgeAmount) *
         Details.ScaleX;
}

void CFont::LoadFontValues() {
  char title[32]; // a section's name, "[REPLACEMENT_SPACE_CHAR]" the longest
  uint8 font_number_in_use = 0;
  int32 num[FONT_PROP_WIDTHS_PER_LINE];
  char *pLine;

  CFileMgr::SetDir("");
  s_native fid = CFileMgr::OpenFile("DATA\\FONTS.DAT", "rb");

  while ((pLine = CFileLoader::LoadLine(fid)) != nullptr) {
    if (*pLine == '#' || *pLine == 0)
      continue;

    sscanf(pLine, "%31s", title);

    if (!strcmp(title, "[TOTAL_FONTS]")) {
      pLine = CFileLoader::LoadLine(fid);
      sscanf(pLine, "%d", &num[0]);
    } else if (!strcmp(title, "[FONT_ID]")) {
      pLine = CFileLoader::LoadLine(fid);
      sscanf(pLine, "%d", &num[0]);
      font_number_in_use = num[0];
    } else if (!strcmp(title, "[REPLACEMENT_SPACE_CHAR]")) {
      pLine = CFileLoader::LoadLine(fid);
      sscanf(pLine, "%d", &num[0]);
      Size[font_number_in_use].x[FONT_REPLACEMENT_SPACE_CHAR] = num[0];
    } else if (!strcmp(title, "[PROP]")) {
      for (uint16 char_num = 0; char_num < FONT_NUM_PROP_CHARACTERS;
           char_num += FONT_PROP_WIDTHS_PER_LINE) {
        pLine = CFileLoader::LoadLine(fid);
        sscanf(pLine, "%d  %d  %d  %d  %d  %d  %d  %d", &num[0], &num[1],
               &num[2], &num[3], &num[4], &num[5], &num[6], &num[7]);
        for (uint8 c = 0; c < FONT_PROP_WIDTHS_PER_LINE; c++)
          Size[font_number_in_use].x[char_num + c] = num[c];
      }
    } else if (!strcmp(title, "[UNPROP]")) {
      pLine = CFileLoader::LoadLine(fid);
      sscanf(pLine, "%d", &num[0]);
      Size[font_number_in_use].NonProportionalWidth = num[0];
    }
  }

  CFileMgr::CloseFile(fid);
}

void CFont::Shutdown() {
  int32 fontTxdId;

  Sprite[0].Delete();
  Sprite[1].Delete();

  fontTxdId = CTxdStore::FindTxdSlot("fonts");

  CTxdStore::RemoveTxdSlot(fontTxdId);

  for (uint8 c = FO_PS2_DPAD_UP; c < FO_PS2_CROSS;
       c++) // the d-pad's four, the only ones Initialise loads
    PS2Sprite[c].Delete();

  fontTxdId = CTxdStore::FindTxdSlot("ps2btns");
  CTxdStore::RemoveTxdSlot(fontTxdId);

  CPadGlyphs::Shutdown();  // #5634
  CFontGlyphs::Shutdown(); // #5865
}

// a button symbol's width at the current scale, as PrintChar draws it and
// RenderFontBuffer steps past it. Its own parentheses are what RenderFontBuffer
// needs (#1766) real name unknown: named from its use in CFont::PrintChar and
// RenderFontBuffer (was UNK_MACRO_719840)
#define BUTTON_SPRITE_WIDTH() (RenderState.ScaleY * 17.0f)
// a button symbol's top and bottom below the text's y, at the current scale
// (PrintChar). Real names unknown: Android has the literals
#define BUTTON_SPRITE_TOP 2.0f     // real name unknown
#define BUTTON_SPRITE_BOTTOM 19.0f // real name unknown

void CFont::InitPerFrame() {
  SetDropShadowPosition(0);
  NewLine = false;
  PS2Symbol = FO_PS2_NONE;
  RenderState.Style = -1;
  pFontBufferPosn = fontBuffer;
  CSprite::InitSpriteBuffer();
}

// a glyph's atlas key: PC drew a sub-font's replacement space (cell 208) from
// the texture's cell 0 (#5865: HEADING's '!' is font1's cell 0)
uint32 CFont::TracedKey(uint32 Glyph, uint8 ExtraFont) {
  if (ExtraFont && Glyph == FONT_REPLACEMENT_SPACE_CHAR)
    return 0;
  return Glyph;
}

// PC's PrintChar's drawing of a cell from fonts.txd's texture, stretched: what
// draws the cells when the tracer can't read fonts.txd (a mod's texture in a
// format it hasn't), with the texture bound (#5865)
void CFont::PrintCharFromTexture(float x, float y, uint8 Character) {
  CFontRenderState &RenderState = CFont::RenderState;
  bool CharacterIsSpace;
  float Texx, Texy;
  float Width;

  CharacterIsSpace = false;
  if (Character == 0 || Character == '?') {
    CharacterIsSpace = true;
    Character = 0;
  }

  Width = CFont::GetRenderedCharacterWidth(Character) / FONT_GLYPH_SIZE;

  // PC's == true: only the standard sub-font's (HEADING's); the letters-only
  // one never maps a character to that cell
  if (RenderState.ExtraFont == SUBFONT_STANDARD &&
      Character == FONT_REPLACEMENT_SPACE_CHAR)
    Character = 0;

  Texy = Character >> 4;
  Texx = Character & 0xF;
  Texx = Texx / FONT_TEXTURE_COLUMNS;

  if (RenderState.Style == FO_FONT_STYLE_BANK ||
      RenderState.Style == FO_FONT_STYLE_STANDARD) {
    // The insets below (0.0021f, 0.001f, 0.015f...) keep the cell's edges,
    // and the neighbouring glyphs, out of the quad; a sloped glyph's cell is
    // shifted down a little (0.015f, 0.01f)
    Texy = Texy / FONT_TALL_TEXTURE_ROWS;
    if (!CharacterIsSpace && RenderState.Slope == 0.0f) {
      if (Character >= FONT_FIRST_SHORT_GLYPH) {
        CRect rect(x, y, x + RenderState.ScaleX * FONT_GLYPH_SIZE,
                   y + HALF_GLYPH_HEIGHT(RenderState.ScaleY, FONT_GLYPH_SIZE));
        CSprite2d::AddToBuffer(rect, RenderState.Colour, Texx, Texy + 0.0021f,
                               Texx + FONT_GLYPH_U - 0.001f, Texy + 0.0021f,
                               Texx, Texy + FONT_TALL_GLYPH_V - 0.016f,
                               Texx + FONT_GLYPH_U - 0.001f,
                               Texy + FONT_TALL_GLYPH_V - 0.015f);
      } else {
        CRect rect(
            x, y, x + RenderState.ScaleX * FONT_GLYPH_SIZE,
            y + HALF_GLYPH_HEIGHT(RenderState.ScaleY, FONT_TALL_GLYPH_HEIGHT));
        CSprite2d::AddToBuffer(rect, RenderState.Colour, Texx, Texy + 0.0021f,
                               Texx + FONT_GLYPH_U - 0.001f, Texy + 0.0021f,
                               Texx, Texy + FONT_TALL_GLYPH_V - 0.0021f,
                               Texx + FONT_GLYPH_U - 0.001f,
                               Texy + FONT_TALL_GLYPH_V - 0.0021f);
      }
    } else if (!CharacterIsSpace) {
      CRect rect(
          x, y + 0.015f, x + RenderState.ScaleX * FONT_GLYPH_SIZE,
          y + 0.015f +
              HALF_GLYPH_HEIGHT(RenderState.ScaleY, FONT_TALL_GLYPH_HEIGHT));
      CSprite2d::AddToBuffer(
          rect, RenderState.Colour, Texx, Texy + 0.00055f,
          Texx + FONT_GLYPH_U - 0.001f, Texy + 0.0021f + 0.01f, Texx,
          Texy + FONT_TALL_GLYPH_V - 0.009f, Texx + FONT_GLYPH_U - 0.001f,
          Texy + FONT_TALL_GLYPH_V - 0.0021f + 0.01f);
    }
  } else {
    Texy = Texy / FONT_TEXTURE_ROWS;
    if (!CharacterIsSpace) {
      CRect rect(x, y, x + Width * (RenderState.ScaleX * FONT_GLYPH_SIZE),
                 y + HALF_GLYPH_HEIGHT(RenderState.ScaleY, FONT_GLYPH_SIZE));
      CSprite2d::AddToBuffer(rect, RenderState.Colour, Texx, Texy,
                             Texx + Width / FONT_TEXTURE_COLUMNS, Texy, Texx,
                             Texy + FONT_GLYPH_V,
                             Texx + Width / FONT_TEXTURE_COLUMNS - 0.0001f,
                             Texy + FONT_GLYPH_V - 0.0001f);
    }
  }
}

// the atlas page the quads waiting in CSprite2d's buffer are drawn with, or
// FONT_BOUND_TEXTURE: the style's fonts.txd texture (#5865)
#define FONT_BOUND_NONE -1
#define FONT_BOUND_TEXTURE -2
int32 CFont::ms_nBoundPage = FONT_BOUND_NONE;

// the edge's outline the string being queued is (RenderString), in HUD units
float CFont::ms_fEdgeOutline;

// an outline's size on the screen, in pixels across and down
void CFont::OutlinePixels(const CFontRenderState &State, float &x, float &y) {
  x = State.Outline > 0.0f
          ? SCALE_HUD_X(State.Outline) * CSprite2d::ms_fScreenXScale
          : 0.0f;
  y = State.Outline > 0.0f
          ? SCALE_HUD_Y(State.Outline) * CSprite2d::ms_fScreenYScale
          : 0.0f;
}

void CFont::BindGlyphPage(int32 Page, bool8 Again) {
  if (Page == ms_nBoundPage && !Again)
    return;
  if (Page != ms_nBoundPage)
    CSprite2d::RenderVertexBuffer();
  ms_nBoundPage = Page;
  if (Page == FONT_BOUND_TEXTURE)
    Sprite[RenderState.Style].SetRenderState();
  else if (Page >= 0)
    RwRenderStateSet(rwRENDERSTATETEXTURERASTER, CFontGlyphs::PageRaster(Page));
}

// PC's has no Japanese, Korean or Russian branch, and only clips against the
// screen's edges. Not PC's (#5865): the glyph is drawn from the atlas at the
// size it's drawn (FontGlyphs.h), its quad where the glyph's ink is
void CFont::PrintChar(float x, float y, uint32 Glyph) {
  // (fix, #5982) the pen is clipped where it lands on the screen, through
  // CSprite2d's 2D transform (the 4:3 box, HUD Scale's and Subtitle Size's
  // anchors), as the quad is drawn. PC's tested x and y as they were, which
  // outside the transform is the same; inside it, a subtitle below 100%
  // Subtitle Size, centred in a box widened by 1 / Subtitle Size, has its end
  // past the stretched screen's width while it's drawn well inside the
  // screen, and its last characters (and their shadows first) were dropped
  const float screenX = CSprite2d::ScreenX(x);
  const float screenY = CSprite2d::ScreenY(y);
  if (screenY < 0.0f || RsGlobal.screenHeight < screenY || screenX < 0.0f ||
      RsGlobal.screenWidth < screenX)
    return;

  // a pad's button glyph (#5634): square, in the box PC gives its PS2 symbols
  if (PS2Symbol >= FO_PAD_GLYPH_FIRST) {
    CRect rect(x, y + RenderState.ScaleY * BUTTON_SPRITE_TOP,
               x + CPadGlyphs::Width(RenderState.ScaleY),
               y + RenderState.ScaleY * BUTTON_SPRITE_BOTTOM);
    CPadGlyphs::Draw(PS2Symbol - FO_PAD_GLYPH_FIRST, rect,
                     RenderState.Colour.alpha);
    return;
  }

  if (PS2Symbol) {
    CRect rect(x, y + RenderState.ScaleY * BUTTON_SPRITE_TOP,
               x + BUTTON_SPRITE_WIDTH(),
               y + RenderState.ScaleY * BUTTON_SPRITE_BOTTOM);
    PS2Sprite[PS2Symbol].Draw(rect,
                              CRGBA(255, 255, 255, RenderState.Colour.alpha));
    return;
  }

  // PC's spaces: the space and '?' (PC's '_') draw nothing
  if (!(Glyph & FONT_GLYPH_VECTOR) && (Glyph == 0 || Glyph == '?'))
    return;

  int32 face = FaceOf(RenderState.Style, RenderState.ExtraFont);
  if (!(Glyph & FONT_GLYPH_VECTOR) &&
      !CFontGlyphs::CanTrace(CFontGlyphs::TextureOf(face))) {
    BindGlyphPage(FONT_BOUND_TEXTURE, false);
    PrintCharFromTexture(x, y, (uint8)Glyph);
    return;
  }

  // a sub-font's replacement space (HEADING's '!') is drawn from cell 0, as PC
  // drew it: font1's cell 0 holds an exclamation mark, at the replacement
  // space's width
  Glyph = TracedKey(Glyph, RenderState.ExtraFont);

  // the glyph's pixels a texel: the quad's size on the screen (the 2D's x and
  // y scales, CSprite2d's, included)
  float pixelsX = RenderState.ScaleX * CSprite2d::ms_fScreenXScale;
  float pixelsY = RenderState.ScaleY * 0.5f * CSprite2d::ms_fScreenYScale;
  float outlineX, outlineY;
  OutlinePixels(RenderState, outlineX, outlineY);
  const CFontGlyph *pGlyph =
      CFontGlyphs::Get(face, Glyph, pixelsX, pixelsY, outlineX, outlineY);
  if (!pGlyph || pGlyph->Empty)
    return;
  BindGlyphPage(pGlyph->Page, false);

  // a texel down is half ScaleY, as PC's cells are drawn (HALF_GLYPH_HEIGHT);
  // PC drew a sloped glyph's cell a little lower
  float texelY = RenderState.ScaleY * 0.5f;
  if (RenderState.Slope != 0.0f)
    y += 0.015f;
  CRect rect(x + pGlyph->Left * RenderState.ScaleX, y + pGlyph->Top * texelY,
             x + pGlyph->Right * RenderState.ScaleX,
             y + pGlyph->Bottom * texelY);
  CSprite2d::AddToBuffer(rect, RenderState.Colour, pGlyph->U0, pGlyph->V0,
                         pGlyph->U1, pGlyph->V0, pGlyph->U0, pGlyph->V1,
                         pGlyph->U1, pGlyph->V1);
}

// Not PC's (#5865): the glyphs of the buffer's text rasterised before any of it
// is drawn, so that the atlas pages are sent once. False when the atlas filled
bool CFont::PrepareGlyphs(const char *pBuffer, const char *pEnd) {
  const char *p = pBuffer;
  while (p < pEnd) {
    const CFontRenderState *pState =
        reinterpret_cast<const CFontRenderState *>(p);
    p += sizeof(CFontRenderState);
    int32 face = CFont::FaceOf(pState->Style, pState->ExtraFont);
    bool canTrace = CFontGlyphs::CanTrace(CFontGlyphs::TextureOf(face));
    float pixelsX = pState->ScaleX * CSprite2d::ms_fScreenXScale;
    float pixelsY = pState->ScaleY * 0.5f * CSprite2d::ms_fScreenYScale;
    float outlineX, outlineY;
    OutlinePixels(*pState, outlineX, outlineY);
    while (p < pEnd && *p != '\0') {
      if (*p == '~') {
        // a token, ~x~ (a pad glyph's middle byte is no character)
        p++;
        while (p < pEnd && *p != '~' && *p != '\0')
          p++;
        if (p < pEnd && *p == '~')
          p++;
        continue;
      }
      uint32 glyph = CFont::NextGlyph(p, face);
      bool vector = (glyph & FONT_GLYPH_VECTOR) != 0;
      if ((vector || (canTrace && glyph != 0 && glyph != '?')) &&
          !CFontGlyphs::Get(face, TracedKey(glyph, pState->ExtraFont), pixelsX,
                            pixelsY, outlineX, outlineY) &&
          CFontGlyphs::IsFull())
        return false;
    }
    // the string's terminator, and the padding to the next state
    p++;
    while ((u_native)p & 3)
      p++;
  }
  return true;
}

// The only user of CFontRenderState's generated operator=, which wouldn't be
// emitted without it. The parentheses round the PS2 symbol's width load
// EdgeAmount before ScaleY, as the original does.
void CFont::RenderFontBuffer() {
  uint32 ThisChar;
  CRGBA rgba;
  CRGBA temp_rgba;

  if (pFontBufferPosn == fontBuffer)
    return;

  // the glyphs first, then the pages they were written to (#5865); a full
  // atlas is emptied for this buffer
  if (!PrepareGlyphs(fontBuffer, pFontBufferPosn)) {
    CFontGlyphs::Clear();
    PrepareGlyphs(fontBuffer, pFontBufferPosn);
  }
  CFontGlyphs::Upload();
  ms_nBoundPage = FONT_BOUND_NONE;

  RwRenderStateSetValue(rwRENDERSTATEVERTEXALPHAENABLE, TRUE);

  char *pBufferPosn = fontBuffer;
  RenderState = *reinterpret_cast<CFontRenderState *>(pBufferPosn);

  float x = RenderState.x;
  float y = RenderState.y;

  rgba = RenderState.Colour;

  pBufferPosn += sizeof(CFontRenderState);

  while (pBufferPosn < pFontBufferPosn) {
    if (*pBufferPosn == '\0') {
      pBufferPosn++;
      while ((u_native)pBufferPosn & 3)
        pBufferPosn++;

      if (pBufferPosn >= pFontBufferPosn)
        break;

      RenderState = *reinterpret_cast<CFontRenderState *>(pBufferPosn);

      x = RenderState.x;
      y = RenderState.y;

      temp_rgba = RenderState.Colour;
      rgba = temp_rgba;

      pBufferPosn += sizeof(CFontRenderState);
    }

    PS2Symbol = FO_PS2_NONE;

    while (*pBufferPosn == '~' && !PS2Symbol) {
      pBufferPosn = ParseToken(pBufferPosn, rgba, RenderState.Shadow, nullptr);

      if (!RenderState.Shadow)
        RenderState.Colour = rgba;
    }

    // A string that ends on a token (ZERO2's fuel counter "FUEL ~1~", a closing
    // "~w~") has nothing left to draw. PC went on to its terminator as
    // character 0 - ' ' = 224. A sub-font leaves that as 224, past fonts.dat's
    // 209 widths (Size[].x[224], out of bounds), and PrintChar drew its cell
    // after the string: row 14 of the texture's 12.8, so the HUD's clamped last
    // texel row, empty in font2 (the counters' style) but a white bar in font1
    // (the heading style). Android stops here too. A button token (PS2Symbol)
    // at the end is still drawn below
    if (*pBufferPosn == '\0' && !PS2Symbol)
      continue;

    // the character, UTF-8 (#5865), as the face's glyph: a cell (PC's mapping)
    // or a base font's. A button token at the end has none
    const char *pNextChar = pBufferPosn;
    ThisChar = 0;
    if (*pBufferPosn != '\0')
      ThisChar = NextGlyph(pNextChar,
                           FaceOf(RenderState.Style, RenderState.ExtraFont));

    if (RenderState.Slope != 0.0f)
      y = RenderState.Slope * (RenderState.SlopeRefX - x) +
          RenderState.SlopeRefY;

    if (!PS2Symbol || !RenderState.Shadow)
      PrintChar(x, y, ThisChar);

    if (PS2Symbol >= FO_PAD_GLYPH_FIRST)
      x += RenderState.EdgeAmount + CPadGlyphs::Width(RenderState.ScaleY);
    else if (PS2Symbol) {
      x += RenderState.EdgeAmount + BUTTON_SPRITE_WIDTH();
    } else
      x += (GetRenderedCharacterWidth(ThisChar) + RenderState.EdgeAmount) *
           RenderState.ScaleX;

    if (ThisChar == 0)
      x += RenderState.PixelsToAdd;

    if (*pBufferPosn != '\0' && !PS2Symbol)
      pBufferPosn += pNextChar - pBufferPosn;

    // the button's sprite was drawn with its own texture: the waiting glyphs'
    // page back
    if (PS2Symbol) {
      PS2Symbol = FO_PS2_NONE;
      BindGlyphPage(ms_nBoundPage, true);
    }
  }

  CSprite::FlushSpriteBuffer();

  CSprite2d::RenderVertexBuffer();
  ms_nBoundPage = FONT_BOUND_NONE;

  pFontBufferPosn = fontBuffer;
}

// Every screen-scaled offset is SCALE_HUD_X / SCALE_HUD_Y, bracketed whole as
// the macro expands: without the outer brackets the fifth edge call loads
// RsGlobal.screenWidth after reloading y
void CFont::RenderString(float x, float y, char *pCharacterStart,
                         char *pCharacterEnd, float PixelsToAdd) {
  CRGBA ColourInUse = Details.Color;

  if (RenderState.Style != Details.Style) {
    RenderFontBuffer();
    RenderState.Style = Details.Style;
  }

  if (Details.DropAmount != 0.0f) {
    Details.Shadow = true;

    CRGBA colour = Details.Color;
    Int16 dropAmount = Details.DropAmount;

    Details.Color = Details.DropColor;
    Details.DropAmount = 0;

    if (Details.Slope != 0.0f) {
      Details.SlopeRefX += SCALE_HUD_X(dropAmount);
      Details.SlopeRefY += SCALE_HUD_Y(dropAmount);
    }

    RenderString(x + SCALE_HUD_X(dropAmount), y + SCALE_HUD_Y(dropAmount),
                 pCharacterStart, pCharacterEnd, PixelsToAdd);

    Details.Color = colour;
    Details.DropAmount = dropAmount;
    Details.Shadow = false;
  } else if (Details.EdgeAmount != 0.0f) {
    Details.Shadow = true;

    CRGBA colour = Details.Color;
    Int16 edgeAmount = Details.EdgeAmount;

    Details.Color = Details.DropColor;
    Details.EdgeAmount = 0;

    if (Details.Slope != 0.0f) {
      Details.SlopeRefX += SCALE_HUD_X(edgeAmount);
      Details.SlopeRefY += SCALE_HUD_Y(edgeAmount);
    }

    // Not PC's (#5865): one outline of the edge's width, the glyphs dilated
    // (CFontGlyphs::Get), uniform at any resolution; PC drew the string 8 more
    // times at the edge's offsets, below, which is kept for a fonts.txd the
    // tracer can't read
    if (CFontGlyphs::CanTrace(
            CFontGlyphs::TextureOf(FaceOf(Details.Style, Details.ExtraFont)))) {
      ms_fEdgeOutline = edgeAmount;
      RenderString(x, y, pCharacterStart, pCharacterEnd, PixelsToAdd);
      ms_fEdgeOutline = 0.0f;
    } else {
      RenderString(x + SCALE_HUD_X(edgeAmount), y - SCALE_HUD_Y(edgeAmount),
                   pCharacterStart, pCharacterEnd, PixelsToAdd);
      RenderString(x - SCALE_HUD_X(edgeAmount), y - SCALE_HUD_Y(edgeAmount),
                   pCharacterStart, pCharacterEnd, PixelsToAdd);
      RenderString(x + SCALE_HUD_X(edgeAmount), y + SCALE_HUD_Y(edgeAmount),
                   pCharacterStart, pCharacterEnd, PixelsToAdd);
      RenderString(x - SCALE_HUD_X(edgeAmount), y + SCALE_HUD_Y(edgeAmount),
                   pCharacterStart, pCharacterEnd, PixelsToAdd);

      RenderString(x + SCALE_HUD_X(edgeAmount), y, pCharacterStart,
                   pCharacterEnd, PixelsToAdd);
      RenderString(x - SCALE_HUD_X(edgeAmount), y, pCharacterStart,
                   pCharacterEnd, PixelsToAdd);
      RenderString(x, y + SCALE_HUD_Y(edgeAmount), pCharacterStart,
                   pCharacterEnd, PixelsToAdd);
      RenderString(x, y - SCALE_HUD_Y(edgeAmount), pCharacterStart,
                   pCharacterEnd, PixelsToAdd);
    }

    Details.Color = colour;
    Details.EdgeAmount = edgeAmount;
    Details.Shadow = false;
  }

  // Android's 26 counts its 16-bit characters: PC's text is 8-bit, and the
  // original keeps 52 bytes free
  if (pFontBufferPosn >=
      &fontBuffer[FONT_BUFFER_SIZE] - (pCharacterEnd - pCharacterStart + 52))
    RenderFontBuffer();

  CFontRenderState *pFontRenderState =
      reinterpret_cast<CFontRenderState *>(pFontBufferPosn);
  pFontRenderState->x = x;
  pFontRenderState->y = y;
  pFontRenderState->ScaleX = Details.ScaleX;
  pFontRenderState->ScaleY = Details.ScaleY;
  pFontRenderState->Colour = Details.Color;
  pFontRenderState->PixelsToAdd = PixelsToAdd;
  pFontRenderState->Slope = Details.Slope;
  pFontRenderState->SlopeRefX = Details.SlopeRefX;
  pFontRenderState->SlopeRefY = Details.SlopeRefY;
  pFontRenderState->ExtraFont = Details.ExtraFont;
  pFontRenderState->Proportional = Details.Proportional;
  pFontRenderState->Style = Details.Style;
  pFontRenderState->Shadow = Details.Shadow;
  pFontRenderState->EdgeAmount = Details.EdgeSpace;
  pFontRenderState->Outline = ms_fEdgeOutline;

  pFontBufferPosn = reinterpret_cast<char *>(
      reinterpret_cast<CFontRenderState *>(pFontBufferPosn) + 1);

  while (pCharacterStart < pCharacterEnd) {
    if (*pCharacterStart == '~') {
      CRGBA colour = Details.Color;
      const char *pTokenEnd =
          ParseToken(pCharacterStart, colour, RenderState.Shadow, nullptr);

      if (!Details.Shadow && !PS2Symbol) {
        Details.Color.red = colour.red;
        Details.Color.green = colour.green;
        Details.Color.blue = colour.blue;
        ColourInUse = Details.Color;
      }

      PS2Symbol = FO_PS2_NONE;

      while (pCharacterStart != pTokenEnd)
        *pFontBufferPosn++ = *pCharacterStart++;
    } else
      *pFontBufferPosn++ = *pCharacterStart++;
  }

  *pFontBufferPosn++ = 0;

  while ((u_native)pFontBufferPosn & 3)
    pFontBufferPosn++;

  if (!Details.Shadow)
    Details.Color = ColourInUse;
}

void CFont::PrintStringFromBottom(float x, float Bottomy, char *pCharacters) {
  Int16 NumberLines;

  NumberLines = GetNumberLines(x, Bottomy, pCharacters);

  // the line's height written out, where Android's calls GetHeight: the
  // original has no copy of font.h's inline (#3901)
  Bottomy -= NumberLines * (HALF_GLYPH_HEIGHT(Details.ScaleY, FONT_GLYPH_SIZE) +
                            Details.ScaleY * FONT_LINE_SPACING);

  if (Details.Slope != 0.0f)
    Bottomy -= Details.Slope * (Details.SlopeRefX - x) + Details.SlopeRefY;

  PrintString(x, Bottomy, pCharacters);
}

void CFont::PrintString(float x, float y, char *pCharacters) {
  if (*pCharacters != '*' && *pCharacters != '\0') {
    if (Details.Background) {
      RenderState.Colour.red = Details.Color.red;
      RenderState.Colour.green = Details.Color.green;
      RenderState.Colour.blue = Details.Color.blue;

      CRect TextBox;
      GetTextRect(&TextBox, x, y, pCharacters);

      if (Details.BackgroundOutline) {
        TextBox.top -= 1.0f;
        TextBox.bottom += 1.0f;
        TextBox.left -= 1.0f;
        TextBox.right += 1.0f;

        FrontEndMenuManager.DrawWindow(TextBox, nullptr, 0, Details.BGColor,
                                       false, true);
      } else
        CSprite2d::DrawRect(TextBox, Details.BGColor);

      Details.Background = false;
    }

    ProcessStringToDisplay(x, y, pCharacters);
  }
}

Int16 CFont::GetNumberLines(float x, float y, char *pCharacters) {
  return ProcessCurrentString(false, x, y, pCharacters);
}

void CFont::ProcessStringToDisplay(float x, float y, char *pCharacters) {
  ProcessCurrentString(true, x, y, pCharacters);
}

// PC's: no Japanese text and no punctuation test before a line break, and a
// colour token carried over to the next line is always copied into NewTempChars
// ahead of the rest of the string. The space after a word is PC's own: the
// original pushes 0 for GetCharacterSize and steps past the space with no test
// (GetNextSpace only stops at ' ', '\0' or '~', and the other two are tested
// first).
Int16 CFont::ProcessCurrentString(bool8 PrintTheString, float x, float y,
                                  char *NewStringChars) {
  char *pNewStringChars = NewStringChars;
  char NewTempChars[256]; // a line's rest after a colour token is put back at
                          // its start
  bool8 FirstWord;
  Int16 NumberSpaces = 0;
  float LastWordEndx;
  char *LineCharStart;
  float TempLengthTest;
  float TempCoorx;
  Int16 NumberLines = 0;
  char PreviousColourTokenUsed;

  CRGBA original_colour = Details.Color;

  FirstWord = true;
  // RV (#3296): libGTASA's location list starts PreviousColourTokenUsed at a
  // constant 0 from +0x3c, which Android's initialiser reproduces under r15c,
  // and so does an assignment after the colour copy. Its address goes to
  // ParseToken, so cl 13 keeps the store where it's written: as an initialiser
  // it's 716 bytes off from +0x11
  PreviousColourTokenUsed = 0;
  LastWordEndx = 0.0f;

  float fCurrentX = 0.0f;
  LineCharStart = pNewStringChars;
  if (!Details.Centre && !Details.RightJustify)
    fCurrentX = x;
  else
    fCurrentX = 0.0f;

  float fCurrentY = y;

  while (*pNewStringChars != '\0') {
    PS2Symbol = FO_PS2_NONE;

    float WordWidth = GetStringWidth(pNewStringChars, false, false);

    if (*pNewStringChars == '~') {
      CRGBA colour;
      pNewStringChars =
          ParseToken(pNewStringChars, colour, true, &PreviousColourTokenUsed);
    }

    if (!Details.Centre) {
      if (Details.RightJustify)
        TempLengthTest = x - Details.RightJustifyWrap;
      else
        TempLengthTest = Details.WrapEnd;
    } else
      TempLengthTest = Details.Centrex;

    if ((fCurrentX + WordWidth > TempLengthTest && !FirstWord) || NewLine) {
      float PixelsToAdd = 0.0f;
      char *LastCharOfLine;

      // a token is 3 characters, `~x~`: the button's, or the `~n~` that ended
      // the line
      if (PS2Symbol)
        pNewStringChars -= 3;

      if (NewLine)
        LastCharOfLine = pNewStringChars - 3;
      else
        LastCharOfLine = pNewStringChars;

      if (Details.Justify && !Details.Centre)
        PixelsToAdd = (Details.WrapEnd - LastWordEndx) / NumberSpaces;

      if (!Details.Centre) {
        if (!Details.RightJustify)
          TempCoorx = x;
        else {
          fCurrentX -= GetCharacterSize(0);
          TempCoorx = x - fCurrentX;
        }
      } else
        TempCoorx = x - fCurrentX * 0.5f;

      NumberLines++;
      if (PrintTheString)
        RenderString(TempCoorx, fCurrentY, LineCharStart, LastCharOfLine,
                     PixelsToAdd);

      if (PreviousColourTokenUsed) {
        sprintf(gString, "~%c~", PreviousColourTokenUsed);

        AsciiToGxtChar(gString, NewTempChars);

        if (NewLine)
          LastCharOfLine += 3;

        GxtCharStrcat(NewTempChars, LastCharOfLine);
        pNewStringChars = NewTempChars;

        PreviousColourTokenUsed = 0;
      }

      NewLine = false;

      // the line's height written out, where Android's calls GetHeight: the
      // original has no copy of font.h's inline (#3901)
      fCurrentY += HALF_GLYPH_HEIGHT(Details.ScaleY, FONT_GLYPH_SIZE) +
                   Details.ScaleY * FONT_LINE_SPACING;

      if (Details.Centre || Details.RightJustify)
        fCurrentX = 0.0f;
      else
        fCurrentX = x;

      LineCharStart = pNewStringChars;
      NumberSpaces = 0;
      LastWordEndx = 0.0f;
      FirstWord = true;
    } else {
      fCurrentX += WordWidth;
      pNewStringChars = GetNextSpace(pNewStringChars);

      if (*pNewStringChars == '\0') {
        if (!Details.Centre) {
          if (!Details.RightJustify)
            TempCoorx = x;
          else
            TempCoorx = x - fCurrentX;
        } else
          TempCoorx = x - fCurrentX * 0.5f;

        NumberLines++;
        if (PrintTheString)
          RenderString(TempCoorx, fCurrentY, LineCharStart, pNewStringChars,
                       0.0f);
      } else {
        if (!FirstWord)
          NumberSpaces++;

        if (*pNewStringChars == '~') {
        } else {
          fCurrentX += GetCharacterSize(0);
          pNewStringChars++;
        }

        LastWordEndx = fCurrentX;
        FirstWord = false;
      }
    }

    if (PS2Symbol)
      PS2Symbol = FO_PS2_NONE;
  }

  if (PrintTheString)
    SetColor(original_colour);

  return NumberLines;
}

void CFont::GetTextRect(CRect *pRect, float x, float y, char *pCharacters) {
  UInt8 NumberLines = GetNumberLines(x, y, pCharacters);

  // Fix from SilentPatch (MIT, by Silent; found there by Wesser): a text box's
  // padding scales to the resolution. PC's is 4 pixels at every resolution
  // (FONT_TEXT_RECT_MARGIN), where the text and its box are laid out on the 640
  // x 448 screen and scaled, so at a higher resolution a text's background box
  // hugged its text
  const float MarginX = SCALE_HUD_X(FONT_TEXT_RECT_MARGIN);
  const float MarginY = SCALE_HUD_Y(FONT_TEXT_RECT_MARGIN);

  if (Details.Centre) {
    pRect->left = x - (Details.Centrex * 0.5f + MarginX);
    pRect->right = x + (Details.Centrex * 0.5f + MarginX);
  } else if (Details.RightJustify) {
    pRect->left = Details.RightJustifyWrap - MarginX;
    pRect->right = x + MarginX;
  } else {
    pRect->left = x - MarginX;
    pRect->right = Details.WrapEnd + MarginX;
  }

  pRect->top = y - MarginY;
  pRect->bottom = y +
                  (HALF_GLYPH_HEIGHT(Details.ScaleY, FONT_GLYPH_SIZE) +
                   Details.ScaleY * FONT_LINE_SPACING) *
                      NumberLines +
                  MarginY;
}

float CFont::GetStringWidth(char *pInCharacters, bool8 bIncludeSpaces,
                            bool8 bUsingWithScriptValues) {
  char *pCharacters = pInCharacters;

  float Width = 0.0f;
  bool8 FoundTilda = false;
  bool8 FoundWord = false;
  char TempString[FONT_MAX_WIDTH_STRING];
  Int32 NewCharLoop;

  Int32 TotalLength = CMessages::GetGxtStringLength(pCharacters);

  for (NewCharLoop = 0; NewCharLoop < (TotalLength > FONT_MAX_WIDTH_STRING - 1
                                           ? FONT_MAX_WIDTH_STRING - 1
                                           : TotalLength);
       NewCharLoop++)
    TempString[NewCharLoop] = pCharacters[NewCharLoop];
  TempString[NewCharLoop] = 0;

  CMessages::InsertPlayerControlKeysInString(TempString);

  pCharacters = TempString;

  while ((*pCharacters != ' ' || bIncludeSpaces) && *pCharacters != '\0') {
    if (*pCharacters == '~') {
      if (!bIncludeSpaces && (FoundTilda || FoundWord))
        return Width;

      pCharacters++;

      // A pad's button glyph (#5634) is as wide as it's drawn
      // (CFont::RenderFontBuffer), so that the lines it's on wrap and box
      // right. PC's tokens, its PS2 symbols' too, are measured as nothing
      if (CPadGlyphs::GlyphOfToken(*pCharacters) >= 0 &&
          pCharacters[1] == '~') {
        if (!bUsingWithScriptValues)
          Width += Details.EdgeSpace + CPadGlyphs::Width(Details.ScaleY);
        else {
          const intro_text_line &text = ScriptTextLineThisFrame();
          Width +=
              text.ScriptTextEdge + CPadGlyphs::Width(text.ScriptTextYScale);
        }
      }

      while (*pCharacters != '~')
        pCharacters++;
      pCharacters++;

      if (FoundWord || *pCharacters == '~')
        FoundTilda = true;
    } else {
      if (!bIncludeSpaces && *pCharacters == ' ' && FoundTilda)
        return Width;

      // the character, UTF-8 (#5865), as the style's glyph
      const char *pNext = pCharacters;
      if (!bUsingWithScriptValues)
        Width += GetCharacterSize(
            NextGlyph(pNext, FaceOf(Details.Style, Details.ExtraFont)));
      else
        Width += GetCharacterSizeFromScript(NextGlyph(
            pNext, ScriptFace(ScriptTextLineThisFrame().ScriptTextFontStyle)));

      pCharacters += pNext - pCharacters;
      FoundWord = true;
    }
  }

  return Width;
}

char *CFont::GetNextSpace(char *pCharacters) {
  while (*pCharacters != ' ' && *pCharacters != '\0' && *pCharacters != '~')
    pCharacters++;

  return pCharacters;
}

char *CFont::ParseToken(char *pCharacters, CRGBA &color, bool8 shadow,
                        char *latest_token) {
  pCharacters++;

  switch (*pCharacters) {
  case 'R':
  case 'r':
    if (!shadow)
      color = HudColour.GetRGB(HUD_COLOUR_RED, color.alpha);
    if (latest_token)
      *latest_token = *pCharacters;
    break;
  case 'G':
  case 'g':
    if (!shadow)
      color = HudColour.GetRGB(HUD_COLOUR_GREEN, color.alpha);
    if (latest_token)
      *latest_token = *pCharacters;
    break;
  case 'B':
  case 'b':
    if (!shadow)
      color = HudColour.GetRGB(HUD_COLOUR_DARKBLUE, color.alpha);
    if (latest_token)
      *latest_token = *pCharacters;
    break;
  case 'W':
  case 'w':
    if (!shadow)
      color = HudColour.GetRGB(HUD_COLOUR_WHITE, color.alpha);
    if (latest_token)
      *latest_token = *pCharacters;
    break;
  case 'H':
  case 'h':
    if (!shadow) {
      uint32 r, g, b;
      r = CMaths::Min(color.red * FONT_HIGHLIGHT_SCALE, 255.0f);
      g = CMaths::Min(color.green * FONT_HIGHLIGHT_SCALE, 255.0f);
      b = CMaths::Min(color.blue * FONT_HIGHLIGHT_SCALE, 255.0f);
      color = CRGBA(r, g, b, color.alpha);
    }
    if (latest_token)
      *latest_token = *pCharacters;
    break;
  case 'Y':
  case 'y':
    if (!shadow)
      color = HudColour.GetRGB(HUD_COLOUR_LIGHTYELLOW, color.alpha);
    if (latest_token)
      *latest_token = *pCharacters;
    break;
  case 'P':
  case 'p':
    if (!shadow)
      color = HudColour.GetRGB(HUD_COLOUR_PURPLE, color.alpha);
    if (latest_token)
      *latest_token = *pCharacters;
    break;
  case 'l':
    if (!shadow)
      color = HudColour.GetRGB(HUD_COLOUR_BLACK, color.alpha);
    if (latest_token)
      *latest_token = *pCharacters;
    break;
  case 'S':
  case 's':
    if (!shadow)
      color = HudColour.GetRGB(HUD_COLOUR_WHITE, color.alpha);
    if (latest_token)
      *latest_token = *pCharacters;
    break;
  case 'Q':
  case 'q':
    PS2Symbol = FO_PS2_SQUARE;
    break;
  case 'T':
  case 't':
    PS2Symbol = FO_PS2_TRIANGLE;
    break;
  case 'O':
  case 'o':
    PS2Symbol = FO_PS2_CIRCLE;
    break;
  case 'X':
  case 'x':
    PS2Symbol = FO_PS2_CROSS;
    break;
  case '<':
    PS2Symbol = FO_PS2_DPAD_LEFT;
    break;
  case '>':
    PS2Symbol = FO_PS2_DPAD_RIGHT;
    break;
  case 'U':
  case 'u':
    PS2Symbol = FO_PS2_DPAD_UP;
    break;
  case 'D':
  case 'd':
    PS2Symbol = FO_PS2_DPAD_DOWN;
    break;
  case 'K':
  case 'k':
    PS2Symbol = FO_PS2_L1;
    break;
  case 'M':
  case 'm':
    PS2Symbol = FO_PS2_L2;
    break;
  case 'A':
  case 'a':
    PS2Symbol = FO_PS2_L3;
    break;
  case 'J':
  case 'j':
    PS2Symbol = FO_PS2_R1;
    break;
  case 'V':
  case 'v':
    PS2Symbol = FO_PS2_R2;
    break;
  case 'C':
  case 'c':
    PS2Symbol = FO_PS2_R3;
    break;
  case 'N':
  case 'n':
    NewLine = true;
    break;
  default:
    // a pad's button glyph (#5634)
    if (CPadGlyphs::GlyphOfToken(*pCharacters) >= 0)
      PS2Symbol = FO_PAD_GLYPH_FIRST + CPadGlyphs::GlyphOfToken(*pCharacters);
    break;
  }

  while (*pCharacters != '~')
    pCharacters++;

  if (*pCharacters == '\0')
    return pCharacters + 2;
  return pCharacters + 1;
}

void CFont::FilterOutTokensFromString(char *String) {
  char buf[256]; // the string's copy, with its tokens
  GxtCharStrcpy(buf, String);

  char *pCharacters = buf;

  int32 i = 0;

  while (*pCharacters != '\0') {
    if (*pCharacters == '~') {
      pCharacters++;
      // a ~ starts a tag that ends with a ~
      // NOLINTNEXTLINE(clang-analyzer-core.UndefinedBinaryOperatorResult)
      while (*pCharacters != '~')
        pCharacters++;
    } else
      String[i++] = *pCharacters;

    pCharacters++;
  }

  String[i] = 0;
}

// The text's character codes to the sub-font's glyphs: the single codes and the
// ranges' offsets are where the sub-font texture has the same characters
uint8 CFont::FindSubFontCharacter(uint8 Character, uint8 subfont_type) {
  if (subfont_type == SUBFONT_STANDARD) {
    if (Character == 26)
      return 154;

    if (Character >= 8 && Character <= 9) {
      Character += 86;
      return Character;
    }

    if (Character == 4)
      return 93;
    if (Character == 7)
      return 206;
    if (Character == 14)
      return 207;
    if (Character == 1)
      return 208;
  }

  if (Character == 143)
    return 205;
  if (Character == 31)
    return 91;
  if (Character == 6)
    return 10;
  if (Character == 62)
    return 32;

  if (Character >= 16 && Character <= 25) {
    Character += 128;
    return Character;
  }
  if (Character >= 33 && Character <= 58) {
    Character += 122;
    return Character;
  }
  if (Character >= 65 && Character <= 90) {
    Character += 90;
    return Character;
  }
  if (Character >= 96 && Character <= 118) {
    Character += 85;
    return Character;
  }
  if (Character >= 119 && Character <= 140) {
    Character += 62;
    return Character;
  }
  if (Character >= 141 && Character <= 142)
    return 204;

  return Character;
}

uint8 CFont::character_code(UInt8 a) {
  if (a >= 128) // foreign_table maps codes 128 to 255
    return foreign_table[a - 128];
  return a;
}

void CFont::SetScale(float fWidth, float fHeight) {
  Details.ScaleX = fWidth;
  Details.ScaleY = fHeight;
}

// One case per language, French to Spanish, each with its own body: the jump
// table has four entries that go to one block, which cases sharing a body don't
// give (they compile to a range check)
void CFont::SetScaleLang(float fWidth, float fHeight) {
  switch ((Int32)FrontEndMenuManager.m_PrefsLanguage) {
  case LANGUAGE_FRENCH:
    fWidth *= FONT_EUROPEAN_SCALE_X;
    break;
  case LANGUAGE_GERMAN:
    fWidth *= FONT_EUROPEAN_SCALE_X;
    break;
  case LANGUAGE_ITALIAN:
    fWidth *= FONT_EUROPEAN_SCALE_X;
    break;
  case LANGUAGE_SPANISH:
    fWidth *= FONT_EUROPEAN_SCALE_X;
    break;
  }

  Details.ScaleX = fWidth;
  Details.ScaleY = fHeight;
}

void CFont::SetSlantRefPoint(float x, float y) {
  Details.SlopeRefX = x;
  Details.SlopeRefY = y;
}

void CFont::SetSlant(float angle) { Details.Slope = angle; }

void CFont::SetColor(const CRGBA &Color) {
  Details.Color = Color;

  if (Details.AlphaFade < 255.0f) {
    float Temp = Details.Color.alpha;
    Temp = Details.AlphaFade * Temp;
    Temp /= 255.0f;
    Details.Color.alpha = Temp;
  }
}

void CFont::SetFontStyle(uint8 NewStyle) {
  switch (NewStyle) {
  case FO_FONT_STYLE_SPACEAGE:
    Details.Style = FO_FONT_STYLE_BANK;
    Details.ExtraFont = SUBFONT_LETTERS_ONLY;
    break;
  case FO_FONT_STYLE_HEADING:
    Details.Style = FO_FONT_STYLE_STANDARD;
    Details.ExtraFont = SUBFONT_STANDARD;
    break;
  default:
    Details.Style = NewStyle;
    Details.ExtraFont = SUBFONT_NOT_USED;
    break;
  }
}

void CFont::SetWrapx(float x) { Details.WrapEnd = x; }

void CFont::SetCentreSize(float x) { Details.Centrex = x; }

void CFont::SetRightJustifyWrap(float Wrap) { Details.RightJustifyWrap = Wrap; }

void CFont::SetAlphaFade(float Alpha) { Details.AlphaFade = Alpha; }

void CFont::SetDropColor(const CRGBA &Color) {
  Details.DropColor = Color;

  if (Details.AlphaFade < 255.0f) {
    float Temp = Details.Color.alpha;
    Temp = Details.AlphaFade * Temp;
    Temp /= 255.0f;
    Details.DropColor.alpha = Temp;
  }
}

void CFont::SetDropShadowPosition(int8 Amount) {
  Details.EdgeAmount = 0;
  Details.EdgeSpace = 0;
  Details.DropAmount = Amount;
}

void CFont::SetEdge(int8 Amount) {
  Details.DropAmount = 0;
  Details.EdgeAmount = Amount;
  Details.EdgeSpace = Amount;
}

void CFont::SetProportional(bool8 prop) { Details.Proportional = prop; }

void CFont::SetBackground(bool8 bground, bool8 outline) {
  Details.Background = bground;
  Details.BackgroundOutline = outline;
}

void CFont::SetBackgroundColor(const CRGBA &Color) { Details.BGColor = Color; }

void CFont::SetJustify(bool8 justify) { Details.Justify = justify; }

void CFont::SetOrientation(uint8 orientation) {
  switch (orientation) {
  case FO_CENTRE:
    Details.Centre = true;
    Details.RightJustify = false;
    break;
  case FO_LEFT:
    Details.Centre = false;
    Details.RightJustify = false;
    break;
  case FO_RIGHT:
    Details.Centre = false;
    Details.RightJustify = true;
    break;
  }
}

// the glyphs the font textures don't have: 145 shows as 64, and anything past
// 155 as a space
uint8 CFont::RemapCharacterWithoutGraphic(uint8 Character) {
  if (Character == 145)
    Character = 64;
  else if (Character > 155)
    Character = 0;
  return Character;
}

const CFontDetails &CFont::GetDetails() { return Details; }

void CFont::SetDetails(const CFontDetails &NewDetails) { Details = NewDetails; }

void RenderFontBuffer() { CFont::RenderFontBuffer(); }

// ---------------------------------------------------------------------------
// Not PC's (#5865, docs/fonts.md): UTF-8 text and its glyphs
// ---------------------------------------------------------------------------

int32 CFont::FaceOf(int32 Style, uint8 ExtraFont) {
  if (Style == FO_FONT_STYLE_BANK)
    return ExtraFont == SUBFONT_LETTERS_ONLY ? FONT_FACE_SPACEAGE
                                             : FONT_FACE_GOTHIC;
  return ExtraFont == SUBFONT_STANDARD ? FONT_FACE_HEADING : FONT_FACE_STANDARD;
}

// a script text's style's face (SetFontStyle's styles)
int32 CFont::ScriptFace(int32 Style) {
  switch (Style) {
  case FO_FONT_STYLE_SPACEAGE:
    return FONT_FACE_SPACEAGE;
  case FO_FONT_STYLE_HEADING:
    return FONT_FACE_HEADING;
  case FO_FONT_STYLE_BANK:
    return FONT_FACE_GOTHIC;
  default:
    return FONT_FACE_STANDARD;
  }
}

// a face's sub-font, as SetFontStyle sets it
uint8 CFont::FaceExtraFont(int32 face) {
  switch (face) {
  case FONT_FACE_SPACEAGE:
    return SUBFONT_LETTERS_ONLY;
  case FONT_FACE_HEADING:
    return SUBFONT_STANDARD;
  default:
    return SUBFONT_NOT_USED;
  }
}

int32 CFont::CellForCodepoint(int32 face, uint32 Codepoint) {
  uint32 code;
  if (Codepoint < 0x80)
    code = Codepoint;
  else if (Codepoint < 0x100 && foreign_table[Codepoint - 0x80])
    code = foreign_table[Codepoint - 0x80];
  else
    return -1;
  if (code < ' ')
    return -1;

  uint8 extraFont = FaceExtraFont(face);
  uint8 cell = extraFont ? FindSubFontCharacter(code - ' ', extraFont)
                         : RemapCharacterWithoutGraphic(code - ' ');
  // what PC draws as a space is one here too
  if (cell == 0 || cell == '?' ||
      (extraFont && cell == FONT_REPLACEMENT_SPACE_CHAR))
    return cell;
  if (cell > FONT_NUM_PROP_CHARACTERS)
    return -1;
  // a cell with nothing in it: the base font's character
  if (CFontGlyphs::CanTrace(CFontGlyphs::TextureOf(face)) &&
      !CFontGlyphs::HasCell(face, cell))
    return -1;
  return cell;
}

uint8 CFont::CellWidth(int32 face, uint8 Cell) {
  return Size[CFontGlyphs::TextureOf(face)].x[Cell];
}

uint32 CFont::NextGlyph(const char *&pCharacters, int32 face) {
  uint32 codepoint = CUtf8::Next(pCharacters);
  int32 cell = CellForCodepoint(face, codepoint);
  if (cell >= 0)
    return cell;
  if (CFontGlyphs::HasVector(face, codepoint))
    return FONT_GLYPH_VECTOR | codepoint;
  return 0; // a character no font has: a space
}

uint32 CFont::UpperCaseCodepoint(uint32 Codepoint) {
  return CUtf8::UpperCase(Codepoint);
}
