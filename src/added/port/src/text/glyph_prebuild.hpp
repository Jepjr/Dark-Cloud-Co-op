#pragma once

// Jep (co-op), coop-firstopen: the pad art made ahead (glyph_draw.cpp), so the first button hint drawn never reads its atlas
// and makes its texture in its own frame. Kept apart from glyph_draw.hpp so main.cpp needs no glyph types.
namespace dc::text {

/** The art of the pad style in use and the PS3 pad's (a Select/Start fallback) read and made a texture now; whether each was. */
void GlyphPrebuild(bool &style, bool &ps3);

} // namespace dc::text
