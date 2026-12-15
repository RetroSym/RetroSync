// RetroSync native: RsPlatform on Symbian S60 3rd Edition (9.2 / 9.3).
#include "rsplatform.h"

#include <utf.h>
#include <e32math.h>
#include <commdbconnpref.h>
#include <es_enum.h>
#include "rs_engine.h"

static const TInt KSlice = 250000;          // 0.25 s between stop-flag checks

void RsToUnicode(const char* aUtf8, TDes16& aOut)
    {
    aOut.Zero();
    TPtrC8 p((const TUint8*)aUtf8, rs_strlen(aUtf8));
    if (CnvUtfConverter::ConvertToUnicodeFromUtf8(aOut, p) < 0)
        aOut.Copy(p.Left(aOut.MaxLength()));
    }

void RsToUtf8(const TDesC16& aIn, RsStr& aOut)
    {
    aOut.Clear();
    TBuf8<192> buf;
    TInt pos = 0;
    // in pieces, so long texts (log, file lists) need no big stack buffer
    while (pos < aIn.Length())
        {
        TInt n = aIn.Length() - pos;
        if (n > 60)
            n = 60;
        buf.Zero();
        CnvUtfConverter::ConvertFromUnicodeToUtf8(buf, aIn.Mid(pos, n));
        aOut.Add((const char*)buf.Ptr(), buf.Length());
        pos += n;
        }
    }

// --------------------------------------------------------------------------
// files

class CRsFile : public RsFile
    {
public:
    RFile iFile;
    ~CRsFile() { iFile.Close(); }
    int Read(void* buf, int n)
        {
        TPtr8 p((TUint8*)buf, 0, n);
        if (iFile.Read(p) != KErrNone)
            return -1;
        return p.Length();
        }
    int Write(const void* buf, int n)
        {
        TPtrC8 p((const TUint8*)buf, n);
        return iFile.Write(p) == KErrNone ? 0 : -1;
        }
    int Seek(rs_i64 off)
        {
        TInt pos = (TInt)off;
        return iFile.Seek(ESeekStart, pos) == KErrNone ? 0 : -1;
        }
    rs_i64 Size()
        {
        TInt s = 0;
        return iFile.Size(s) == KErrNone ? (rs_i64)s : -1;
        }
    };

// --------------------------------------------------------------------------
// sockets

class CRsSocket : public RsSocket
    {
public:
    CRsSocket(CRsSymbianPlatform& aPlat) : iPlat(aPlat), iOpen(EFalse) {}
    ~CRsSocket()
        {
        if (iOpen)
            iSock.Close();
        }
    int Send(const void* buf, int n)
        {
        TPtrC8 p((const TUint8*)buf, n);
        TRequestStatus st;
        iSock.Send(p, 0, st);
        TInt r = iPlat.Wait(st, 60000);
        if (r == KErrTimedOut && st == KRequestPending)
            {
            iSock.CancelSend();
            User::WaitForRequest(st);
            return -1;
            }
        return r == KErrNone ? 0 : -1;
        }
    int Recv(void* buf, int max)
        {
        TPtr8 p((TUint8*)buf, 0, max);
        TSockXfrLength len;
        TRequestStatus st;
        iSock.RecvOneOrMore(p, 0, st, len);
        TInt r = iPlat.Wait(st, 60000);
        if (r == KErrTimedOut && st == KRequestPending)
            {
            iSock.CancelRecv();
            User::WaitForRequest(st);
            return -1;
            }
        if (r == KErrEof)
            return p.Length() > 0 ? p.Length() : 0;
        if (r != KErrNone)
            return -1;
        return p.Length();
        }
    CRsSymbianPlatform& iPlat;
    RSocket iSock;
    TBool iOpen;
    };

