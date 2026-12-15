// RetroSync native: hand-drawn settings page, see rspage.h.
#include "rspage.h"

#include <aknutils.h>
#include <avkon.hrh>
#include "rstheme.h"
#include "rsdraw.h"

static const TInt KRows = 24;
// 1.1 clean list: rows run edge to edge, text 12 px in, hairlines between
static const TInt KMargin = 12;
static const TInt KPad = 10;

// colours from rstheme.h (1.1)
static TRgb Bg()     { return RsTheme::Bg(); }
static TRgb Card()   { return RsTheme::Card(); }
static TRgb Ink()    { return RsTheme::Ink(); }
static TRgb Muted()  { return RsTheme::Muted(); }
static TRgb Accent() { return RsTheme::Accent(); }
static TRgb Sel()    { return RsTheme::Selected(); }
static TRgb Off()    { return RsTheme::Raised(); }
static TRgb OnAcc()  { return RsTheme::OnAccent(); }
static TRgb Colour(TInt aC)
    {
    switch (aC)
        {
        case 1: return RsTheme::Green();
        case 2: return RsTheme::Warn();
        case 3: return RsTheme::Red();
        default: return Accent();
        }
    }

CRsPage* CRsPage::NewL(const TRect& aRect, MRsPageObserver& aObserver)
    {
    CRsPage* self = new (ELeave) CRsPage(aObserver);
    CleanupStack::PushL(self);
    self->ConstructL(aRect);
    CleanupStack::Pop(self);
    return self;
    }

CRsPage::CRsPage(MRsPageObserver& aObserver)
    : iObserver(aObserver), iCount(0), iFocus(0), iScroll(0), iContentH(0), iAreaBottom(0),
      iPenY(0), iPenStartY(0), iPenSlot(-1), iPenSeg(-1), iDragged(EFalse)
    {
    iBtnId[0] = iBtnId[1] = 0;
    }

void CRsPage::ConstructL(const TRect& aRect)
    {
    iRows = new (ELeave) TRsPageRow[KRows];
    iBig = AknLayoutUtils::FontFromId(EAknLogicalFontTitleFont);
    iBold = AknLayoutUtils::FontFromId(EAknLogicalFontPrimaryFont);
    iSmall = AknLayoutUtils::FontFromId(EAknLogicalFontSecondaryFont);
    CreateWindowL();
    EnableDragEvents();
    SetRect(aRect);
    ActivateL();
    }

CRsPage::~CRsPage()
    {
    delete[] iRows;
    }

void CRsPage::HandleResourceChange(TInt aType)
    {
    CCoeControl::HandleResourceChange(aType);
    if (aType == KEikDynamicLayoutVariantSwitch)
        {
        iBig = AknLayoutUtils::FontFromId(EAknLogicalFontTitleFont);
        iBold = AknLayoutUtils::FontFromId(EAknLogicalFontPrimaryFont);
        iSmall = AknLayoutUtils::FontFromId(EAknLogicalFontSecondaryFont);
        }
    }

void CRsPage::Reset()
    {
    iCount = 0;
    iBtnId[0] = iBtnId[1] = 0;
    }

static void Put(TDes& aTo, const TDesC& aFrom)
    {
    aTo.Copy(aFrom.Left(aTo.MaxLength()));
    }

void CRsPage::AddStatus(TInt aColor, const TDesC& aTitle, const TDesC& aLine)
    {
    if (iCount >= KRows)
        return;
    TRsPageRow& r = iRows[iCount++];
    r.iKind = ERsRowStatus;
    r.iId = 0;
    r.iNum = aColor;
    Put(r.iLabel, aTitle);
    Put(r.iValue, aLine);
    }

void CRsPage::AddSegment(const TDesC& aA, const TDesC& aB, const TDesC& aC, TInt aSelected)
    {
    if (iCount >= KRows)
        return;
    TRsPageRow& r = iRows[iCount++];
    r.iKind = ERsRowSegment;
    r.iId = 0;
    r.iNum = aSelected;
    Put(r.iSeg[0], aA);
    Put(r.iSeg[1], aB);
    Put(r.iSeg[2], aC);
    }

