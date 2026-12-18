// PixelFont.h

#ifndef _PIXELFONT_h
#define _PIXELFONT_h

#include <Arduino.h>
#include <string.h>

// A small proportional font: every character is 7 rows tall and up to 4 columns wide (narrow ones like I, 1 and ! are less).
// '#' flips that pixel. One blank column goes between characters in running text.
struct Glyph { char ch; const char* rows[7]; };

static const uint8_t TEXT_ROWS = 7;

// The glyph for a character (letters are case-insensitive), or nullptr if the font does not have it.
// Available: A-Z 0-9 space . , ! ? - : ' / and * (which is the degree sign).
const Glyph* findGlyph(char ch);

// Columns the glyph is wide.
inline uint8_t glyphWidth(const Glyph* g) { return (uint8_t)strlen(g->rows[0]); }

#endif
