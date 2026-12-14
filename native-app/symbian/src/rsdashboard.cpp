// RetroSync native: the main screen, drawn by hand. Plain filled shapes and
// one font family: a full repaint of a 240x320 screen takes a few ms on the
// N79/N82, so every key press is answered with an immediate redraw.
#include "rsdashboard.h"

#include <aknutils.h>
#include <e32math.h>
#include <avkon.hrh>
#include <eikenv.h>
#include "rs_engine.h"
#include "rsworker.h"
#include "rstheme.h"

// one spacing grid: 2 / 4 / 6 / 8 px; colours from rstheme.h (1.1)
static const TInt KMargin = 8;
static const TInt KPad = 8;
static const TInt KIcon = 36;

using namespace RsTheme;

static TRgb KindColor(TInt aKind)
    {
    switch (aKind)
        {
        case ERsCardOk: return Green();
        case ERsCardWarn: return RsTheme::Warn();
        case ERsCardError: return Red();
        default: return Accent();
        }
    }

// folder direction: two-way cyan, phone to computer green, computer to phone violet
static TRgb ModeColor(TInt aMode)
    {
    if (aMode == RS_SENDONLY)
        return Green();
    if (aMode == RS_RECEIVEONLY)
        return Violet();
    return Accent();
    }

static TRgb ModeTint(TInt aMode)
    {
    if (aMode == RS_SENDONLY)
        return GreenTint();
    if (aMode == RS_RECEIVEONLY)
        return VioletTint();
    return AccentTint();
    }

CRsDashboard* CRsDashboard::NewL(const TRect& aRect, MRsDashObserver& aObserver)
    {
    CRsDashboard* self = new (ELeave) CRsDashboard(aObserver);
    CleanupStack::PushL(self);
    self->ConstructL(aRect);
    CleanupStack::Pop(self);
    return self;
    }

CRsDashboard::CRsDashboard(MRsDashObserver& aObserver)
    : iObserver(aObserver), iFocus(0), iTop(0), iRowsTop(0), iCardBottom(0),
      iRingDone(0), iRingTotal(0), iRingMille(0), iWizard(0), iHitN(0), iGridTop(0),
      iGridBottom(0), iPenHit(-1), iPenY(0), iDragged(EFalse), iVisibleRows(4),
      iKind(ERsCardIdle), iProgress(-1), iTicks(0)
    {
    }

void CRsDashboard::ConstructL(const TRect& aRect)
    {
    iRows = new (ELeave) CArrayFixFlat<TRsRow>(8);
    iBig = AknLayoutUtils::FontFromId(EAknLogicalFontTitleFont);
    iBold = AknLayoutUtils::FontFromId(EAknLogicalFontPrimaryFont);
    iSmall = AknLayoutUtils::FontFromId(EAknLogicalFontSecondaryFont);
    CreateWindowL();
    EnableDragEvents();
    SetRect(aRect);
    ActivateL();
    }

CRsDashboard::~CRsDashboard()
    {
    delete iGc;
    delete iDev;
    delete iBmp;
    delete iRows;
    }

void CRsDashboard::MakeBufferL()
    {
    delete iGc;
    iGc = 0;
    delete iDev;
    iDev = 0;
    delete iBmp;
    iBmp = 0;
    TSize s = Size();
    if (s.iWidth <= 0 || s.iHeight <= 0)
        return;
    iBmp = new (ELeave) CFbsBitmap;
    User::LeaveIfError(iBmp->Create(s, ControlEnv()->ScreenDevice()->DisplayMode()));
    iDev = CFbsBitmapDevice::NewL(iBmp);
    User::LeaveIfError(iDev->CreateContext(iGc));
    }

void CRsDashboard::SizeChanged()
    {
    TRAPD(err, MakeBufferL());
    if (err != KErrNone)
        {
        delete iGc;
        iGc = 0;
        }
    Render();
    }