void CRsPage::AddField(TInt aId, const TDesC& aLabel, const TDesC& aValue)
    {
    if (iCount >= KRows)
        return;
    TRsPageRow& r = iRows[iCount++];
    r.iKind = ERsRowField;
    r.iId = aId;
    Put(r.iLabel, aLabel);
    Put(r.iValue, aValue);
    }

void CRsPage::AddSwitch(TInt aId, const TDesC& aLabel, TBool aOn)
    {
    if (iCount >= KRows)
        return;
    TRsPageRow& r = iRows[iCount++];
    r.iKind = ERsRowSwitch;
    r.iId = aId;
    r.iNum = aOn ? 1 : 0;
    Put(r.iLabel, aLabel);
    r.iValue.Zero();
    }

void CRsPage::AddAction(TInt aId, const TDesC& aLabel, const TDesC& aValue)
    {
    if (iCount >= KRows)
        return;
    TRsPageRow& r = iRows[iCount++];
    r.iKind = ERsRowAction;
    r.iId = aId;
    Put(r.iLabel, aLabel);
    Put(r.iValue, aValue);
    }

void CRsPage::AddSection(const TDesC& aLabel)
    {
    if (iCount >= KRows)
        return;
    TRsPageRow& r = iRows[iCount++];
    r.iKind = ERsRowSection;
    r.iId = 0;
    Put(r.iLabel, aLabel);
    }

void CRsPage::SetButtons(TInt aIdA, const TDesC& aA, TInt aIdB, const TDesC& aB)
    {
    iBtnId[0] = aIdA;
    iBtnId[1] = aIdB;
    Put(iBtnText[0], aA);
    Put(iBtnText[1], aB);
    }

TBool CRsPage::Focusable(TInt aIndex) const
    {
    if (aIndex >= iCount)
        return iBtnId[aIndex - iCount] != 0;
    TInt k = iRows[aIndex].iKind;
    return k != ERsRowStatus && k != ERsRowSection;
    }

void CRsPage::Redraw()
    {
    if (iFocus >= FocusCount())
        iFocus = 0;
    if (!Focusable(iFocus))
        MoveFocus(1);
    Layout();
    DrawNow();
    }

void CRsPage::Layout()
    {
    TSize s = Size();
    TInt y = 0;
    TInt bh = iBold->HeightInPixels() + 3 * KPad;
    TBool btns = iBtnId[0] || iBtnId[1];
    iAreaBottom = btns ? s.iHeight - bh - 2 * KMargin : s.iHeight;
    for (TInt i = 0; i < iCount; i++)
        {
        TInt h;
        switch (iRows[i].iKind)
            {
            case ERsRowStatus:
                h = KPad + iBig->HeightInPixels() + 2 + iSmall->HeightInPixels() + KPad + 2;
                break;
            case ERsRowSegment:
                h = iSmall->HeightInPixels() + 3 * KPad;
                break;
            case ERsRowSection:
                h = iSmall->HeightInPixels() + KPad + 8;
                break;
            default:
                h = iBold->HeightInPixels() + iSmall->HeightInPixels() + 2 * KPad + 4;
                break;
            }
        iY[i] = y;
        iH[i] = h;
        y += h;
        }
    iContentH = y + KMargin;
    // keep the focused row on screen
    if (iFocus < iCount)
        {
        if (iY[iFocus] - iScroll < 0)
            iScroll = iY[iFocus] - KMargin;
        if (iY[iFocus] + iH[iFocus] - iScroll > iAreaBottom)
            iScroll = iY[iFocus] + iH[iFocus] - iAreaBottom + KMargin;
        }
    TInt maxScroll = iContentH - iAreaBottom;
    if (iScroll > maxScroll)
        iScroll = maxScroll;
    if (iScroll < 0)
        iScroll = 0;
    }

void CRsPage::Text(CWindowGc& aGc, const CFont* aFont, const TDesC& aText, TInt aX, TInt aBase,
                   TInt aMaxW, TRgb aColor) const
    {
    TBuf<160> t;
    t.Copy(aText.Left(t.MaxLength()));
    if (aMaxW > 0)
        AknTextUtils::ClipToFit(t, *aFont, aMaxW);
    aGc.UseFont(aFont);
    aGc.SetPenStyle(CGraphicsContext::ESolidPen);
    aGc.SetPenColor(aColor);
    aGc.SetBrushStyle(CGraphicsContext::ENullBrush);
    aGc.DrawText(t, TPoint(aX, aBase));
    aGc.DiscardFont();
    }