class CRsUdp : public RsUdp
    {
public:
    CRsUdp(CRsSymbianPlatform& aPlat) : iPlat(aPlat), iOpen(EFalse) {}
    ~CRsUdp()
        {
        if (iOpen)
            iSock.Close();
        }
    int SendTo(const char* host, int port, const void* buf, int n)
        {
        TBuf<64> h;
        RsToUnicode(host, h);
        TInetAddr a;
        if (a.Input(h) != KErrNone)
            return -1;
        a.SetPort(port);
        TPtrC8 p((const TUint8*)buf, n);
        TRequestStatus st;
        iSock.SendTo(p, a, 0, st);
        TInt r = iPlat.Wait(st, 5000);
        if (r == KErrTimedOut && st == KRequestPending)
            {
            iSock.CancelSend();
            User::WaitForRequest(st);
            }
        return r == KErrNone ? 0 : -1;
        }
    int RecvFrom(void* buf, int max, int timeoutMs, RsStr& fromHost)
        {
        TPtr8 p((TUint8*)buf, 0, max);
        TInetAddr from;
        TRequestStatus st;
        iSock.RecvFrom(p, from, 0, st);
        TInt r = iPlat.Wait(st, timeoutMs);
        if (r == KErrTimedOut && st == KRequestPending)
            {
            iSock.CancelRecv();
            User::WaitForRequest(st);
            return 0;
            }
        if (r != KErrNone)
            return -1;
        TBuf<64> h;
        from.Output(h);
        RsToUtf8(h, fromHost);
        return p.Length();
        }
    CRsSymbianPlatform& iPlat;
    RSocket iSock;
    TBool iOpen;
    };

// --------------------------------------------------------------------------
// platform

CRsSymbianPlatform::CRsSymbianPlatform(volatile TInt* aCancel)
    : iIapCount(0), iIapUsed(0), iNoPrompt(EFalse), iNetFailed(KErrNone), iFsOpen(EFalse), iTimerOpen(EFalse), iSsOpen(EFalse), iConnOpen(EFalse),
      iCancel(aCancel), iLogOpen(EFalse), iLogTried(EFalse)
    {
    }

CRsSymbianPlatform::~CRsSymbianPlatform()
    {
    CloseNet();
    if (iLogOpen)
        iLog.Close();
    if (iTimerOpen)
        iTimer.Close();
    if (iFsOpen)
        iFs.Close();
    }

TInt CRsSymbianPlatform::Init()
    {
    TInt r = iFs.Connect();
    if (r != KErrNone)
        return r;
    iFsOpen = ETrue;
    r = iTimer.CreateLocal();
    if (r != KErrNone)
        return r;
    iTimerOpen = ETrue;
    return KErrNone;
    }

TBool CRsSymbianPlatform::ToName(const char* aPath, TFileName& aOut)
    {
    aOut.Zero();
    TPtrC8 p((const TUint8*)aPath, rs_strlen(aPath));
    if (p.Length() > 3 * KMaxFileName)
        return EFalse;
    return CnvUtfConverter::ConvertToUnicodeFromUtf8(aOut, p) == 0;
    }

TTime CRsSymbianPlatform::FromUnix(rs_i64 aSecs)
    {
    TTime epoch(TDateTime(1970, EJanuary, 0, 0, 0, 0, 0));
    return epoch + TTimeIntervalMicroSeconds((TInt64)aSecs * 1000000);
    }

rs_i64 CRsSymbianPlatform::ToUnix(const TTime& aTime)
    {
    TTime epoch(TDateTime(1970, EJanuary, 0, 0, 0, 0, 0));
    return (rs_i64)(aTime.MicroSecondsFrom(epoch).Int64() / 1000000);
    }

char CRsSymbianPlatform::Sep()
    {
    return '\\';
    }

int CRsSymbianPlatform::Stat(const char* path, rs_i64* size, rs_i64* mtime)
    {
    TFileName n;
    if (!ToName(path, n) || n.Length() == 0)
        return RS_NONE;
    while (n.Length() > 3 && n[n.Length() - 1] == '\\')
        n.SetLength(n.Length() - 1);
    if (n.Length() <= 3 && n.Length() >= 2 && n[1] == ':')
        {
        TInt drive;
        if (RFs::CharToDrive(n[0], drive) != KErrNone)
            return RS_NONE;
        TVolumeInfo vi;
        return iFs.Volume(vi, drive) == KErrNone ? RS_DIR : RS_NONE;
        }
    TEntry e;
    if (iFs.Entry(n, e) != KErrNone)
        return RS_NONE;
    if (size)
        *size = (rs_i64)e.iSize;
    if (mtime)
        *mtime = ToUnix(e.iModified);
    return e.IsDir() ? RS_DIR : RS_FILE;
    }