void CRsDashboard::HandleResourceChange(TInt aType)
    {
    CCoeControl::HandleResourceChange(aType);
    if (aType == KEikDynamicLayoutVariantSwitch)
        {
        iBig = AknLayoutUtils::FontFromId(EAknLogicalFontTitleFont);
        iBold = AknLayoutUtils::FontFromId(EAknLogicalFontPrimaryFont);
        iSmall = AknLayoutUtils::FontFromId(EAknLogicalFontSecondaryFont);
        }
    }

void CRsDashboard::SetCard(TInt aKind, const TDesC& aTitle, const TDesC& aLine2,
                           const TDesC& aLine3, TInt aProgress)
    {
    iKind = aKind;
    iRingTotal = 0;
    iWizard = 0;
    iStatus.Zero();
    iTitle.Copy(aTitle.Left(iTitle.MaxLength()));
    iLine2.Copy(aLine2.Left(iLine2.MaxLength()));
    iLine3.Copy(aLine3.Left(iLine3.MaxLength()));
    iProgress = aProgress;
    }

void CRsDashboard::SetStatus(const TDesC& aStatus)
    {
    iStatus.Copy(aStatus.Left(iStatus.MaxLength()));
    }

void CRsDashboard::SetRowsL(const CArrayFix<TRsRow>& aRows)
    {
    iRows->Reset();
    for (TInt i = 0; i < aRows.Count(); i++)
        iRows->AppendL(aRows[i]);
    if (iFocus > iRows->Count() + 2)
        iFocus = iRows->Count() + 2;
    KeepVisible();
    }

void CRsDashboard::SetFocusIndex(TInt aFocus)
    {
    if (aFocus < 0)
        aFocus = 0;
    if (aFocus > iRows->Count() + 2)
        aFocus = iRows->Count() + 2;
    iFocus = aFocus;
    KeepVisible();
    }

void CRsDashboard::Tick()
    {
    iTicks++;
    }

void CRsDashboard::Refresh()
    {
    Render();
    DrawDeferred();
    }

void CRsDashboard::Hit(const TRect& aRect, TInt aFocus)
    {
    if (iHitN < 40)
        {
        iHitR[iHitN] = aRect;
        iHitF[iHitN] = aFocus;
        iHitN++;
        }
    }

TInt CRsDashboard::HitTest(const TPoint& aAt) const
    {
    for (TInt i = 0; i < iHitN; i++)
        {
        if (iHitR[i].Contains(aAt))
            return iHitF[i];
        }
    return -1;
    }

TInt CRsDashboard::RowHeight() const
    {
    // one folder per row: icon square, name and one line under it
    return Max(KIcon, iBold->HeightInPixels() + iSmall->HeightInPixels() + 2) + 2 * KPad + 2;
    }

void CRsDashboard::KeepVisible()
    {
    TInt n = iRows->Count();
    TInt row;
    if (iFocus >= 1 && iFocus <= n)
        row = iFocus - 1;
    else if (iFocus == n + 1)
        row = n;
    else
        return;
    if (iVisibleRows < 1)
        iVisibleRows = 1;
    if (row < iTop)
        iTop = row;
    if (row >= iTop + iVisibleRows)
        iTop = row - iVisibleRows + 1;
    }

// focus order as drawn: idle = card, Sync all now, folders, Add folder;
// busy = card, folders, Add folder, Stop at the bottom
TInt CRsDashboard::OrderAt(TInt aPos) const
    {
    TInt n = iRows->Count();
    if (aPos <= 0)
        return 0;
    if (iKind != ERsCardBusy)
        return aPos == 1 ? n + 2 : aPos - 1;
    return aPos;               // 1..n folders, n+1 Add folder, n+2 Stop
    }

TInt CRsDashboard::OrderPos(TInt aFocus) const
    {
    TInt n = iRows->Count();
    if (aFocus <= 0)
        return 0;
    if (iKind != ERsCardBusy)
        return aFocus == n + 2 ? 1 : aFocus + 1;
    return aFocus;
    }

void CRsDashboard::Move(TInt /*aDx*/, TInt aDy)
    {
    if (iWizard || !aDy)
        return;
    TInt pos = OrderPos(iFocus) + (aDy > 0 ? 1 : -1);
    if (pos < 0 || pos > iRows->Count() + 2)
        return;
    iFocus = OrderAt(pos);
    KeepVisible();
    Render();
    DrawNow();
    }

