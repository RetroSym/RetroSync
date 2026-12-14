// RetroSync native: smooth shapes, see rsdraw.h. Integer maths only (no
// float on the phone's soft-float build), coordinates in 1/8 px.
#include "rsdraw.h"

namespace
    {
    // sample offsets inside a pixel, in 1/8 px: 4 x 4 samples
    const TInt KSub[4] = { 1, 3, 5, 7 };

    void PlotMix(CGraphicsContext& aGc, TInt aX, TInt aY, TRgb aFg, TRgb aBg, TInt aCov16)
        {
        if (aCov16 <= 0)
            return;
        aGc.SetPenColor(aCov16 >= 16 ? aFg : RsDraw::Mix(aFg, aBg, aCov16 * 16));
        aGc.Plot(TPoint(aX, aY));
        }

    void PenForPlots(CGraphicsContext& aGc)
        {
        aGc.SetPenStyle(CGraphicsContext::ESolidPen);
        aGc.SetPenSize(TSize(1, 1));
        aGc.SetBrushStyle(CGraphicsContext::ENullBrush);
        }

    void Restore(CGraphicsContext& aGc)
        {
        aGc.SetPenStyle(CGraphicsContext::ENullPen);
        aGc.SetBrushStyle(CGraphicsContext::ESolidBrush);
        }

    // samples of pixel (aX, aY) inside the round rect (0..16)
    TInt CoverRound(TInt aX, TInt aY, const TRect& aR, TInt aRad)
        {
        TInt l = aR.iTl.iX * 8, r = aR.iBr.iX * 8, t = aR.iTl.iY * 8, b = aR.iBr.iY * 8;
        TInt rr = aRad * 8;
        TInt cxl = l + rr, cxr = r - rr, cyt = t + rr, cyb = b - rr;
        TInt n = 0;
        for (TInt j = 0; j < 4; j++)
            {
            TInt y = aY * 8 + KSub[j];
            if (y < t || y >= b)
                continue;
            TInt dy = y < cyt ? cyt - y : (y > cyb ? y - cyb : 0);
            for (TInt i = 0; i < 4; i++)
                {
                TInt x = aX * 8 + KSub[i];
                if (x < l || x >= r)
                    continue;
                TInt dx = x < cxl ? cxl - x : (x > cxr ? x - cxr : 0);
                if (dx * dx + dy * dy <= rr * rr)
                    n++;
                }
            }
        return n;
        }

    // squared distance from (aX, aY) to the segment a-b, all in 1/8 px
    TInt64 Dist2(TInt aX, TInt aY, TInt aAx, TInt aAy, TInt aBx, TInt aBy)
        {
        TInt64 vx = aBx - aAx, vy = aBy - aAy;
        TInt64 wx = aX - aAx, wy = aY - aAy;
        TInt64 len2 = vx * vx + vy * vy;
        TInt64 t = wx * vx + wy * vy;
        if (len2 == 0 || t <= 0)
            return wx * wx + wy * wy;
        if (t >= len2)
            {
            TInt64 ux = aX - aBx, uy = aY - aBy;
            return ux * ux + uy * uy;
            }
        TInt64 d = wx * wx + wy * wy - t * t / len2;
        return d < 0 ? 0 : d;
        }

    // segments on the 24-unit grid: x0, y0, x1, y1 (in half units, 0..48)
    const TInt KTwoWay[] = { 7, 16, 38, 16,   38, 16, 30, 8,   38, 16, 30, 24,
                             41, 32, 10, 32,  10, 32, 18, 24,  10, 32, 18, 40 };
    const TInt KUp[] = { 24, 40, 24, 9,   24, 9, 13, 20,   24, 9, 35, 20 };
    const TInt KDown[] = { 24, 8, 24, 39,   24, 39, 13, 28,   24, 39, 35, 28 };
    const TInt KPlus[] = { 24, 10, 24, 38,   10, 24, 38, 24 };
    const TInt KCheck[] = { 10, 25, 20, 35,   20, 35, 39, 14 };
    const TInt KChevron[] = { 18, 10, 32, 24,   32, 24, 18, 38 };
    // the sync circle's arrow head, at its open end (top)
    const TInt KSyncHead[] = { 28, 8, 22, 2,   28, 8, 22, 14 };
    }

