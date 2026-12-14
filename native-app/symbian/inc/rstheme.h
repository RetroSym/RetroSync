// RetroSync native 1.1: one palette for every hand-drawn screen (dashboard,
// pages, cards), the same as the Android app's. Flat fills only: near-black
// ground, grey cards, amber for the one main action on a screen, green / red
// for results only. Corner sizes are DrawRoundRect ellipse sizes (2 x radius).
#ifndef RSTHEME_H
#define RSTHEME_H

#include <gdi.h>

namespace RsTheme
    {
    inline TRgb Bg()        { return TRgb(0x10, 0x12, 0x14); }
    inline TRgb Card()      { return TRgb(0x1A, 0x1D, 0x21); }
    inline TRgb Raised()    { return TRgb(0x23, 0x27, 0x2C); }   // tracks, rows inside cards
    inline TRgb Border()    { return TRgb(0x3A, 0x3F, 0x46); }
    inline TRgb Ink()       { return TRgb(0xF2, 0xF2, 0xEE); }
    inline TRgb Muted()     { return TRgb(0xA3, 0xA8, 0xAE); }
    inline TRgb Accent()    { return TRgb(0xFF, 0xB5, 0x47); }   // amber
    inline TRgb OnAccent()  { return TRgb(0x1A, 0x12, 0x06); }
    inline TRgb AccentTint(){ return TRgb(0x2A, 0x24, 0x18); }
    inline TRgb Selected()  { return TRgb(0x26, 0x2A, 0x2F); }   // focused card
    inline TRgb Green()     { return TRgb(0x5B, 0xD3, 0x8A); }
    inline TRgb GreenTint() { return TRgb(0x1E, 0x2A, 0x20); }
    inline TRgb Blue()      { return TRgb(0x7C, 0xC4, 0xFF); }
    inline TRgb BlueTint()  { return TRgb(0x17, 0x24, 0x30); }
    inline TRgb Red()       { return TRgb(0xFF, 0x8A, 0x7A); }
    inline TRgb RedTint()   { return TRgb(0x3A, 0x22, 0x20); }
    inline TRgb Grey()      { return TRgb(0x8A, 0x8F, 0x96); }
    inline TRgb White()     { return TRgb(0xFF, 0xFF, 0xFF); }
    const TInt KCardCorner = 24;      // cards: 12 px radius
    const TInt KTileCorner = 20;      // folder rows
    const TInt KIconCorner = 16;      // icon squares
    }

#endif