TKeyResponse CRsDashboard::OfferKeyEventL(const TKeyEvent& aKeyEvent, TEventCode aType)
    {
    if (aType != EEventKey)
        return EKeyWasNotConsumed;
    switch (aKeyEvent.iCode)
        {
        case EKeyUpArrow:
            Move(0, -1);
            return EKeyWasConsumed;
        case EKeyDownArrow:
            Move(0, 1);
            return EKeyWasConsumed;
        case EKeyLeftArrow:
            Move(-1, 0);
            return EKeyWasConsumed;
        case EKeyRightArrow:
            Move(1, 0);
            return EKeyWasConsumed;
        case EKeyDevice3:
        case EKeyEnter:
            iObserver.DashActivateL(iFocus);
            return EKeyWasConsumed;
        default:
            break;
        }
    return EKeyWasNotConsumed;
    }

// Tap: highlight; tap on the highlighted item: the same as OK (the card and
// the buttons are one tap, since they start focused or are buttons). Drag
// scrolls the folder tiles.
void CRsDashboard::HandlePointerEventL(const TPointerEvent& aEvent)
    {
    TPoint at = aEvent.iPosition;
    TInt rowH = RowHeight();
    if (aEvent.iType == TPointerEvent::EButton1Down)
        {
        iPenHit = HitTest(at);
        iPenY = at.iY;
        iDragged = EFalse;
        }
    else if (aEvent.iType == TPointerEvent::EDrag)
        {
        TInt steps = (iPenY - at.iY) / rowH;
        if (!steps || at.iY < iGridTop || at.iY > iGridBottom)
            return;
        iPenY -= steps * rowH;
        iDragged = ETrue;
        TInt maxTop = Max(0, iRows->Count() + 1 - iVisibleRows);
        TInt top = Max(0, Min(maxTop, iTop + steps));
        if (top == iTop)
            return;
        iTop = top;
        Render();
        DrawNow();
        }
    else if (aEvent.iType == TPointerEvent::EButton1Up)
        {
        TInt hit = HitTest(at);
        if (iDragged || hit < 0 || hit != iPenHit)
            return;
        if (hit == iFocus || hit == 0 || hit == BarIndex() || hit == AddIndex())
            {
            iFocus = hit;
            iObserver.DashActivateL(hit);
            return;
            }
        SetFocusIndex(hit);
        Render();
        DrawNow();
        }
    }

void CRsDashboard::SetRing(TInt aDone, TInt aTotal, TInt aPerMille)
    {
    iRingDone = aDone;
    iRingTotal = aTotal;
    iRingMille = aPerMille;
    }

void CRsDashboard::SetWizard(TInt aStep, const TDesC& aButton)
    {
    iWizard = aStep;
    iWizBtn.Copy(aButton.Left(iWizBtn.MaxLength()));
    if (aStep)
        iFocus = 0;
    }

void CRsDashboard::Draw(const TRect& aRect) const
    {
    CWindowGc& gc = SystemGc();
    if (iBmp && iGc)
        gc.BitBlt(aRect.iTl, iBmp, aRect);
    else
        {
        gc.SetBrushColor(Bg());
        gc.Clear(aRect);
        }
    }

void CRsDashboard::Text(CFbsBitGc& gc, const CFont* aFont, const TDesC& aText, TInt aX,
                        TInt aBaseline, TInt aMaxWidth, TRgb aColor)
    {
    TBuf<160> t;
    t.Copy(aText.Left(t.MaxLength()));
    if (aMaxWidth > 0)
        AknTextUtils::ClipToFit(t, *aFont, aMaxWidth);
    gc.UseFont(aFont);
    gc.SetPenStyle(CGraphicsContext::ESolidPen);
    gc.SetPenColor(aColor);
    gc.SetBrushStyle(CGraphicsContext::ENullBrush);
    gc.DrawText(t, TPoint(aX, aBaseline));
    gc.DiscardFont();
    }


static TRgb StateColor(TInt aState)
    {
    switch (aState)
        {
        case ERsResOk: return Green();
        case ERsResWarn: return RsTheme::Warn();
        case ERsResFail: return Red();
        case -1: return Accent();
        default: return Grey();
        }
    }

