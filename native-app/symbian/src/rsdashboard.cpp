// RetroSync native: the main screen, drawn by hand as a clean list (1.1).
// Straight shapes are plain rects; anything round (dots, bars, icons, button
// corners) is drawn by rsdraw.cpp with smooth edges. One font family, sizes
// from the phone's layout, spacing from the screen width, so the same code
// fits the 808 (360x640) and the N79/N82 (240x320).
#include "rsdashboard.h"

#include <aknutils.h>
#include <e32math.h>
#include <avkon.hrh>
#include <eikenv.h>
#include "rs_engine.h"
#include "rsworker.h"
#include "rstheme.h"
#include "rsdraw.h"

using namespace RsTheme;

static TInt Scale(TInt aWidth, TInt aAt360, TInt aMin)
    {
    TInt v = aWidth * aAt360 / 360;
    return v < aMin ? aMin : v;
    }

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
    : iObserver(aObserver), iFocus(0), iTop(0),
      iRingDone(0), iRingTotal(0), iRingMille(0), iWizard(0), iHitN(0), iListTop(0),
      iListBottom(0), iPenHit(-1), iPenY(0), iDragged(EFalse), iVisibleRows(4),
      iSide(10), iIcon(16), iVPad(8), iTextX(40),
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

// spacing from the screen width: 16 px sides, 24 px icons, 12 px row
// padding at 360 px wide (808), less on a 240 px screen (N79/N82)
void CRsDashboard::Metrics()
    {
    TInt w = Size().iWidth;
    iSide = Scale(w, 16, 8);
    iIcon = Scale(w, 24, 16) & ~1;
    iVPad = Scale(w, 12, 6);
    iTextX = iSide + iIcon + Scale(w, 14, 8);
    }

void CRsDashboard::SizeChanged()
    {
    Metrics();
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

// one folder row: padding, name, one line under it, padding
TInt CRsDashboard::ItemHeight() const
    {
    return iVPad + iBold->HeightInPixels() + 2 + iSmall->HeightInPixels() + iVPad;
    }

// the list scrolls by whole rows; item k is folder k + 1, item n is Add folder
void CRsDashboard::KeepVisible()
    {
    TInt n = iRows->Count();
    if (iVisibleRows < 1)
        iVisibleRows = 1;
    TInt maxTop = n + 1 - iVisibleRows;
    if (maxTop < 0)
        maxTop = 0;
    if (iFocus >= 1 && iFocus <= n + 1)
        {
        TInt item = iFocus - 1;
        if (item < iTop)
            iTop = item;
        if (item >= iTop + iVisibleRows)
            iTop = item - iVisibleRows + 1;
        }
    if (iTop > maxTop)
        iTop = maxTop;
    if (iTop < 0)
        iTop = 0;
    }

// Screen order, top to bottom. Idle: header, Sync all now, folders, Add
// folder. Syncing: header, folders, Add folder, Stop (pinned at the bottom,
// away from where OK rests).
TInt CRsDashboard::OrderPos(TInt aFocus) const
    {
    TInt n = iRows->Count();
    if (aFocus <= 0)
        return 0;
    if (iKind == ERsCardBusy)
        return aFocus;
    if (aFocus == n + 2)
        return 1;
    return aFocus + 1;
    }

TInt CRsDashboard::OrderAt(TInt aPos) const
    {
    TInt n = iRows->Count();
    if (aPos <= 0)
        return 0;
    if (iKind == ERsCardBusy)
        return aPos;
    if (aPos == 1)
        return n + 2;
    return aPos - 1;
    }

void CRsDashboard::Move(TInt aDir)
    {
    if (iWizard)
        return;
    TInt last = iRows->Count() + 2;
    TInt p = OrderPos(iFocus) + aDir;
    if (p < 0 || p > last)
        return;
    iFocus = OrderAt(p);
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
            Move(-1);
            return EKeyWasConsumed;
        case EKeyDownArrow:
            Move(1);
            return EKeyWasConsumed;
        case EKeyLeftArrow:
        case EKeyRightArrow:
            return EKeyWasConsumed;     // one column: nothing to the side
        case EKeyDevice3:
        case EKeyEnter:
            iObserver.DashActivateL(iFocus);
            return EKeyWasConsumed;
        default:
            break;
        }
    return EKeyWasNotConsumed;
    }

