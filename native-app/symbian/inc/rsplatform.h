// RetroSync native: the Symbian side of RsPlatform (RFs, RFile, RSocket,
// RConnection, RHostResolver). One instance per thread: the UI thread uses
// it for config files and the log, the worker thread for the sync itself.
#ifndef RSPLATFORM_H
#define RSPLATFORM_H

#include <e32base.h>
#include <f32file.h>
#include <es_sock.h>
#include <in_sock.h>
#include "rs_platform.h"

// UTF-8 <-> UTF-16 helpers (truncate silently when out is too small)
void RsToUnicode(const char* aUtf8, TDes16& aOut);
void RsToUtf8(const TDesC16& aIn, RsStr& aOut);

class CRsSymbianPlatform : public RsPlatform
    {
public:
    // aCancel: the worker's stop flag (0 in the UI thread). Network waits
    // poll it four times a second, so Stop takes effect mid-transfer.
    CRsSymbianPlatform(volatile TInt* aCancel);
    ~CRsSymbianPlatform();
    TInt Init();
    RFs& Fs() { return iFs; }

    enum { KRsMaxIaps = 6 };
    // the access points that worked before, the last used first; a sync
    // joins or starts one of them before it asks (see EnsureNet)
    void SetIaps(const TUint32* aIaps, TInt aCount);
    TUint32 iIaps[KRsMaxIaps];
    TInt iIapCount;
    TUint32 iIapUsed;          // the one this job used, 0 = none
    TBool iNoPrompt;           // a timer sync: never ask for an access point

    char Sep();
    int Stat(const char* path, rs_i64* size, rs_i64* mtime);
    int ListDir(const char* path, RsDirSink& sink);
    RsFile* Open(const char* path, int mode);
    int Remove(const char* path);
    int Rename(const char* from, const char* to);
    int MkDirs(const char* path);
    int RmDir(const char* path);
    int SetMtime(const char* path, rs_i64 mtime);
    rs_i64 Now();
    rs_i64 NowMs();
    void Stamp(RsStr& out);
    unsigned Random();
    RsSocket* Connect(const char* host, int port, int timeoutSec, RsStr& err);
    RsUdp* OpenUdp();
    int LocalNet(RsStr& addr, RsStr& mask, RsStr& gateway);
    void ResetNet();
    bool NetUp();
    void Log(const char* msg);

    // wait for aStatus at most aTimeoutMs, giving up early when the stop flag
    // is raised; KErrTimedOut means the caller must cancel the request
    TInt Wait(TRequestStatus& aStatus, TInt aTimeoutMs);
    TInt EnsureNet(RsStr& aErr);
    RSocketServ& SockServ() { return iSs; }
    RConnection& Conn() { return iConn; }
    void CloseNet();
    static TTime FromUnix(rs_i64 aSecs);
    static rs_i64 ToUnix(const TTime& aTime);

private:
    TBool ToName(const char* aPath, TFileName& aOut);
    RsSocket* ConnectOnce(const char* host, int port, int timeoutSec, RsStr& err, TInt& aWhy);
    TBool KnownIap(TUint32 aId) const;
    TBool OnWlan();             // the open connection is Wi-Fi, not mobile data
    TInt ReopenConn();
    TInt iNetFailed;           // EnsureNet gave up in this job: do not ask again
    RsStr iNetErr;
    void OpenLog();
    RFs iFs;
    RTimer iTimer;
    RSocketServ iSs;
    RConnection iConn;
    TBool iFsOpen;
    TBool iTimerOpen;
    TBool iSsOpen;
    TBool iConnOpen;
    volatile TInt* iCancel;
    RFile iLog;
    TBool iLogOpen;
    TBool iLogTried;
    };

#endif
