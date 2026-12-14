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

// one spacing grid: 2 / 4 / 6 / 8 / 10 px; colours from rstheme.h (1.1 Tiles)
static const TInt KMargin = 10;
static const TInt KPad = 8;
static const TInt KGap = 10;
static const TInt KIcon = 28;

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

// one tile: icon, name, direction and its last result (Tiles, 1.1)
TInt CRsDashboard::RowHeight() const
    {
    return KPad + KIcon + 6 + iBold->HeightInPixels() + 2 + 2 * iSmall->HeightInPixels() + 2 +
           KPad;
    }

// tiles are two to a row; iTop is the first visible row of tiles
void CRsDashboard::KeepVisible()
    {
    TInt n = iRows->Count();
    if (iFocus < 1 || iFocus > n + 1)
        return;
    TInt row = (iFocus - 1) / 2;
    if (iVisibleRows < 1)
        iVisibleRows = 1;
    if (row < iTop)
        iTop = row;
    if (row >= iTop + iVisibleRows)
        iTop = row - iVisibleRows + 1;
    }

// cell c (0..n) is focus c + 1: folders, then "Add folder". Idle: card,
// Sync all now, tiles. Busy: card, tiles, Stop at the bottom.
void CRsDashboard::Move(TInt aDx, TInt aDy)
    {
    if (iWizard)
        return;
    TInt n = iRows->Count();
    TInt cells = n + 1;
    TInt btn = n + 2;
    TBool busy = iKind == ERsCardBusy;
    TInt f = iFocus;
    TInt next = f;
    if (f == 0)
        {
        if (aDy > 0)
            next = busy ? 1 : btn;
        }
    else if (f == btn)
        {
        if (!busy)
            {
            if (aDy < 0)
                next = 0;
            else if (aDy > 0)
                next = 1;
            }
        else if (aDy < 0)
            next = cells;              // the last tile
        }
    else
        {
        TInt c = f - 1;
        if (aDx)
            {
            TInt nc = c + (aDx > 0 ? 1 : -1);
            if (nc >= 0 && nc < cells && nc / 2 == c / 2)
                next = nc + 1;
            }
        else if (aDy < 0)
            next = c >= 2 ? c - 1 : (busy ? 0 : btn);
        else if (aDy > 0)
            {
            if (c + 2 < cells)
                next = c + 3;
            else if (c / 2 < (cells - 1) / 2)
                next = cells;          // the row below has one tile
            else if (busy)
                next = btn;
            }
        }
    if (next == f)
        return;
    iFocus = next;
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
// scrolls the tiles a row at a time.
void CRsDashboard::HandlePointerEventL(const TPointerEvent& aEvent)
    {
    TPoint at = aEvent.iPosition;
    TInt rowH = RowHeight() + KGap;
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
        TInt rows = (iRows->Count() + 2) / 2;
        TInt maxTop = Max(0, rows - iVisibleRows);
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

// main action: a filled cyan button with square-ish corners; Stop: outlined red
void CRsDashboard::DrawButton(CFbsBitGc& gc, const TRect& aRect, const TDesC& aText,
                              TBool aSel, TBool aStop)
    {
    TSize corner(KButtonCorner, KButtonCorner);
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

// the short name a tile shows for its folder's direction
static const TDesC& ModeShort(TInt aMode)
    {
    _LIT(KTwo, "Two-way");
    _LIT(KBackup, "Backup");
    _LIT(KToPhone, "To phone");
    if (aMode == RS_SENDONLY)
        return KBackup;
    if (aMode == RS_RECEIVEONLY)
        return KToPhone;
    return KTwo;
    }

// one tile: the direction glyph at the top, then name, "Two-way" and
// "Done · 12 sent · 14:02" at the bottom; a cyan outline when selected
void CRsDashboard::DrawTile(CFbsBitGc& gc, const TRect& aRect, const TRsRow& aRow, TBool aSel)
    {
    gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
    gc.SetBrushColor(aSel ? Selected() : Card());
    gc.SetPenStyle(CGraphicsContext::ENullPen);
    gc.DrawRoundRect(aRect, TSize(KTileCorner, KTileCorner));
    if (aSel)
        {
        gc.SetBrushStyle(CGraphicsContext::ENullBrush);
        gc.SetPenStyle(CGraphicsContext::ESolidPen);
        gc.SetPenSize(TSize(2, 2));
        gc.SetPenColor(Accent());
        TRect o(aRect);
        o.Shrink(1, 1);
        gc.DrawRoundRect(o, TSize(KTileCorner, KTileCorner));
        gc.SetPenSize(TSize(1, 1));
        gc.SetPenStyle(CGraphicsContext::ENullPen);
        gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
        }

    TInt x = aRect.iTl.iX + KPad + 2;
    TInt right = aRect.iBr.iX - KPad - 2;
    TInt tw = right - x;
    DrawIcon(gc, TPoint(x - 4, aRect.iTl.iY + KPad), aRow.iMode);

    TInt sH = iSmall->HeightInPixels();
    TInt y = aRect.iBr.iY - KPad - 2 * sH - 2 - iBold->HeightInPixels() - 2;
    Text(gc, iBold, aRow.iName, x, y + iBold->AscentInPixels(), tw, Ink());
    y += iBold->HeightInPixels() + 2;
    Text(gc, iSmall, ModeShort(aRow.iMode), x, y + iSmall->AscentInPixels(), tw, Muted());
    y += sH + 2;
    const TDesC& word = StateWord(aRow.iState);
    TInt lx = x;
    if (word.Length())
        {
        Text(gc, iSmall, word, lx, y + iSmall->AscentInPixels(), tw, StateColor(aRow.iState));
        lx += iSmall->TextWidthInPixels(word) + 4;
        }
    if (aRow.iSub.Length() && lx < right - 8)
        {
        TRgb c2 = aRow.iState == ERsResFail ? Red() : Muted();
        Text(gc, iSmall, aRow.iSub, lx, y + iSmall->AscentInPixels(), right - lx, c2);
        }
    if (aRow.iState == -1)
        {
        TInt keep = iProgress;
        iProgress = -2;                 // sweep: the ring shows the real figure
        DrawBar(gc, TRect(x, aRect.iBr.iY - 6, right, aRect.iBr.iY - 3), Accent());
        iProgress = keep;
        }
    }

// "+ Add folder": an outlined tile with a plus and the words in the middle
void CRsDashboard::DrawAddTile(CFbsBitGc& gc, const TRect& aRect, TBool aSel)
    {
    gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
    gc.SetBrushColor(aSel ? Selected() : Bg());
    gc.SetPenStyle(CGraphicsContext::ESolidPen);
    gc.SetPenSize(TSize(aSel ? 2 : 1, aSel ? 2 : 1));
    gc.SetPenColor(aSel ? Accent() : Border());
    TRect o(aRect);
    if (aSel)
        o.Shrink(1, 1);
    gc.DrawRoundRect(o, TSize(KTileCorner, KTileCorner));
    TRgb c = aSel ? Accent() : Muted();
    TInt bH = iBold->HeightInPixels();
    TInt cx = aRect.Center().iX;
    TInt top = aRect.Center().iY - (20 + 6 + bH) / 2;
    gc.SetPenSize(TSize(2, 2));
    gc.SetPenColor(c);
    gc.DrawLine(TPoint(cx, top), TPoint(cx, top + 20));
    gc.DrawLine(TPoint(cx - 10, top + 10), TPoint(cx + 10, top + 10));
    gc.SetPenSize(TSize(1, 1));
    gc.SetPenStyle(CGraphicsContext::ENullPen);
    _LIT(KAdd, "Add folder");
    TBuf<20> t(KAdd);
    AknTextUtils::ClipToFit(t, *iBold, aRect.Width() - 2 * KPad);
    TInt aw = iBold->TextWidthInPixels(t);
    Text(gc, iBold, t, cx - aw / 2, top + 26 + iBold->AscentInPixels(), 0, c);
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
    TInt bh = iBold->HeightInPixels() + 2 * KPad + 6;
    TInt bottom = s.iHeight - KMargin;
    if (busy)
        {
        // Stop sits at the bottom, away from the thumb's resting place on OK
        TRect bar(KMargin, bottom - bh, s.iWidth - KMargin, bottom);
        _LIT(KStop, "Stop");
        DrawButton(gc, bar, KStop, iFocus == n + 2, ETrue);
        Hit(bar, n + 2);
        bottom = bar.iTl.iY - KGap;
        }
    else
        {
        TRect bar(KMargin, y + KGap, s.iWidth - KMargin, y + KGap + bh);
        _LIT(KSyncAll, "Sync all now");
        DrawButton(gc, bar, KSyncAll, iFocus == n + 2, EFalse);
        Hit(bar, n + 2);
        y = bar.iBr.iY;
        }

    // two tiles to a row, scrolled by whole rows; "Add folder" is the last tile
    iGridTop = y + KGap;
    iGridBottom = bottom;
    TInt th = RowHeight();
    TInt tw = (s.iWidth - 2 * KMargin - KGap) / 2;
    iVisibleRows = (iGridBottom - iGridTop + KGap) / (th + KGap);
    if (iVisibleRows < 1)
        iVisibleRows = 1;
    KeepVisible();
    iRowsTop = iGridTop;
    TInt cells = n + 1;
    TInt py = iGridTop;
    for (TInt r = iTop; r * 2 < cells; r++)
        {
        if (py + th > iGridBottom + 1)
            break;
        for (TInt col = 0; col < 2; col++)
            {
            TInt c = r * 2 + col;
            if (c >= cells)
                break;
            TInt px = KMargin + col * (tw + KGap);
            TRect t(px, py, px + tw, py + th);
            if (c < n)
                DrawTile(gc, t, (*iRows)[c], iFocus == c + 1);
            else
                DrawAddTile(gc, t, iFocus == n + 1);
            Hit(t, c + 1);
            }
        py += th + KGap;
        }
    }

// the computer card: a strip on the left in the status colour, the
// computer's name, "Ready · 192.168.1.23" under it; or a result / progress
// card with the same frame
void CRsDashboard::DrawCard(CFbsBitGc& gc, TInt& aBottom)
    {
    TSize s = Size();
    TInt w = s.iWidth - 2 * KMargin;
    TInt tH = iBold->HeightInPixels();
    TInt sH = iSmall->HeightInPixels();
    TInt h = KPad + 4 + tH + 4 + sH;
    if (iProgress != -1)
        h += KPad + 6;
    if (iLine3.Length())
        h += 4 + sH;
    h += KPad + 4;
    TInt top = aBottom + KMargin;
    TRect card(KMargin, top, KMargin + w, top + h);
    TBool focused = iFocus == 0 && !iWizard;
    TRgb accent = KindColor(iKind);
    TRgb strip = iKind == ERsCardIdle ? Green() : accent;

    gc.SetPenStyle(CGraphicsContext::ENullPen);
    gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
    gc.SetBrushColor(strip);
    gc.DrawRoundRect(card, TSize(KCardCorner, KCardCorner));
    gc.SetBrushColor(focused ? Selected() : Card());
    gc.DrawRoundRect(TRect(card.iTl.iX + 4, card.iTl.iY, card.iBr.iX, card.iBr.iY),
                     TSize(KCardCorner, KCardCorner));
    // square the inner left edge between the corners so the strip is 4 px
    gc.DrawRect(TRect(card.iTl.iX + 4, card.iTl.iY + KCardCorner / 2,
                      card.iTl.iX + 4 + KCardCorner, card.iBr.iY - KCardCorner / 2));
    if (focused)
        {
        gc.SetBrushStyle(CGraphicsContext::ENullBrush);
        gc.SetPenStyle(CGraphicsContext::ESolidPen);
        gc.SetPenSize(TSize(2, 2));
        gc.SetPenColor(Accent());
        TRect o(card);
        o.Shrink(1, 1);
        gc.DrawRoundRect(o, TSize(KCardCorner, KCardCorner));
        gc.SetPenSize(TSize(1, 1));
        gc.SetPenStyle(CGraphicsContext::ENullPen);
        gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
        }

    TInt x = card.iTl.iX + 4 + KPad + 4;
    TInt tw = card.iBr.iX - KPad - 4 - x;
    TInt y = card.iTl.iY + KPad + 4;
    Text(gc, iBold, iTitle, x, y + iBold->AscentInPixels(), tw, Ink());
    y += tH + 4;
    TInt lx = x;
    if (iStatus.Length())
        {
        Text(gc, iSmall, iStatus, lx, y + iSmall->AscentInPixels(), tw, strip);
        lx += iSmall->TextWidthInPixels(iStatus);
        if (iLine2.Length() && lx < x + tw - 16)
            {
            _LIT(KDot, " \x00B7 ");
            Text(gc, iSmall, KDot, lx, y + iSmall->AscentInPixels(), 0, Muted());
            lx += iSmall->TextWidthInPixels(KDot);
            }
        }
    if (lx < x + tw - 8)
        Text(gc, iSmall, iLine2, lx, y + iSmall->AscentInPixels(), x + tw - lx, Muted());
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

// the direction drawn in the folder's colour, no box around it:
// up = phone to computer, down = computer to phone, two arrows = two-way
void CRsDashboard::DrawIcon(CFbsBitGc& gc, const TPoint& aAt, TInt aMode)
    {
    TRect box(aAt, TSize(KIcon, KIcon));
    gc.SetBrushStyle(CGraphicsContext::ENullBrush);
    gc.SetPenStyle(CGraphicsContext::ESolidPen);
    gc.SetPenSize(TSize(3, 3));
    gc.SetPenColor(ModeColor(aMode));
    TInt cx = box.iTl.iX + KIcon / 2;
    TInt cy = box.iTl.iY + KIcon / 2;
    if (aMode == RS_SENDONLY || aMode == RS_RECEIVEONLY)
        {
        TInt d = aMode == RS_SENDONLY ? -1 : 1;
        gc.DrawLine(TPoint(cx, cy - 9 * d), TPoint(cx, cy + 9 * d));
        gc.DrawLine(TPoint(cx, cy + 9 * d), TPoint(cx - 6, cy + 3 * d));
        gc.DrawLine(TPoint(cx, cy + 9 * d), TPoint(cx + 6, cy + 3 * d));
        }
    else
        {
        gc.DrawLine(TPoint(cx - 9, cy - 5), TPoint(cx + 9, cy - 5));
        gc.DrawLine(TPoint(cx + 9, cy - 5), TPoint(cx + 4, cy - 10));
        gc.DrawLine(TPoint(cx - 9, cy + 5), TPoint(cx + 9, cy + 5));
        gc.DrawLine(TPoint(cx - 9, cy + 5), TPoint(cx - 4, cy + 10));
        }
    gc.SetPenSize(TSize(1, 1));
    gc.SetPenStyle(CGraphicsContext::ENullPen);
    gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
    }