TRgb RsDraw::Mix(TRgb aFg, TRgb aBg, TInt aAlpha)
    {
    if (aAlpha <= 0)
        return aBg;
    if (aAlpha >= 256)
        return aFg;
    TInt ia = 256 - aAlpha;
    return TRgb((aFg.Red() * aAlpha + aBg.Red() * ia) >> 8,
                (aFg.Green() * aAlpha + aBg.Green() * ia) >> 8,
                (aFg.Blue() * aAlpha + aBg.Blue() * ia) >> 8);
    }

void RsDraw::FillRound(CGraphicsContext& aGc, const TRect& aRect, TInt aRadius, TRgb aFill,
                       TRgb aUnder)
    {
    TInt w = aRect.Width(), h = aRect.Height();
    if (w <= 0 || h <= 0)
        return;
    TInt rad = aRadius;
    if (rad > w / 2)
        rad = w / 2;
    if (rad > h / 2)
        rad = h / 2;
    aGc.SetPenStyle(CGraphicsContext::ENullPen);
    aGc.SetBrushStyle(CGraphicsContext::ESolidBrush);
    aGc.SetBrushColor(aFill);
    if (rad <= 0)
        {
        aGc.DrawRect(aRect);
        return;
        }
    TInt l = aRect.iTl.iX, t = aRect.iTl.iY, r = aRect.iBr.iX, b = aRect.iBr.iY;
    aGc.DrawRect(TRect(l + rad, t, r - rad, b));
    aGc.DrawRect(TRect(l, t + rad, l + rad, b - rad));
    aGc.DrawRect(TRect(r - rad, t + rad, r, b - rad));
    // the corners, a row at a time: the partly covered pixels mixed one by
    // one, the fully covered run to the inside as one rect (the four corners
    // are mirror images)
    for (TInt y = 0; y < rad; y++)
        {
        TInt full = rad;
        for (TInt x = 0; x < rad; x++)
            {
            if (CoverRound(l + x, t + y, aRect, rad) >= 16)
                {
                full = x;
                break;
                }
            }
        if (full < rad)
            {
            aGc.SetPenStyle(CGraphicsContext::ENullPen);
            aGc.SetBrushStyle(CGraphicsContext::ESolidBrush);
            aGc.DrawRect(TRect(l + full, t + y, l + rad, t + y + 1));
            aGc.DrawRect(TRect(r - rad, t + y, r - full, t + y + 1));
            aGc.DrawRect(TRect(l + full, b - 1 - y, l + rad, b - y));
            aGc.DrawRect(TRect(r - rad, b - 1 - y, r - full, b - y));
            }
        PenForPlots(aGc);
        for (TInt x = 0; x < full; x++)
            {
            TInt c = CoverRound(l + x, t + y, aRect, rad);
            PlotMix(aGc, l + x, t + y, aFill, aUnder, c);
            PlotMix(aGc, r - 1 - x, t + y, aFill, aUnder, c);
            PlotMix(aGc, l + x, b - 1 - y, aFill, aUnder, c);
            PlotMix(aGc, r - 1 - x, b - 1 - y, aFill, aUnder, c);
            }
        }
    Restore(aGc);
    }

void RsDraw::FrameRound(CGraphicsContext& aGc, const TRect& aRect, TInt aRadius, TInt aWidth,
                        TRgb aStroke, TRgb aInside, TRgb aUnder)
    {
    FillRound(aGc, aRect, aRadius, aStroke, aUnder);
    TRect in(aRect);
    in.Shrink(aWidth, aWidth);
    TInt r = aRadius - aWidth;
    FillRound(aGc, in, r < 0 ? 0 : r, aInside, aStroke);
    }

void RsDraw::Disc(CGraphicsContext& aGc, TInt aCx8, TInt aCy8, TInt aR8, TRgb aColor,
                  TRgb aUnder)
    {
    TInt x0 = (aCx8 - aR8) / 8 - 1, x1 = (aCx8 + aR8) / 8 + 1;
    TInt y0 = (aCy8 - aR8) / 8 - 1, y1 = (aCy8 + aR8) / 8 + 1;
    TInt rr = aR8 * aR8;
    PenForPlots(aGc);
    for (TInt y = y0; y <= y1; y++)
        {
        for (TInt x = x0; x <= x1; x++)
            {
            TInt n = 0;
            for (TInt j = 0; j < 4; j++)
                {
                TInt dy = y * 8 + KSub[j] - aCy8;
                for (TInt i = 0; i < 4; i++)
                    {
                    TInt dx = x * 8 + KSub[i] - aCx8;
                    if (dx * dx + dy * dy <= rr)
                        n++;
                    }
                }
            PlotMix(aGc, x, y, aColor, aUnder, n);
            }
        }
    Restore(aGc);
    }