int CRsSymbianPlatform::ListDir(const char* path, RsDirSink& sink)
    {
    TFileName n;
    if (!ToName(path, n))
        return -1;
    if (n.Length() == 0 || n[n.Length() - 1] != '\\')
        {
        if (n.Length() >= KMaxFileName)
            return -1;
        n.Append('\\');
        }
    CDir* dir = 0;
    // one call returns names, sizes, dates and the directory flag: no stat
    // per file, which is what makes scanning a big Images folder quick
    if (iFs.GetDir(n, KEntryAttMaskSupported, ESortNone, dir) != KErrNone || !dir)
        return -1;
    RsStr name;
    for (TInt i = 0; i < dir->Count(); i++)
        {
        const TEntry& e = (*dir)[i];
        RsToUtf8(e.iName, name);
        sink.Entry(name.c(), e.IsDir() ? true : false, (rs_i64)e.iSize, ToUnix(e.iModified));
        }
    delete dir;
    return 0;
    }

RsFile* CRsSymbianPlatform::Open(const char* path, int mode)
    {
    TFileName n;
    if (!ToName(path, n))
        return 0;
    CRsFile* f = new CRsFile;
    if (!f)
        return 0;
    TInt r;
    if (mode == RS_READ)
        r = f->iFile.Open(iFs, n, EFileRead | EFileShareReadersOnly);
    else if (mode == RS_WRITE)
        r = f->iFile.Replace(iFs, n, EFileWrite | EFileShareExclusive);
    else
        {
        r = f->iFile.Open(iFs, n, EFileWrite | EFileShareExclusive);
        if (r == KErrNotFound)
            r = f->iFile.Create(iFs, n, EFileWrite | EFileShareExclusive);
        if (r == KErrNone)
            {
            TInt pos = 0;
            r = f->iFile.Seek(ESeekEnd, pos);
            }
        }
    if (r != KErrNone)
        {
        // RFile::Close on a handle that never opened is harmless
        delete f;
        return 0;
        }
    return f;
    }

int CRsSymbianPlatform::Remove(const char* path)
    {
    TFileName n;
    if (!ToName(path, n))
        return -1;
    return iFs.Delete(n) == KErrNone ? 0 : -1;
    }

int CRsSymbianPlatform::Rename(const char* from, const char* to)
    {
    TFileName a, b;
    if (!ToName(from, a) || !ToName(to, b))
        return -1;
    return iFs.Rename(a, b) == KErrNone ? 0 : -1;
    }

int CRsSymbianPlatform::MkDirs(const char* path)
    {
    TFileName n;
    if (!ToName(path, n))
        return -1;
    if (n.Length() == 0 || n[n.Length() - 1] != '\\')
        {
        if (n.Length() >= KMaxFileName)
            return -1;
        n.Append('\\');
        }
    TInt r = iFs.MkDirAll(n);
    return (r == KErrNone || r == KErrAlreadyExists) ? 0 : -1;
    }

int CRsSymbianPlatform::RmDir(const char* path)
    {
    TFileName n;
    if (!ToName(path, n))
        return -1;
    if (n.Length() == 0 || n[n.Length() - 1] != '\\')
        {
        if (n.Length() >= KMaxFileName)
            return -1;
        n.Append('\\');
        }
    return iFs.RmDir(n) == KErrNone ? 0 : -1;
    }

int CRsSymbianPlatform::SetMtime(const char* path, rs_i64 mtime)
    {
    TFileName n;
    if (!ToName(path, n))
        return -1;
    // file times are UTC on Symbian 9, like the Unix times on the wire
    return iFs.SetModified(n, FromUnix(mtime)) == KErrNone ? 0 : -1;
    }