void CRsPage::Draw(const TRect& aRect) const
    {
    CWindowGc& gc = SystemGc();
    TSize s = Size();
    gc.SetPenStyle(CGraphicsContext::ENullPen);
    gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
    gc.SetBrushColor(Bg());
    gc.DrawRect(aRect);
    TInt w = s.iWidth - 2 * KMargin;
    gc.SetClippingRect(TRect(0, 0, s.iWidth, iAreaBottom));
    for (TInt i = 0; i < iCount; i++)
        {
        const TRsPageRow& r = iRows[i];
        TInt y = iY[i] - iScroll;
        TInt h = iH[i];
        if (y + h < 0 || y > iAreaBottom)
            continue;
        TBool sel = iFocus == i;
        TRect row(0, y, s.iWidth, y + h);
        gc.SetPenStyle(CGraphicsContext::ENullPen);
        gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
        if (r.iKind == ERsRowSection)
            {
            Text(gc, iSmall, r.iLabel, KMargin, y + h - 4 - 2, 0, Muted());
            continue;
            }
        if (r.iKind == ERsRowStatus)
            {
            // a dot in the status colour, the title, the line under it
            TInt sH = iSmall->HeightInPixels();
            TInt d = Max(6, sH * 2 / 5);
            TInt ty = y + KPad;
            RsDraw::Disc(gc, KMargin * 8 + d * 4, (ty + iBig->HeightInPixels() / 2) * 8, d * 4,
                         Colour(r.iNum), Bg());
            TInt x = KMargin + d + 8;
            TInt tw = s.iWidth - KMargin - x;
            Text(gc, iBig, r.iLabel, x, ty + iBig->AscentInPixels(), tw, Ink());
            Text(gc, iSmall, r.iValue, x, ty + iBig->HeightInPixels() + 2 + iSmall->AscentInPixels(),
                 tw, Muted());
            gc.SetBrushColor(RsTheme::Hairline());
            gc.DrawRect(TRect(0, y + h - 1, s.iWidth, y + h));
            continue;
            }
        if (r.iKind == ERsRowSegment)
            {
            // three choices side by side; the chosen one cyan, outlined in
            // white while the row has the focus
            TInt gap = 6;
            TInt cw = (w - 2 * gap) / 3;
            TInt bh = h - KPad;
            for (TInt k = 0; k < 3; k++)
                {
                TInt cx = KMargin + k * (cw + gap);
                TRect c(cx, y + KPad / 2, k == 2 ? KMargin + w : cx + cw, y + KPad / 2 + bh);
                TBool on = r.iNum == k;
                TRgb fill = on ? Accent() : Card();
                if (sel && on)
                    RsDraw::FrameRound(gc, c, RsTheme::KButtonRadius, 2, RsTheme::White(), fill,
                                       Bg());
                else
                    RsDraw::FillRound(gc, c, RsTheme::KButtonRadius, fill, Bg());
                TBuf<24> t(r.iSeg[k]);
                AknTextUtils::ClipToFit(t, *iSmall, c.Width() - 8);
                TInt tw = iSmall->TextWidthInPixels(t);
                Text(gc, iSmall, t, c.iTl.iX + (c.Width() - tw) / 2,
                     c.iTl.iY + (c.Height() - iSmall->HeightInPixels()) / 2 +
                     iSmall->AscentInPixels(), 0, on ? OnAcc() : Ink());
                }
            continue;
            }
        // field, switch, action: one row of the list, the selected one lit
        // with the cyan bar on its left
        TRgb under = sel ? Sel() : Bg();
        if (sel)
            {
            gc.SetBrushColor(Sel());
            gc.DrawRect(row);
            gc.SetBrushColor(Accent());
            gc.DrawRect(TRect(0, y, RsTheme::KBarWidth, y + h));
            }
        gc.SetBrushColor(RsTheme::Hairline());
        gc.DrawRect(TRect(0, y + h - 1, s.iWidth, y + h));
        TInt x = KMargin;
        TInt right = s.iWidth - KMargin;
        TInt rw = right - x;
        if (r.iKind == ERsRowSwitch)
            {
            TInt sh = Max(16, iBold->HeightInPixels() * 4 / 5) & ~1;
            TInt sw = sh * 2 - 2;
            TInt cy = y + h / 2;
            TRect t(right - sw, cy - sh / 2, right, cy + sh / 2);
            RsDraw::FillRound(gc, t, sh / 2, r.iNum ? Accent() : Off(), under);
            TInt kr = sh / 2 - 3;
            TInt kcx = r.iNum ? t.iBr.iX - sh / 2 : t.iTl.iX + sh / 2;
            RsDraw::Disc(gc, kcx * 8, cy * 8, kr * 8, RsTheme::White(),
                         r.iNum ? Accent() : Off());
            rw -= sw + KPad;
            }
        if (r.iKind == ERsRowAction || r.iKind == ERsRowField)
            {
            TInt g = Max(12, iSmall->HeightInPixels() * 4 / 5);
            RsDraw::Glyph(gc, RsDraw::EGlyphChevron, TPoint(right - g, y + (h - g) / 2), g,
                          Muted(), under);
            rw -= g + KPad;
            }
        if (r.iValue.Length() || r.iKind == ERsRowField)
            {
            TInt ty = y + (h - iSmall->HeightInPixels() - 2 - iBold->HeightInPixels()) / 2;
            Text(gc, iSmall, r.iLabel, x, ty + iSmall->AscentInPixels(), rw, Muted());
            TPtrC v(r.iValue.Length() ? TPtrC(r.iValue) : TPtrC(_L("(not set)")));
            Text(gc, iBold, v, x, ty + iSmall->HeightInPixels() + 2 + iBold->AscentInPixels(), rw,
                 Ink());
            }
        else
            Text(gc, iBold, r.iLabel, x, y + (h - iBold->HeightInPixels()) / 2 + iBold->AscentInPixels(),
                 rw, Ink());
        }
    gc.CancelClippingRect();
    // buttons: the main one filled cyan, the other outlined red; the
    // focused one gets a white outline
    if (iBtnId[0] || iBtnId[1])
        {
        TInt bh = iBold->HeightInPixels() + 3 * KPad;
        TInt by = s.iHeight - bh - KMargin;
        for (TInt b = 0; b < 2; b++)
            {
            if (!iBtnId[b])
                continue;
            TBool only = !(iBtnId[0] && iBtnId[1]);
            TInt bw = only ? w : (b == 0 ? w * 38 / 100 : w - w * 38 / 100 - KMargin);
            TInt bx = only ? KMargin : (b == 0 ? KMargin : KMargin + w * 38 / 100 + KMargin);
            TRect r(bx, by, bx + bw, by + bh);
            TBool primary = b == 1 || only;
            TBool sel = iFocus == iCount + b;
            TRgb fill = primary ? Accent() : Bg();
            if (sel)
                RsDraw::FrameRound(gc, r, RsTheme::KButtonRadius, 2, RsTheme::White(), fill, Bg());
            else if (primary)
                RsDraw::FillRound(gc, r, RsTheme::KButtonRadius, fill, Bg());
            else
                RsDraw::FrameRound(gc, r, RsTheme::KButtonRadius, 2, RsTheme::Red(), fill, Bg());
            TBuf<24> t(iBtnText[b]);
            AknTextUtils::ClipToFit(t, *iBold, r.Width() - 2 * KPad);
            TInt tw = iBold->TextWidthInPixels(t);
            Text(gc, iBold, t, r.iTl.iX + (r.Width() - tw) / 2,
                 r.iTl.iY + (bh - iBold->HeightInPixels()) / 2 + iBold->AscentInPixels(), 0,
                 primary ? OnAcc() : RsTheme::Red());
            }
        }
    }