void RsDraw::Glyph(CGraphicsContext& aGc, TGlyph aGlyph, const TPoint& aAt, TInt aSize,
                   TRgb aColor, TRgb aUnder)
    {
    if (aSize < 8)
        return;
    if (aGlyph == EGlyphStop)
        {
        TInt m = aSize * 6 / 24;
        TRect sq(aAt.iX + m, aAt.iY + m, aAt.iX + aSize - m, aAt.iY + aSize - m);
        FillRound(aGc, sq, aSize * 3 / 24, aColor, aUnder);
        return;
        }
    const TInt* seg = 0;
    TInt n = 0;
    TBool ring = EFalse;
    switch (aGlyph)
        {
        case EGlyphTwoWay: seg = KTwoWay; n = sizeof(KTwoWay) / sizeof(TInt) / 4; break;
        case EGlyphUp: seg = KUp; n = sizeof(KUp) / sizeof(TInt) / 4; break;
        case EGlyphDown: seg = KDown; n = sizeof(KDown) / sizeof(TInt) / 4; break;
        case EGlyphPlus: seg = KPlus; n = sizeof(KPlus) / sizeof(TInt) / 4; break;
        case EGlyphCheck: seg = KCheck; n = sizeof(KCheck) / sizeof(TInt) / 4; break;
        case EGlyphChevron: seg = KChevron; n = sizeof(KChevron) / sizeof(TInt) / 4; break;
        case EGlyphSync:
            seg = KSyncHead;
            n = sizeof(KSyncHead) / sizeof(TInt) / 4;
            ring = ETrue;
            break;
        default:
            return;
        }
    // half grid units to 1/8 px: u * aSize * 8 / 48 = u * aSize / 6
    TInt ox = aAt.iX * 8, oy = aAt.iY * 8;
    TInt seg8[48];
    for (TInt k = 0; k < n * 4 && k < 48; k++)
        seg8[k] = seg[k] * aSize / 6 + ((k & 1) ? oy : ox);
    // stroke: 2.5 grid units wide (2.5 px on a 24 px icon)
    TInt half = aSize * 8 * 5 / 4 / 24;
    if (half < 6)
        half = 6;
    TInt64 half2 = (TInt64)half * half;
    // the circle: centre of the box, radius 8 units, open from 12 o'clock
    // to about 1 o'clock (where the arrow head sits)
    TInt rcx = ox + aSize * 4, rcy = oy + aSize * 4;
    TInt rr = aSize * 8 * 8 / 24;
    PenForPlots(aGc);
    for (TInt y = aAt.iY - 1; y <= aAt.iY + aSize; y++)
        {
        for (TInt x = aAt.iX - 1; x <= aAt.iX + aSize; x++)
            {
            TInt cov = 0;
            for (TInt j = 0; j < 4; j++)
                {
                TInt sy = y * 8 + KSub[j];
                for (TInt i = 0; i < 4; i++)
                    {
                    TInt sx = x * 8 + KSub[i];
                    TBool in = EFalse;
                    for (TInt s = 0; s < n && !in; s++)
                        {
                        const TInt* p = seg8 + s * 4;
                        if (Dist2(sx, sy, p[0], p[1], p[2], p[3]) <= half2)
                            in = ETrue;
                        }
                    if (!in && ring)
                        {
                        TInt dx = sx - rcx, dy = sy - rcy;
                        TInt d2 = dx * dx + dy * dy;
                        TInt lo = rr - half, hi = rr + half;
                        // the gap: above the centre, right of it, within ~30 degrees
                        TBool gap = dy < 0 && dx >= 0 && dx * 2 < -dy;
                        if (!gap && d2 >= lo * lo && d2 <= hi * hi)
                            in = ETrue;
                        }
                    if (in)
                        cov++;
                    }
                }
            PlotMix(aGc, x, y, aColor, aUnder, cov);
            }
        }
    Restore(aGc);
    }