// the word at the right of a folder row; empty before its first sync
static const TDesC& StateWord(TInt aState)
    {
    _LIT(KDone, "Done");
    _LIT(KCheck, "Check");
    _LIT(KFailed, "Failed");
    _LIT(KStopped, "Stopped");
    _LIT(KSyncing, "Syncing");
    switch (aState)
        {
        case ERsResOk: return KDone;
        case ERsResWarn: return KCheck;
        case ERsResFail: return KFailed;
        case ERsResStopped: return KStopped;
        case -1: return KSyncing;
        default: return KNullDesC;
        }
    }

// main action: a filled cyan pill; Stop: an outlined red pill
void CRsDashboard::DrawButton(CFbsBitGc& gc, const TRect& aRect, const TDesC& aText,
                              TBool aSel, TBool aStop)
    {
    TSize corner(aRect.Height(), aRect.Height());
    gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
    gc.SetBrushColor(aStop ? Bg() : Accent());
    if (aSel || aStop)
        {
        gc.SetPenStyle(CGraphicsContext::ESolidPen);
        gc.SetPenSize(TSize(aSel ? 3 : 2, aSel ? 3 : 2));
        gc.SetPenColor(aSel ? White() : Red());
        }
    else
        gc.SetPenStyle(CGraphicsContext::ENullPen);
    gc.DrawRoundRect(aRect, corner);
    gc.SetPenSize(TSize(1, 1));
    gc.SetPenStyle(CGraphicsContext::ENullPen);
    TBuf<60> t;
    t.Copy(aText.Left(t.MaxLength()));
    AknTextUtils::ClipToFit(t, *iBold, aRect.Width() - 2 * KPad);
    TInt tw = iBold->TextWidthInPixels(t);
    TInt x = aRect.iTl.iX + (aRect.Width() - tw) / 2;
    TInt base = aRect.iTl.iY + (aRect.Height() - iBold->HeightInPixels()) / 2 +
                iBold->AscentInPixels();
    Text(gc, iBold, t, x, base, 0, aStop ? Red() : OnAccent());
    }