void CRsPage::MoveFocus(TInt aDir)
    {
    TInt n = FocusCount();
    TInt f = iFocus;
    for (TInt k = 0; k < n; k++)
        {
        f += aDir;
        if (f < 0 || f >= n)
            return;
        if (Focusable(f))
            {
            iFocus = f;
            return;
            }
        }
    }

void CRsPage::FireL(TInt aSlot, TInt aSegment)
    {
    if (aSlot >= iCount)
        {
        TInt id = iBtnId[aSlot - iCount];
        if (id)
            iObserver.PageActivateL(id);
        return;
        }
    const TRsPageRow& r = iRows[aSlot];
    if (r.iKind == ERsRowSegment)
        {
        if (aSegment >= 0)
            iObserver.PageSegmentL(aSegment);
        }
    else
        iObserver.PageActivateL(r.iId);
    }

void CRsPage::ActivateFocusL()
    {
    FireL(iFocus, -1);
    }

TKeyResponse CRsPage::OfferKeyEventL(const TKeyEvent& aKeyEvent, TEventCode aType)
    {
    if (aType != EEventKey)
        return EKeyWasNotConsumed;
    switch (aKeyEvent.iCode)
        {
        case EKeyUpArrow:
            MoveFocus(-1);
            Layout();
            DrawNow();
            return EKeyWasConsumed;
        case EKeyDownArrow:
            MoveFocus(1);
            Layout();
            DrawNow();
            return EKeyWasConsumed;
        case EKeyLeftArrow:
        case EKeyRightArrow:
            {
            TInt d = aKeyEvent.iCode == EKeyLeftArrow ? -1 : 1;
            if (iFocus < iCount && iRows[iFocus].iKind == ERsRowSegment)
                {
                TInt k = iRows[iFocus].iNum + d;
                if (k >= 0 && k <= 2)
                    iObserver.PageSegmentL(k);
                }
            else if (iFocus >= iCount && iBtnId[0] && iBtnId[1])
                {
                iFocus = iCount + (d > 0 ? 1 : 0);
                DrawNow();
                }
            return EKeyWasConsumed;
            }
        case EKeyDevice3:
        case EKeyEnter:
            if (iFocus < iCount && iRows[iFocus].iKind == ERsRowSegment)
                return EKeyWasConsumed;
            ActivateFocusL();
            return EKeyWasConsumed;
        default:
            break;
        }
    return EKeyWasNotConsumed;
    }

