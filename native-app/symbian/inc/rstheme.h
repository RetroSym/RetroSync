// RetroSync native 1.1 (Clean list): one palette for every hand-drawn screen
// (dashboard, pages, cards), the 1.0 colours. Black ground, edge-to-edge rows
// split by hairlines, the selected row lit with a cyan bar on its left, cyan
// (the 1.0 accent) for the one main action on a screen, green / red for
// results only. Round shapes go through rsdraw.h, so their edges are smooth;
// radii here are in pixels.
#ifndef RSTHEME_H
#define RSTHEME_H

#include <gdi.h>

namespace RsTheme
    {
    inline TRgb Bg()        { return TRgb(0x00, 0x00, 0x00); }
    inline TRgb Card()      { return TRgb(0x0D, 0x14, 0x18); }
    inline TRgb Raised()    { return TRgb(0x1A, 0x26, 0x2C); }   // tracks, rows inside cards
    inline TRgb Border()    { return TRgb(0x2A, 0x3A, 0x42); }
    inline TRgb Ink()       { return TRgb(0xEA, 0xF6, 0xFB); }
    inline TRgb Muted()     { return TRgb(0x85, 0xA0, 0xAD); }
    inline TRgb Accent()    { return TRgb(0x22, 0xC3, 0xEE); }   // cyan, as in 1.0
    inline TRgb OnAccent()  { return TRgb(0x00, 0x16, 0x1D); }
    inline TRgb AccentTint(){ return TRgb(0x12, 0x26, 0x2D); }
    inline TRgb Selected()  { return TRgb(0x0E, 0x21, 0x29); }   // the selected row
    inline TRgb Hairline()  { return TRgb(0x1C, 0x23, 0x27); }   // between rows
    inline TRgb Green()     { return TRgb(0x5B, 0xD3, 0x8A); }
    inline TRgb GreenTint() { return TRgb(0x1E, 0x2A, 0x20); }
    inline TRgb Violet()    { return TRgb(0xB3, 0x9D, 0xFF); }
    inline TRgb VioletTint(){ return TRgb(0x22, 0x1D, 0x33); }
    inline TRgb Warn()      { return TRgb(0xF0, 0xA2, 0x3A); }   // some files failed / stopped
    inline TRgb Red()       { return TRgb(0xFF, 0x8A, 0x7A); }
    inline TRgb RedTint()   { return TRgb(0x3A, 0x22, 0x20); }
    inline TRgb Grey()      { return TRgb(0x8A, 0x8F, 0x96); }
    inline TRgb White()     { return TRgb(0xFF, 0xFF, 0xFF); }
    const TInt KCardRadius = 12;      // the card dialog
    const TInt KButtonRadius = 8;     // buttons
    const TInt KBarWidth = 4;         // the cyan bar on the selected row
    }

#endif