rs_i64 CRsSymbianPlatform::Now()
    {
    TTime t;
    t.UniversalTime();
    return ToUnix(t);
    }

rs_i64 CRsSymbianPlatform::NowMs()
    {
    TTime t;
    t.UniversalTime();
    return (rs_i64)(t.Int64() / 1000);
    }

static void add2(RsStr& s, TInt v)
    {
    s.AddC((char)('0' + (v / 10) % 10));
    s.AddC((char)('0' + v % 10));
    }

void CRsSymbianPlatform::Stamp(RsStr& out)
    {
    TTime t;
    t.HomeTime();
    TDateTime d = t.DateTime();
    out.Clear();
    out.AddInt(d.Year());
    add2(out, d.Month() + 1);
    add2(out, d.Day() + 1);
    out.AddC('-');
    add2(out, d.Hour());
    add2(out, d.Minute());
    add2(out, d.Second());
    }

unsigned CRsSymbianPlatform::Random()
    {
    return (unsigned)Math::Random();
    }

TInt CRsSymbianPlatform::Wait(TRequestStatus& aStatus, TInt aTimeoutMs)
    {
    TInt waited = 0;
    for (;;)
        {
        if (aStatus != KRequestPending)
            return aStatus.Int();
        TRequestStatus ts;
        iTimer.After(ts, KSlice);
        User::WaitForRequest(aStatus, ts);
        if (ts == KRequestPending)
            {
            iTimer.Cancel();
            User::WaitForRequest(ts);
            }
        if (aStatus != KRequestPending)
            return aStatus.Int();
        waited += KSlice / 1000;
        if ((iCancel && *iCancel) || waited >= aTimeoutMs)
            return KErrTimedOut;
        }
    }

void CRsSymbianPlatform::CloseNet()
    {
    if (iConnOpen)
        {
        iConn.Close();
        iConnOpen = EFalse;
        }
    if (iSsOpen)
        {
        iSs.Close();
        iSsOpen = EFalse;
        }
    }

void CRsSymbianPlatform::ResetNet()
    {
    // the Wi-Fi dropped or changed: the next Connect() starts afresh
    CloseNet();
    iNetFailed = KErrNone;
    iNetErr.Clear();
    }

bool CRsSymbianPlatform::NetUp()
    {
    return iConnOpen != EFalse;
    }

void CRsSymbianPlatform::SetIaps(const TUint32* aIaps, TInt aCount)
    {
    iIapCount = 0;
    for (TInt i = 0; i < aCount && iIapCount < KRsMaxIaps; i++)
        {
        if (aIaps[i])
            iIaps[iIapCount++] = aIaps[i];
        }
    }

TBool CRsSymbianPlatform::KnownIap(TUint32 aId) const
    {
    for (TInt i = 0; i < iIapCount; i++)
        {
        if (iIaps[i] == aId)
            return ETrue;
        }
    return EFalse;
    }

TBool CRsSymbianPlatform::OnWlan()
    {
    // the access point's service table: LANService is WLAN (and Ethernet),
    // OutgoingGPRS is mobile data. When it cannot be read, take it.
    TBuf<64> type;
    _LIT(KType, "IAP\\IAPServiceType");
    if (iConn.GetDesSetting(KType, type) != KErrNone)
        return ETrue;
    _LIT(KLan, "LANService");
    return type.CompareF(KLan) == 0;
    }

TInt CRsSymbianPlatform::ReopenConn()
    {
    iConn.Close();
    TInt r = iConn.Open(iSs);
    iConnOpen = r == KErrNone;
    return r;
    }