void CRsDashboard::DrawRing(CFbsBitGc& gc, TInt& aY)
    {
    TSize s = Size();
    TInt d = Min(s.iWidth * 5 / 10, s.iHeight * 30 / 100);
    TInt cx = s.iWidth / 2;
    TInt top = aY + KPad + 4;
    TRect box(TPoint(cx - d / 2, top), TSize(d, d));
    TInt thick = Max(8, d / 10);
    gc.SetPenStyle(CGraphicsContext::ENullPen);
    gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
    gc.SetBrushColor(Raised());
    gc.DrawEllipse(box);
    TInt permille = iRingTotal > 0 ? (iRingDone * 1000 + iRingMille) / iRingTotal : 0;
    if (permille > 1000)
        permille = 1000;
    gc.SetBrushColor(Accent());
    if (permille >= 1000)
        gc.DrawEllipse(box);
    else if (permille > 0)
        {
        // DrawPie runs counter-clockwise from its first point to its second:
        // from the end of the arc back to 12 o'clock
        TReal ang = 6.283185307 * permille / 1000.0;
        TReal sn = 0, cs = 0;
        Math::Sin(sn, ang);
        Math::Cos(cs, ang);
        TInt r = d / 2;
        TPoint c(box.Center());
        TPoint end(c.iX + (TInt)(sn * r * 2), c.iY - (TInt)(cs * r * 2));
        gc.DrawPie(box, end, TPoint(c.iX, c.iY - r * 2));
        }
    TRect inner(box);
    inner.Shrink(thick, thick);
    gc.SetBrushColor(Bg());
    gc.DrawEllipse(inner);
    TBuf<24> big;
    big.Format(_L("%d%%"), permille / 10);
    TInt tw = iBig->TextWidthInPixels(big);
    TInt mid = box.Center().iY;
    TBool many = iRingTotal > 1;
    TInt base = many ? mid - 2 : mid + iBig->AscentInPixels() / 2 - 2;
    Text(gc, iBig, big, cx - tw / 2, base, 0, Ink());
    if (many)
        {
        TBuf<32> sub;
        TInt cur = iRingDone + 1 > iRingTotal ? iRingTotal : iRingDone + 1;
        sub.Format(_L("folder %d of %d"), cur, iRingTotal);
        TInt fw = iSmall->TextWidthInPixels(sub);
        Text(gc, iSmall, sub, cx - fw / 2, mid + 2 + iSmall->AscentInPixels(), 0, Muted());
        }
    // the file now moving, on a card with its own bar
    TInt y = box.iBr.iY + KPad + 4;
    TInt w = s.iWidth - 2 * KMargin;
    TInt sH = iSmall->HeightInPixels();
    TInt h = KPad + iBold->HeightInPixels() + 4 + sH + KPad;
    if (iProgress != -1)
        h += 6 + KPad;
    if (iLine3.Length())
        h += sH + 2;
    TRect card(KMargin, y, KMargin + w, y + h);
    gc.SetBrushColor(Card());
    if (iFocus == 0)
        {
        gc.SetPenStyle(CGraphicsContext::ESolidPen);
        gc.SetPenSize(TSize(2, 2));
        gc.SetPenColor(Accent());
        }
    gc.DrawRoundRect(card, TSize(KCardCorner, KCardCorner));
    gc.SetPenSize(TSize(1, 1));
    gc.SetPenStyle(CGraphicsContext::ENullPen);
    TInt x = card.iTl.iX + KPad + 2;
    TInt tw2 = card.Width() - 2 * KPad - 4;
    TInt ty = card.iTl.iY + KPad;
    Text(gc, iBold, iTitle, x, ty + iBold->AscentInPixels(), tw2, Ink());
    ty += iBold->HeightInPixels() + 4;
    Text(gc, iSmall, iLine2, x, ty + iSmall->AscentInPixels(), tw2, Muted());
    ty += sH;
    if (iProgress != -1)
        {
        ty += KPad;
        DrawBar(gc, TRect(x, ty, card.iBr.iX - KPad - 2, ty + 6), Accent());
        ty += 6;
        }
    if (iLine3.Length())
        {
        ty += 2;
        Text(gc, iSmall, iLine3, x, ty + iSmall->AscentInPixels(), tw2, Muted());
        }
    Hit(TRect(KMargin, aY, KMargin + w, card.iBr.iY), 0);
    aY = card.iBr.iY;
    }

// a 6 px track with its fill; a short sweeping segment while the size is unknown
void CRsDashboard::DrawBar(CFbsBitGc& gc, const TRect& aBar, TRgb aColor)
    {
    gc.SetPenStyle(CGraphicsContext::ENullPen);
    gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
    gc.SetBrushColor(Raised());
    gc.DrawRoundRect(aBar, TSize(6, 6));
    gc.SetBrushColor(aColor);
    TInt bw = aBar.Width();
    if (iProgress >= 0)
        {
        TInt fw = bw * (iProgress > 1000 ? 1000 : iProgress) / 1000;
        if (fw > 0)
            {
            if (fw < 6)
                fw = 6;
            gc.DrawRoundRect(TRect(aBar.iTl.iX, aBar.iTl.iY, aBar.iTl.iX + fw, aBar.iBr.iY),
                             TSize(6, 6));
            }
        }
    else
        {
        TInt seg = bw / 4;
        TInt phase = iTicks % 16;
        TInt pos = phase < 8 ? phase : 16 - phase;
        TInt sx = aBar.iTl.iX + (bw - seg) * pos / 8;
        gc.DrawRoundRect(TRect(sx, aBar.iTl.iY, sx + seg, aBar.iBr.iY), TSize(6, 6));
        }
    }

