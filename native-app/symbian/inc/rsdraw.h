// RetroSync native 1.1: smooth shapes for the hand-drawn screens.
// CFbsBitGc and CWindowGc draw round rects, ellipses and slanted lines with
// hard, stair-stepped edges. These helpers draw the edge pixels themselves,
// mixed with the colour underneath (4 x 4 samples a pixel), so corners, dots
// and icons come out smooth. Straight parts are still plain DrawRect, so the
// cost is a few dozen Plot calls a shape.
#ifndef RSDRAW_H
#define RSDRAW_H

#include <gdi.h>

namespace RsDraw
    {
    // aFg over aBg, aAlpha 0..256
    TRgb Mix(TRgb aFg, TRgb aBg, TInt aAlpha);

    // a filled rectangle with round corners of aRadius px; aUnder is the
    // colour already drawn under it (the corners are mixed with it)
    void FillRound(CGraphicsContext& aGc, const TRect& aRect, TInt aRadius, TRgb aFill,
                   TRgb aUnder);

    // the same with an aWidth px outline in aStroke, aInside filling the rest
    void FrameRound(CGraphicsContext& aGc, const TRect& aRect, TInt aRadius, TInt aWidth,
                    TRgb aStroke, TRgb aInside, TRgb aUnder);

    // a filled circle; centre and radius in 1/8 px
    void Disc(CGraphicsContext& aGc, TInt aCx8, TInt aCy8, TInt aR8, TRgb aColor, TRgb aUnder);

    // line icons on a 24 x 24 grid, drawn aSize px big at aAt with round-ended
    // strokes, in one colour
    enum TGlyph
        {
        EGlyphTwoWay,      // two arrows, right and left
        EGlyphUp,          // phone to computer
        EGlyphDown,        // computer to phone
        EGlyphPlus,        // add
        EGlyphSync,        // a circle arrow: sync now
        EGlyphStop,        // a rounded square: stop
        EGlyphCheck,       // done
        EGlyphChevron      // ">" at the end of a row
        };
    void Glyph(CGraphicsContext& aGc, TGlyph aGlyph, const TPoint& aAt, TInt aSize,
               TRgb aColor, TRgb aUnder);
    }

#endif