TInt CRsSymbianPlatform::EnsureNet(RsStr& aErr)
    {
    if (iConnOpen)
        return KErrNone;
    if (iNetFailed != KErrNone)
        {
        // no Wi-Fi this time (none in range, or the person said no): the
        // other folders of this sync do not ask again
        aErr = iNetErr;
        return iNetFailed;
        }
    TInt r;
    if (!iSsOpen)
        {
        r = iSs.Connect();
        if (r != KErrNone)
            {
            aErr = "no network service";
            return r;
            }
        iSsOpen = ETrue;
        }
    r = iConn.Open(iSs);
    if (r != KErrNone)
        {
        aErr = "no network service";
        return r;
        }
    iConnOpen = ETrue;
    r = KErrNotFound;
    RsStr how;
    // 1. a connection the phone has up already: first a Wi-Fi this app used
    //    before, then any other Wi-Fi (the 808 joined the Android phone's
    //    hotspot, or a new network, in its own Wi-Fi settings). Starting a
    //    saved access point instead would drop the Wi-Fi the person just
    //    chose for an old one that is not in range. Mobile data never
    //    counts: the Android phone is never reachable over it.
    TUint count = 0;
    if (iConn.EnumerateConnections(count) == KErrNone)
        {
        for (TInt pass = 0; pass < 2 && r != KErrNone; pass++)
            {
            for (TUint i = 1; i <= count && r != KErrNone; i++)
                {
                TConnectionInfoBuf info;
                if (iConn.GetConnectionInfo(i, info) != KErrNone)
                    continue;
                if ((pass == 0) != (KnownIap(info().iIapId) != EFalse))
                    continue;
                r = iConn.Attach(info, RConnection::EAttachTypeNormal);
                if (r == KErrNone && !OnWlan())
                    {
                    RsStr m("access point ");
                    m.AddInt(info().iIapId).Add(" is up but is not Wi-Fi, not used");
                    Log(m.c());
                    r = KErrNotFound;
                    }
                if (r == KErrNone)
                    {
                    how = pass == 0 ? "joined the running connection, access point "
                                    : "joined the phone's current Wi-Fi, access point ";
                    how.AddInt(info().iIapId);
                    }
                else if (ReopenConn() != KErrNone)
                    {
                    aErr = "no network service";
                    return KErrGeneral;
                    }
                else
                    {
                    // a fresh handle has no list yet: take it again
                    r = KErrNotFound;
                    if (iConn.EnumerateConnections(count) != KErrNone)
                        count = 0;
                    }
                }
            }
        }
    // 2. every access point that worked before, the last used first, without
    //    asking (home Wi-Fi, the Android phone's hotspot, the office ...)
    for (TInt i = 0; i < iIapCount && r != KErrNone; i++)
        {
        if (iCancel && *iCancel)
            break;
        TCommDbConnPref pref;
        pref.SetIapId(iIaps[i]);
        pref.SetDialogPreference(ECommDbDialogPrefDoNotPrompt);
        r = iConn.Start(pref);
        if (r == KErrNone)
            {
            how = "started access point ";
            how.AddInt(iIaps[i]);
            }
        else
            {
            RsStr m("access point ");
            m.AddInt(iIaps[i]).Add(" not available (").AddInt(r).Add(")");
            Log(m.c());
            if (ReopenConn() != KErrNone)
                {
                aErr = "no network service";
                return KErrGeneral;
                }
            r = KErrNotFound;
            }
        }
    // 3. ask: a new Wi-Fi, or a hotspot this app has not used yet. A sync
    //    started by the timer does not ask (nobody may be looking).
    if (r != KErrNone && !iNoPrompt && !(iCancel && *iCancel))
        {
        TCommDbConnPref pref;
        pref.SetDialogPreference(ECommDbDialogPrefPrompt);
        r = iConn.Start(pref);
        if (r == KErrNone)
            how = "access point chosen";
        }
    if (r != KErrNone)
        {
        iConn.Close();
        iConnOpen = EFalse;
        if (r == KErrCancel)
            aErr = "no access point chosen";
        else if (iNoPrompt)
            aErr = "none of the saved Wi-Fi networks is in range";
        else
            {
            aErr = "no Wi-Fi connection, error ";
            aErr.AddInt(r);
            }
        iNetFailed = r;
        iNetErr = aErr;
        return r;
        }
    TUint32 id = 0;
    _LIT(KIapId, "IAP\\Id");
    if (iConn.GetIntSetting(KIapId, id) == KErrNone && id)
        iIapUsed = id;
    how.Add(" (IAP ").AddInt(iIapUsed).AddC(')');
    Log(how.c());
    return KErrNone;
    }