// Tap: highlight; tap on the highlighted row: the same as OK (the header and
// the action rows act on the first tap). Drag scrolls the list a row at a time.
void CRsDashboard::HandlePointerEventL(const TPointerEvent& aEvent)
    {
    TPoint at = aEvent.iPosition;
    TInt rowH = ItemHeight();
    if (aEvent.iType == TPointerEvent::EButton1Down)
        {
        iPenHit = HitTest(at);
        iPenY = at.iY;
        iDragged = EFalse;
        }
    else if (aEvent.iType == TPointerEvent::EDrag)
        {
        if (at.iY < iListTop || at.iY > iListBottom || rowH <= 0)
            return;
        TInt steps = (iPenY - at.iY) / rowH;
        if (!steps)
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


// the short word for a folder's direction, first on its second line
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

static RsDraw::TGlyph ModeGlyph(TInt aMode)
    {
    if (aMode == RS_SENDONLY)
        return RsDraw::EGlyphUp;
    if (aMode == RS_RECEIVEONLY)
        return RsDraw::EGlyphDown;
    return RsDraw::EGlyphTwoWay;
    }

void CRsDashboard::DrawHairline(CFbsBitGc& gc, TInt aY)
    {
    gc.SetPenStyle(CGraphicsContext::ENullPen);
    gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
    gc.SetBrushColor(Hairline());
    gc.DrawRect(TRect(0, aY, Size().iWidth, aY + 1));
    }

// a thin track with round ends and its fill; aProgress 0..1000, or below 0
// for a short segment sweeping to and fro while the size is unknown
void CRsDashboard::DrawBar(CFbsBitGc& gc, const TRect& aBar, TRgb aColor, TRgb aUnder,
                           TInt aProgress)
    {
    TInt r = aBar.Height() / 2;
    RsDraw::FillRound(gc, aBar, r, Raised(), aUnder);
    TInt bw = aBar.Width();
    TRect fill;
    if (aProgress >= 0)
        {
        TInt fw = bw * (aProgress > 1000 ? 1000 : aProgress) / 1000;
        if (fw <= 0)
            return;
        if (fw < 2 * r)
            fw = 2 * r;
        fill = TRect(aBar.iTl.iX, aBar.iTl.iY, aBar.iTl.iX + fw, aBar.iBr.iY);
        }
    else
        {
        TInt seg = bw / 4;
        TInt phase = iTicks % 16;
        TInt pos = phase < 8 ? phase : 16 - phase;
        TInt sx = aBar.iTl.iX + (bw - seg) * pos / 8;
        fill = TRect(sx, aBar.iTl.iY, sx + seg, aBar.iBr.iY);
        }
    RsDraw::FillRound(gc, fill, r, aColor, aUnder);
    }

// One row of the list: icon, name, a line under it, a word at the right.
// Selected: a lit background with the cyan bar on its left edge.
void CRsDashboard::DrawRow(CFbsBitGc& gc, const TRect& aRect, TInt aGlyph, TRgb aGlyphColor,
                           const TDesC& aName, TRgb aNameColor, const TDesC& aSub,
                           TRgb aSubColor, const TDesC& aWord, TRgb aWordColor, TBool aSel)
    {
    TRgb under = aSel ? Selected() : Bg();
    gc.SetPenStyle(CGraphicsContext::ENullPen);
    gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
    if (aSel)
        {
        gc.SetBrushColor(Selected());
        gc.DrawRect(aRect);
        gc.SetBrushColor(Accent());
        gc.DrawRect(TRect(aRect.iTl.iX, aRect.iTl.iY, aRect.iTl.iX + KBarWidth, aRect.iBr.iY));
        }
    TInt top = aRect.iTl.iY;
    TInt h = aRect.Height();
    RsDraw::Glyph(gc, (RsDraw::TGlyph)aGlyph,
                  TPoint(aRect.iTl.iX + iSide, top + (h - iIcon) / 2), iIcon, aGlyphColor, under);
    TInt right = aRect.iBr.iX - iSide;
    if (aWord.Length())
        {
        TInt ww = iSmall->TextWidthInPixels(aWord);
        TInt wy = top + (h - iSmall->HeightInPixels()) / 2 + iSmall->AscentInPixels();
        Text(gc, iSmall, aWord, right - ww, wy, 0, aWordColor);
        right -= ww + iSide / 2;
        }
    TInt x = aRect.iTl.iX + iTextX;
    TInt tw = right - x;
    TInt bH = iBold->HeightInPixels();
    if (aSub.Length())
        {
        TInt y = top + (h - bH - 2 - iSmall->HeightInPixels()) / 2;
        Text(gc, iBold, aName, x, y + iBold->AscentInPixels(), tw, aNameColor);
        y += bH + 2;
        Text(gc, iSmall, aSub, x, y + iSmall->AscentInPixels(), tw, aSubColor);
        }
    else
        Text(gc, iBold, aName, x, top + (h - bH) / 2 + iBold->AscentInPixels(), tw, aNameColor);
    }

// "Two-way · 12 sent · 14:02", the state word at the right
void CRsDashboard::DrawFolder(CFbsBitGc& gc, const TRect& aRect, const TRsRow& aRow, TBool aSel)
    {
    TBuf<140> sub(ModeShort(aRow.iMode));
    if (aRow.iSub.Length())
        {
        sub.Append(_L(" \x00B7 "));
        sub.Append(aRow.iSub.Left(sub.MaxLength() - sub.Length()));
        }
    DrawRow(gc, aRect, ModeGlyph(aRow.iMode), ModeColor(aRow.iMode), aRow.iName, Ink(), sub,
            aRow.iState == ERsResFail ? Red() : Muted(), StateWord(aRow.iState),
            StateColor(aRow.iState), aSel);
    if (aRow.iState == -1)
        {
        // this folder is moving now: a sweep under its text (the header has the figure)
        TInt x = aRect.iTl.iX + iTextX;
        DrawBar(gc, TRect(x, aRect.iBr.iY - 6, aRect.iBr.iX - iSide, aRect.iBr.iY - 3), Accent(),
                aSel ? Selected() : Bg(), -2);
        }
    }

// The header: the computer and how it is, or the sync now under way.
//   idle:    Pixel 7                     busy: o Folder 2 of 3 · 45%
//            o Ready · 192.168.1.23            Syncing Camera
//            (last result)                     IMG_2041.jpg
//                                              ======-------
//                                              1.2 MB of 3 MB  210 KB/s
void CRsDashboard::DrawHeader(CFbsBitGc& gc, TInt& aY)
    {
    TSize s = Size();
    TBool busy = iKind == ERsCardBusy;
    TBool sel = iFocus == 0;
    TInt sH = iSmall->HeightInPixels();
    TInt gH = iBig->HeightInPixels();
    TInt dot = Max(6, sH * 2 / 5);      // dot diameter
    TBool ring = busy && iRingTotal > 0;
    // height first, so the selected background can go down before the text
    TInt h = iVPad + 2 + gH + 4 + sH;
    if (ring)
        h += sH + 4;
    if (iProgress != -1)
        h += 8 + 4;
    if (iLine3.Length())
        h += 4 + sH;
    h += iVPad + 2;
    TRect box(0, aY, s.iWidth, aY + h);
    TRgb under = sel ? Selected() : Bg();
    if (sel)
        {
        gc.SetPenStyle(CGraphicsContext::ENullPen);
        gc.SetBrushStyle(CGraphicsContext::ESolidBrush);
        gc.SetBrushColor(Selected());
        gc.DrawRect(box);
        gc.SetBrushColor(Accent());
        gc.DrawRect(TRect(0, box.iTl.iY, KBarWidth, box.iBr.iY));
        }
    TInt x = iSide;
    TInt tw = s.iWidth - 2 * iSide;
    TInt y = aY + iVPad + 2;
    TRgb tone = KindColor(iKind);
    if (iKind == ERsCardIdle)
        tone = Green();
    if (ring)
        {
        TInt permille = (iRingDone * 1000 + iRingMille) / iRingTotal;
        if (permille > 1000)
            permille = 1000;
        TBuf<48> all;
        if (iRingTotal > 1)
            {
            TInt cur = iRingDone + 1 > iRingTotal ? iRingTotal : iRingDone + 1;
            all.Format(_L("Folder %d of %d \x00B7 %d%%"), cur, iRingTotal, permille / 10);
            }
        else
            all.Format(_L("%d%% done"), permille / 10);
        RsDraw::Disc(gc, x * 8 + dot * 4, (y + sH / 2) * 8, dot * 4, Accent(), under);
        Text(gc, iSmall, all, x + dot + 8, y + iSmall->AscentInPixels(), tw - dot - 8, Accent());
        y += sH + 4;
        }
    Text(gc, iBig, iTitle, x, y + iBig->AscentInPixels(), tw, Ink());
    y += gH + 4;
    // the status line: dot, status word in its colour, then the address
    TInt lx = x;
    if (!busy)
        {
        RsDraw::Disc(gc, x * 8 + dot * 4, (y + sH / 2) * 8, dot * 4, tone, under);
        lx += dot + 8;
        }
    if (iStatus.Length() && !busy)
        {
        Text(gc, iSmall, iStatus, lx, y + iSmall->AscentInPixels(), x + tw - lx, tone);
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
        y += 8;
        DrawBar(gc, TRect(x, y, x + tw, y + 4), busy ? Accent() : tone, under, iProgress);
        y += 4;
        }
    if (iLine3.Length())
        {
        y += 4;
        Text(gc, iSmall, iLine3, x, y + iSmall->AscentInPixels(), tw, busy ? Muted() : Ink());
        }
    Hit(box, 0);
    aY = box.iBr.iY;
    DrawHairline(gc, aY);
    aY += 1;
    }

// First run: three step bars, what this step is for, one big button
void CRsDashboard::DrawWizard(CFbsBitGc& gc, TInt& aY)
    {
    TSize s = Size();
    TInt w = s.iWidth - 2 * iSide;
    TInt sH = iSmall->HeightInPixels();
    TInt y = aY + iVPad + 4;
    TBuf<24> st;
    st.Format(_L("Step %d of 3"), iWizard);
    Text(gc, iSmall, st, iSide, y + iSmall->AscentInPixels(), 0, Muted());
    y += sH + 6;
    TInt gap = 6;
    TInt segW = (w - 2 * gap) / 3;
    for (TInt i = 0; i < 3; i++)
        {
        TInt sx = iSide + i * (segW + gap);
        RsDraw::FillRound(gc, TRect(sx, y, sx + segW, y + 4), 2,
                          i < iWizard ? Accent() : Raised(), Bg());
        }
    y += 4 + iVPad + 6;
    Text(gc, iBig, iTitle, iSide, y + iBig->AscentInPixels(), w, Ink());
    y += iBig->HeightInPixels() + 6;
    // what to do, wrapped over up to four lines
    CArrayFixFlat<TPtrC>* lines = new CArrayFixFlat<TPtrC>(4);
    if (lines)
        {
        TRAPD(err, AknTextUtils::WrapToArrayL(iLine2, w, *iSmall, *lines));
        if (err == KErrNone)
            {
            for (TInt i = 0; i < lines->Count() && i < 4; i++)
                {
                Text(gc, iSmall, (*lines)[i], iSide, y + iSmall->AscentInPixels(), w, Muted());
                y += sH + 2;
                }
            }
        delete lines;
        }
    if (iLine3.Length())
        {
        y += 4;
        Text(gc, iSmall, iLine3, iSide, y + iSmall->AscentInPixels(), w, Muted());
        y += sH;
        }
    TInt bh = iBold->HeightInPixels() + 2 * iVPad + 4;
    TRect b(iSide, y + iVPad + 8, iSide + w, y + iVPad + 8 + bh);
    RsDraw::FillRound(gc, b, KButtonRadius, Accent(), Bg());
    TBuf<40> t(iWizBtn);
    AknTextUtils::ClipToFit(t, *iBold, b.Width() - 2 * iSide);
    TInt tw = iBold->TextWidthInPixels(t);
    Text(gc, iBold, t, b.iTl.iX + (b.Width() - tw) / 2,
         b.iTl.iY + (bh - iBold->HeightInPixels()) / 2 + iBold->AscentInPixels(), 0, OnAccent());
    Hit(TRect(TPoint(0, 0), s), 0);
    aY = b.iBr.iY;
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
    DrawHeader(gc, y);

    TInt n = iRows->Count();
    TBool busy = iKind == ERsCardBusy;
    TInt ih = ItemHeight();
    TInt bottom = s.iHeight;
    _LIT(KNone, "");
    if (busy)
        {
        // Stop, pinned at the bottom with a line over it
        TRect stop(0, bottom - ih, s.iWidth, bottom);
        DrawRow(gc, stop, RsDraw::EGlyphStop, Red(), _L("Stop"), Red(), KNone, Muted(), KNone,
                Muted(), iFocus == n + 2);
        Hit(stop, n + 2);
        bottom = stop.iTl.iY - 1;
        DrawHairline(gc, bottom);
        }
    else
        {
        TRect all(0, y, s.iWidth, y + ih);
        TBuf<32> sub;
        if (n == 1)
            sub.Copy(_L("1 folder"));
        else
            sub.Format(_L("%d folders"), n);
        DrawRow(gc, all, RsDraw::EGlyphSync, Accent(), _L("Sync all now"), Accent(), sub,
                Muted(), KNone, Muted(), iFocus == n + 2);
        Hit(all, n + 2);
        y = all.iBr.iY;
        DrawHairline(gc, y);
        y += 1;
        }

    // "FOLDERS", then the rows, scrolled by whole rows
    _LIT(KFolders, "FOLDERS");
    TInt sH = iSmall->HeightInPixels();
    y += iVPad;
    Text(gc, iSmall, KFolders, iSide, y + iSmall->AscentInPixels(), 0, Muted());
    y += sH + iVPad / 2;
    iListTop = y;
    iListBottom = bottom;
    iVisibleRows = (iListBottom - iListTop) / (ih + 1);
    if (iVisibleRows < 1)
        iVisibleRows = 1;
    KeepVisible();
    TInt items = n + 1;
    TInt py = iListTop;
    for (TInt k = iTop; k < items; k++)
        {
        if (py + ih > iListBottom)
            break;
        TRect r(0, py, s.iWidth, py + ih);
        if (k < n)
            DrawFolder(gc, r, (*iRows)[k], iFocus == k + 1);
        else
            {
            _LIT(KAdd, "Add folder");
            _LIT(KAddSub, "Pick a folder on this phone");
            DrawRow(gc, r, RsDraw::EGlyphPlus, Accent(), KAdd, Ink(), KAddSub, Muted(), KNone,
                    Muted(), iFocus == n + 1);
            }
        Hit(r, k + 1);
        py = r.iBr.iY;
        if (k < items - 1)
            DrawHairline(gc, py);
        py += 1;
        }
    // more above or below: a thin thumb at the right edge
    if (items > iVisibleRows)
        {
        TInt area = iListBottom - iListTop;
        TInt th = Max(16, area * iVisibleRows / items);
        TInt ty = iListTop + (area - th) * iTop / Max(1, items - iVisibleRows);
        RsDraw::FillRound(gc, TRect(s.iWidth - 5, ty, s.iWidth - 2, ty + th), 1, Border(), Bg());
        }
    }
