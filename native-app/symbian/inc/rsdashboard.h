// RetroSync native: the main screen, a clean list (1.1). A header with the
// computer and its status, "Sync all now", then one edge-to-edge row per
// folder and "Add folder" (OK opens the folder). Drawn by hand into an
// off-screen bitmap and copied to the window, so a key press costs one small
// repaint and nothing flickers; round shapes and icons go through rsdraw.h.
#ifndef RSDASHBOARD_H
#define RSDASHBOARD_H

#include <coecntrl.h>
#include <fbs.h>
#include <bitdev.h>
#include <bitstd.h>

enum TRsCardKind { ERsCardIdle, ERsCardBusy, ERsCardOk, ERsCardWarn, ERsCardError };

class TRsRow
    {
public:
    TBuf<64> iName;
    TBuf<100> iSub;
    TInt iMode;                // RS_TWOWAY / RS_SENDONLY / RS_RECEIVEONLY
    TInt iState;               // TRsResult, or -1 while it syncs now
    };

class MRsDashObserver
    {
public:
    virtual void DashActivateL(TInt aFocus) = 0;   // 0 = card, 1.. = folder
    };

class CRsDashboard : public CCoeControl
    {
public:
    static CRsDashboard* NewL(const TRect& aRect, MRsDashObserver& aObserver);
    ~CRsDashboard();

    // aProgress: 0..1000, -1 = no bar, -2 = busy without a known size
    void SetCard(TInt aKind, const TDesC& aTitle, const TDesC& aLine2, const TDesC& aLine3,
                 TInt aProgress);
    // idle card only: the line with the dot above the computer's name (1.1)
    void SetStatus(const TDesC& aStatus);
    void SetRowsL(const CArrayFix<TRsRow>& aRows);
    TInt Focus() const { return iFocus; }
    void SetFocusIndex(TInt aFocus);
    // busy ring: aTotal folders, aPerMille 0..1000 of the whole run; 0 = no ring
    void SetRing(TInt aDone, TInt aTotal, TInt aPerMille);
    // first-run wizard: step 1..3 (0 = off) with the label of its one big button
    void SetWizard(TInt aStep, const TDesC& aButton);
    // focus indices: 0 card, 1..n folder rows, n+1 "Add folder", n+2 Sync all now / Stop
    TInt AddIndex() const { return iRows->Count() + 1; }
    TInt BarIndex() const { return iRows->Count() + 2; }
    void Tick();               // animates the busy bar while sizes are unknown
    void Refresh();            // re-render and show

    TKeyResponse OfferKeyEventL(const TKeyEvent& aKeyEvent, TEventCode aType);
    void HandleResourceChange(TInt aType);

private:
    CRsDashboard(MRsDashObserver& aObserver);
    void ConstructL(const TRect& aRect);
    void SizeChanged();
    void HandlePointerEventL(const TPointerEvent& aEvent);   // touch phones only
    TInt HitTest(const TPoint& aAt) const;     // focus index, -1 = nothing
    void Move(TInt aDir);                      // up / down in screen order
    TInt OrderPos(TInt aFocus) const;
    TInt OrderAt(TInt aPos) const;
    void Metrics();
    TInt ItemHeight() const;   // one folder row
    void KeepVisible();
    void DrawHeader(CFbsBitGc& gc, TInt& aY);
    void DrawWizard(CFbsBitGc& gc, TInt& aY);
    void DrawRow(CFbsBitGc& gc, const TRect& aRect, TInt aGlyph, TRgb aGlyphColor,
                 const TDesC& aName, TRgb aNameColor, const TDesC& aSub, TRgb aSubColor,
                 const TDesC& aWord, TRgb aWordColor, TBool aSel);
    void DrawFolder(CFbsBitGc& gc, const TRect& aRect, const TRsRow& aRow, TBool aSel);
    void DrawBar(CFbsBitGc& gc, const TRect& aBar, TRgb aColor, TRgb aUnder, TInt aProgress);
    void DrawHairline(CFbsBitGc& gc, TInt aY);
    void Hit(const TRect& aRect, TInt aFocus);
    void Draw(const TRect& aRect) const;
    void Render();
    void MakeBufferL();
    void Text(CFbsBitGc& gc, const CFont* aFont, const TDesC& aText, TInt aX, TInt aBaseline,
              TInt aMaxWidth, TRgb aColor);

    MRsDashObserver& iObserver;
    CFbsBitmap* iBmp;
    CFbsBitmapDevice* iDev;
    CFbsBitGc* iGc;
    CArrayFixFlat<TRsRow>* iRows;
    TInt iFocus;
    TInt iTop;                 // first visible list item (folders, then Add folder)
    TInt iRingDone, iRingTotal, iRingMille;
    TInt iWizard;
    TBuf<40> iWizBtn;
    TRect iHitR[40];
    TInt iHitF[40];
    TInt iHitN;
    TInt iListTop, iListBottom;
    TInt iPenHit;              // what the pen went down on
    TInt iPenY;                // where, moved along while dragging
    TBool iDragged;
    TInt iVisibleRows;
    TInt iSide, iIcon, iVPad, iTextX;   // from the screen width (Metrics)
    TInt iKind;
    TBuf<60> iStatus;
    TBuf<80> iTitle;
    TBuf<120> iLine2;
    TBuf<120> iLine3;
    TInt iProgress;
    TInt iTicks;
    const CFont* iBig;
    const CFont* iBold;
    const CFont* iSmall;
    };

#endif