int CRsSymbianPlatform::LocalNet(RsStr& addr, RsStr& mask, RsStr& gateway)
    {
    addr.Clear();
    mask.Clear();
    gateway.Clear();
    RsStr err;
    if (EnsureNet(err) != KErrNone)
        return -1;
    RSocket s;
    if (s.Open(iSs, KAfInet, KSockDatagram, KProtocolInetUdp, iConn) != KErrNone)
        return -1;
    TInt best = -1;
    if (s.SetOpt(KSoInetEnumInterfaces, KSolInetIfCtrl) == KErrNone)
        {
        TPckgBuf<TSoInetInterfaceInfo> info;
        while (s.GetOpt(KSoInetNextInterface, KSolInetIfCtrl, info) == KErrNone)
            {
            if (info().iState != EIfUp)
                continue;
            TInetAddr a = info().iAddress;
            if (a.IsV4Mapped())
                a.ConvertToV4();
            if (a.Family() != KAfInet)
                continue;
            TUint32 v = a.Address();
            if (!v || (v >> 24) == 127)
                continue;
            TInetAddr m = info().iNetMask;
            if (m.IsV4Mapped())
                m.ConvertToV4();
            TInetAddr g = info().iDefGate;
            if (g.IsV4Mapped())
                g.ConvertToV4();
            TUint32 gv = g.Family() == KAfInet ? g.Address() : 0;
            // a private address with a gateway is the Wi-Fi (or hotspot) one
            TBool priv = (v >> 24) == 10 || (v >> 20) == 0xAC1 || (v >> 16) == 0xC0A8;
            TInt score = (gv ? 2 : 0) + (priv ? 1 : 0);
            if (score <= best)
                continue;
            best = score;
            rs_ipv4_format(v, addr);
            if (m.Family() == KAfInet && m.Address())
                rs_ipv4_format(m.Address(), mask);
            else
                mask.Clear();
            if (gv)
                rs_ipv4_format(gv, gateway);
            else
                gateway.Clear();
            }
        }
    s.Close();
    if (best >= 0 && mask.Empty() && !gateway.Empty())
        {
        // the 808 often reports no netmask ("mask ?" in the log). Home
        // routers and Android hotspots hand out a /24, so when the gateway
        // is in the same /24 as this phone, take that: the network's own
        // broadcast address and the "saved address is on another network"
        // check then work too
        unsigned a = 0, g = 0;
        if (rs_ipv4_parse(addr.c(), a) && rs_ipv4_parse(gateway.c(), g) &&
            (a & 0xFFFFFF00u) == (g & 0xFFFFFF00u))
            mask = "255.255.255.0";
        }
    return best >= 0 ? 0 : -1;
    }

RsSocket* CRsSymbianPlatform::Connect(const char* host, int port, int timeoutSec, RsStr& err)
    {
    // twice at most: when the first try fails because the network itself
    // went away (Wi-Fi dropped, switched to another one), once more on a
    // fresh connection
    for (TInt attempt = 0; ; attempt++)
        {
        TInt why = KErrNone;
        RsSocket* s = ConnectOnce(host, port, timeoutSec, err, why);
        if (s || attempt > 0 || (iCancel && *iCancel))
            return s;
        if (why == KErrNone || why == KErrTimedOut || why == KErrCouldNotConnect ||
            why == KErrCancel || iNetFailed != KErrNone)
            return s;
        RsStr m("connect failed with ");
        m.AddInt(why).Add(", trying again on a new connection");
        Log(m.c());
        CloseNet();
        }
    }