void CRsPage::HandlePointerEventL(const TPointerEvent& aEvent)
    {
    TPoint at = aEvent.iPosition;
    if (aEvent.iType == TPointerEvent::EButton1Down)
        {
        iPenY = iPenStartY = at.iY;
        iDragged = EFalse;
        iPenSlot = -1;
        iPenSeg = -1;
        TInt bh = iBold->HeightInPixels() + 3 * KPad;
        TInt w = Size().iWidth - 2 * KMargin;
        if (at.iY >= iAreaBottom && (iBtnId[0] || iBtnId[1]))
            {
            if (at.iY < Size().iHeight)
                {
                TBool only = !(iBtnId[0] && iBtnId[1]);
                TInt b = only ? (iBtnId[0] ? 0 : 1) : (at.iX < KMargin + w * 38 / 100 + KMargin / 2 ? 0 : 1);
                iPenSlot = iCount + b;
                }
            (void)bh;
            }
        else
            {
            TInt cy = at.iY + iScroll;
            for (TInt i = 0; i < iCount; i++)
                {
                if (cy >= iY[i] && cy < iY[i] + iH[i] && Focusable(i))
                    {
                    iPenSlot = i;
                    if (iRows[i].iKind == ERsRowSegment)
                        iPenSeg = Min(2, Max(0, (at.iX - KMargin) * 3 / Max(1, w)));
                    }
                }
            }
        }
    else if (aEvent.iType == TPointerEvent::EDrag)
        {
        TInt dy = iPenY - at.iY;
        if (Abs(at.iY - iPenStartY) > 8)
            iDragged = ETrue;
        if (iDragged && dy)
            {
            iScroll += dy;
            iPenY = at.iY;
            Layout();
            DrawNow();
            }
        }
    else if (aEvent.iType == TPointerEvent::EButton1Up)
        {
        if (iDragged || iPenSlot < 0)
            return;
        iFocus = iPenSlot;
        FireL(iPenSlot, iPenSeg);
        }
    }