void CRsDashboard::DrawWizard(CFbsBitGc& gc, TInt& aY)
    {
    TSize s = Size();
    TInt w = s.iWidth - 2 * KMargin;
    TInt segW = (w - 2 * 6) / 3;
    gc.SetPenStyle(CGraphicsContext::ENullPen);
    gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
    for (TInt i = 0; i < 3; i++)
        {
        gc.SetBrushColor(i < iWizard ? Accent() : Raised());
        TInt x = KMargin + i * (segW + 6);
        gc.DrawRoundRect(TRect(x, aY + KPad, x + segW, aY + KPad + 6), TSize(6, 6));
        }
    TBuf<24> st;
    st.Format(_L("Step %d of 3"), iWizard);
    Text(gc, iSmall, st, KMargin + 2, aY + KPad + 6 + 4 + iSmall->AscentInPixels(), 0, Muted());
    aY += KPad + 6 + 4 + iSmall->HeightInPixels();
    DrawCard(gc, aY);
    TInt bh = iBold->HeightInPixels() + 3 * KPad;
    TRect b(KMargin, aY + KPad, KMargin + w, aY + KPad + bh);
    DrawButton(gc, b, iWizBtn, EFalse, EFalse);
    Hit(b, 0);
    aY = b.iBr.iY;
    }

// one folder: tinted icon square, name, "Two-way · 12 sent at 14:02", status word
void CRsDashboard::DrawRow(CFbsBitGc& gc, const TRect& aRect, const TRsRow& aRow, TBool aSel)
    {
    gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
    gc.SetBrushColor(aSel ? Selected() : Card());
    if (aSel)
        {
        gc.SetPenStyle(CGraphicsContext::ESolidPen);
        gc.SetPenSize(TSize(2, 2));
        gc.SetPenColor(Accent());
        }
    else
        gc.SetPenStyle(CGraphicsContext::ENullPen);
    gc.DrawRoundRect(aRect, TSize(KTileCorner, KTileCorner));
    gc.SetPenSize(TSize(1, 1));
    gc.SetPenStyle(CGraphicsContext::ENullPen);

    TInt ix = aRect.iTl.iX + KPad;
    TInt iy = aRect.iTl.iY + (aRect.Height() - KIcon) / 2;
    DrawIcon(gc, TPoint(ix, iy), aRow.iMode);

    const TDesC& word = StateWord(aRow.iState);
    TInt ww = word.Length() ? iSmall->TextWidthInPixels(word) : 0;
    TInt x = ix + KIcon + KPad;
    TInt right = aRect.iBr.iX - KPad;
    TInt textH = iBold->HeightInPixels() + 2 + iSmall->HeightInPixels();
    TInt y = aRect.iTl.iY + (aRect.Height() - textH) / 2;
    TInt nameW = right - x - (ww ? ww + KPad : 0);
    Text(gc, iBold, aRow.iName, x, y + iBold->AscentInPixels(), nameW, Ink());
    if (ww)
        Text(gc, iSmall, word, right - ww, y + iBold->AscentInPixels(), 0,
             StateColor(aRow.iState));
    y += iBold->HeightInPixels() + 2;
    TRgb c2 = aRow.iState == ERsResFail ? Red() : Muted();
    Text(gc, iSmall, aRow.iSub, x, y + iSmall->AscentInPixels(), right - x, c2);
    if (aRow.iState == -1)
        {
        TInt keep = iProgress;
        iProgress = -2;                 // sweep: the ring shows the real figure
        DrawBar(gc, TRect(x, aRect.iBr.iY - 6, right, aRect.iBr.iY - 3), Accent());
        iProgress = keep;
        }
    }