RsSocket* CRsSymbianPlatform::ConnectOnce(const char* host, int port, int timeoutSec, RsStr& err,
                                          TInt& aWhy)
    {
    aWhy = KErrNone;
    if (EnsureNet(err) != KErrNone)
        return 0;
    TBuf<128> h;
    RsToUnicode(host, h);
    TInetAddr addr;
    if (addr.Input(h) != KErrNone)
        {
        RHostResolver res;
        TInt ro = res.Open(iSs, KAfInet, KProtocolInetUdp, iConn);
        if (ro != KErrNone)
            {
            err = "no name service";
            aWhy = ro;
            return 0;
            }
        TNameEntry ne;
        TRequestStatus st;
        res.GetByName(h, ne, st);
        TInt r = Wait(st, 20000);
        if (r == KErrTimedOut && st == KRequestPending)
            {
            res.Cancel();
            User::WaitForRequest(st);
            }
        res.Close();
        if (r != KErrNone)
            {
            err = "unknown host";
            return 0;
            }
        addr = TInetAddr::Cast(ne().iAddr);
        }
    addr.SetPort(port);
    CRsSocket* s = new CRsSocket(*this);
    if (!s)
        {
        err = "out of memory";
        return 0;
        }
    TInt ro = s->iSock.Open(iSs, KAfInet, KSockStream, KProtocolInetTcp, iConn);
    if (ro != KErrNone)
        {
        delete s;
        err = "no socket";
        aWhy = ro;
        return 0;
        }
    s->iOpen = ETrue;
    TRequestStatus st;
    s->iSock.Connect(addr, st);
    TInt r = Wait(st, timeoutSec * 1000);
    if (r == KErrTimedOut && st == KRequestPending)
        {
        s->iSock.CancelConnect();
        User::WaitForRequest(st);
        }
    if (r != KErrNone)
        {
        delete s;
        aWhy = r;
        if (r == KErrTimedOut)
            err = (iCancel && *iCancel) ? "stopped" : "no answer";
        else if (r == KErrCouldNotConnect)
            err = "refused, is RetroSync serving?";
        else
            {
            err = "error ";
            err.AddInt(r);
            }
        return 0;
        }
    s->iSock.SetOpt(KSoTcpNoDelay, KSolInetTcp, 1);
    return s;
    }

RsUdp* CRsSymbianPlatform::OpenUdp()
    {
    RsStr err;
    if (EnsureNet(err) != KErrNone)
        return 0;
    CRsUdp* u = new CRsUdp(*this);
    if (!u)
        return 0;
    if (u->iSock.Open(iSs, KAfInet, KSockDatagram, KProtocolInetUdp, iConn) != KErrNone)
        {
        delete u;
        return 0;
        }
    u->iOpen = ETrue;
    TInetAddr any(KInetAddrAny, 0);
    u->iSock.Bind(any);
    return u;
    }

// --------------------------------------------------------------------------
// log: E:\retrosync_log.txt (shared with the Python app), lines marked "N"

void CRsSymbianPlatform::OpenLog()
    {
    iLogTried = ETrue;
    _LIT(KLogE, "E:\\retrosync_log.txt");
    _LIT(KLogC, "C:\\Data\\retrosync_log.txt");
    const TDesC* names[2] = { &KLogE, &KLogC };
    for (TInt i = 0; i < 2; i++)
        {
        TInt r = iLog.Open(iFs, *names[i], EFileWrite | EFileShareAny);
        if (r == KErrNotFound)
            r = iLog.Create(iFs, *names[i], EFileWrite | EFileShareAny);
        if (r == KErrNone)
            {
            iLogOpen = ETrue;
            return;
            }
        }
    }

void CRsSymbianPlatform::Log(const char* msg)
    {
    if (!iLogTried)
        OpenLog();
    if (!iLogOpen)
        return;
    TTime t;
    t.HomeTime();
    TDateTime d = t.DateTime();
    RsStr line;
    add2(line, d.Hour());
    line.AddC(':');
    add2(line, d.Minute());
    line.AddC(':');
    add2(line, d.Second());
    line.Add(" N ").Add(msg).AddC('\n');
    TInt pos = 0;
    iLog.Seek(ESeekEnd, pos);
    iLog.Write(TPtrC8((const TUint8*)line.c(), line.Len()));
    }