void CRsDashboard::Render()
    {
    if (!iGc || !iBmp)
        return;
    CFbsBitGc& gc = *iGc;
    TSize s = Size();
    iHitN = 0;
    gc.SetPenStyle(CGraphicsContext::ENullPen);
    gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
    gc.SetBrushColor(Bg());
    gc.DrawRect(TRect(TPoint(0, 0), s));

    TInt y = 0;
    if (iWizard)
        {
        DrawWizard(gc, y);
        return;
        }
    TBool busy = iKind == ERsCardBusy;
    if (busy && iRingTotal > 0)
        DrawRing(gc, y);
    else
        {
        DrawCard(gc, y);
        Hit(TRect(KMargin, 0, s.iWidth - KMargin, y), 0);
        }
    iCardBottom = y;

    TInt n = iRows->Count();
    TInt bh = iBold->HeightInPixels() + 2 * KPad + 4;
    TInt bottom = s.iHeight - KMargin;
    if (busy)
        {
        // Stop sits at the bottom, away from the thumb's resting place on OK
        TRect bar(KMargin, bottom - bh, s.iWidth - KMargin, bottom);
        _LIT(KStop, "Stop");
        DrawButton(gc, bar, KStop, iFocus == n + 2, ETrue);
        Hit(bar, n + 2);
        bottom = bar.iTl.iY - KPad;
        }
    else
        {
        TRect bar(KMargin, y + KPad, s.iWidth - KMargin, y + KPad + bh);
        _LIT(KSyncAll, "Sync all now");
        DrawButton(gc, bar, KSyncAll, iFocus == n + 2, EFalse);
        Hit(bar, n + 2);
        y = bar.iBr.iY;
        }

    // "FOLDERS" and how many
    y += KPad + 4;
    _LIT(KFolders, "FOLDERS");
    Text(gc, iSmall, KFolders, KMargin + 4, y + iSmall->AscentInPixels(), 0, Muted());
    TBuf<8> cnt;
    cnt.Num(n);
    Text(gc, iSmall, cnt, s.iWidth - KMargin - 4 - iSmall->TextWidthInPixels(cnt),
         y + iSmall->AscentInPixels(), 0, Muted());
    y += iSmall->HeightInPixels() + 4;

    // one column of rows, scrolled by whole rows; "+ Add folder" comes last
    iGridTop = y;
    iGridBottom = bottom;
    TInt th = RowHeight();
    TInt gap = 6;
    iVisibleRows = (iGridBottom - iGridTop + gap) / (th + gap);
    if (iVisibleRows < 1)
        iVisibleRows = 1;
    KeepVisible();
    iRowsTop = iGridTop;
    TInt ah = iBold->HeightInPixels() + 2 * KPad + 4;
    TInt py = iGridTop;
    for (TInt r = iTop; r <= n; r++)
        {
        if (r < n)
            {
            if (py + th > iGridBottom + 1)
                break;
            TRect t(KMargin, py, s.iWidth - KMargin, py + th);
            DrawRow(gc, t, (*iRows)[r], iFocus == r + 1);
            Hit(t, r + 1);
            py += th + gap;
            }
        else
            {
            if (py + ah > iGridBottom + 1)
                break;
            TRect t(KMargin, py, s.iWidth - KMargin, py + ah);
            TBool sel = iFocus == n + 1;
            gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
            gc.SetBrushColor(sel ? Selected() : Bg());
            gc.SetPenStyle(sel ? CGraphicsContext::ESolidPen : CGraphicsContext::EDashedPen);
            gc.SetPenSize(TSize(sel ? 2 : 1, sel ? 2 : 1));
            gc.SetPenColor(sel ? Accent() : Border());
            gc.DrawRoundRect(t, TSize(KTileCorner, KTileCorner));
            gc.SetPenSize(TSize(1, 1));
            gc.SetPenStyle(CGraphicsContext::ENullPen);
            _LIT(KAdd, "+  Add folder");
            TInt aw = iBold->TextWidthInPixels(KAdd);
            Text(gc, iBold, KAdd, t.iTl.iX + (t.Width() - aw) / 2,
                 t.iTl.iY + (ah - iBold->HeightInPixels()) / 2 + iBold->AscentInPixels(), 0,
                 sel ? Accent() : Muted());
            Hit(t, n + 1);
            }
        }
    }

// the computer card: a status line with its dot, the computer's name large,
// its address small; or a result / progress card with the same frame
void CRsDashboard::DrawCard(CFbsBitGc& gc, TInt& aBottom)
    {
    TSize s = Size();
    TInt w = s.iWidth - 2 * KMargin;
    TInt tH = iBig->HeightInPixels();
    TInt sH = iSmall->HeightInPixels();
    TInt h = KPad + 4;
    if (iStatus.Length())
        h += sH + 4;
    h += tH + 4 + sH;
    if (iProgress != -1)
        h += KPad + 6;
    if (iLine3.Length())
        h += 4 + sH;
    h += KPad + 4;
    TInt top = aBottom + KMargin;
    TRect card(KMargin, top, KMargin + w, top + h);
    TBool focused = iFocus == 0 && !iWizard;
    TRgb accent = KindColor(iKind);

    gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
    gc.SetBrushColor(focused ? Selected() : Card());
    if (focused)
        {
        gc.SetPenStyle(CGraphicsContext::ESolidPen);
        gc.SetPenSize(TSize(2, 2));
        gc.SetPenColor(Accent());
        }
    else
        gc.SetPenStyle(CGraphicsContext::ENullPen);
    gc.DrawRoundRect(card, TSize(KCardCorner, KCardCorner));
    gc.SetPenSize(TSize(1, 1));
    gc.SetPenStyle(CGraphicsContext::ENullPen);

    TInt x = card.iTl.iX + KPad + 4;
    TInt tw = card.iBr.iX - KPad - 4 - x;
    TInt y = card.iTl.iY + KPad + 4;
    if (iStatus.Length())
        {
        TRgb dot = iKind == ERsCardIdle ? Green() : accent;
        TInt dy = y + (sH - 8) / 2;
        gc.SetBrushColor(dot);
        gc.DrawEllipse(TRect(x, dy, x + 8, dy + 8));
        Text(gc, iSmall, iStatus, x + 14, y + iSmall->AscentInPixels(), tw - 14,
             iKind == ERsCardIdle ? Green() : accent);
        y += sH + 4;
        }
    Text(gc, iBig, iTitle, x, y + iBig->AscentInPixels(), tw, Ink());
    y += tH + 4;
    Text(gc, iSmall, iLine2, x, y + iSmall->AscentInPixels(), tw, Muted());
    y += sH;
    if (iProgress != -1)
        {
        y += KPad;
        DrawBar(gc, TRect(x, y, card.iBr.iX - KPad - 4, y + 6), accent);
        y += 6;
        }
    if (iLine3.Length())
        {
        y += 4;
        Text(gc, iSmall, iLine3, x, y + iSmall->AscentInPixels(), tw, Ink());
        }
    aBottom = card.iBr.iY;
    }

// a tinted square with the direction drawn in the folder's colour:
// up = phone to computer, down = computer to phone, two arrows = two-way
void CRsDashboard::DrawIcon(CFbsBitGc& gc, const TPoint& aAt, TInt aMode)
    {
    TRect box(aAt, TSize(KIcon, KIcon));
    gc.SetPenStyle(CGraphicsContext::ENullPen);
    gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
    gc.SetBrushColor(ModeTint(aMode));
    gc.DrawRoundRect(box, TSize(KIconCorner, KIconCorner));
    gc.SetPenStyle(CGraphicsContext::ESolidPen);
    gc.SetPenSize(TSize(2, 2));
    gc.SetPenColor(ModeColor(aMode));
    TInt cx = box.iTl.iX + KIcon / 2;
    TInt cy = box.iTl.iY + KIcon / 2;
    if (aMode == RS_SENDONLY || aMode == RS_RECEIVEONLY)
        {
        TInt d = aMode == RS_SENDONLY ? -1 : 1;
        gc.DrawLine(TPoint(cx, cy - 7 * d), TPoint(cx, cy + 7 * d));
        gc.DrawLine(TPoint(cx, cy + 7 * d), TPoint(cx - 5, cy + 2 * d));
        gc.DrawLine(TPoint(cx, cy + 7 * d), TPoint(cx + 5, cy + 2 * d));
        }
    else
        {
        gc.DrawLine(TPoint(cx - 7, cy - 4), TPoint(cx + 7, cy - 4));
        gc.DrawLine(TPoint(cx + 7, cy - 4), TPoint(cx + 3, cy - 8));
        gc.DrawLine(TPoint(cx - 7, cy + 4), TPoint(cx + 7, cy + 4));
        gc.DrawLine(TPoint(cx - 7, cy + 4), TPoint(cx - 3, cy + 8));
        }
    gc.SetPenSize(TSize(1, 1));
    gc.SetPenStyle(CGraphicsContext::ENullPen);
    }
