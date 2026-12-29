//
// tsession.h: the sessions of Terminal Services in winlogon, as the winlogon of
// Windows XP Professional has them (see tsession.c). A file of the port.
//

#ifndef _TSESSION_H_
#define _TSESSION_H_

//
// "The console" is two things. g_Console: this is session 0, the one of the start
// of the system, whose winlogon starts the services and never ends. IsActiveConsole:
// this session is the one on the monitor now, whichever number it has.
//

#define IsActiveConsole() (USER_SHARED_DATA->ActiveConsoleId == NtCurrentPeb()->SessionId)

extern HANDLE g_hTSSynchronizeEvent;
extern BOOL g_fPreReconnectAtLogon;
extern BOOL g_fConnectAborted;

VOID
TsTraceDesktop(
    PCSTR Where
    );

VOID
TsTrace(
    PCSTR Format,
    ...
    );

BOOL
TsInitialize(
    PTERMINAL pTerm
    );

BOOL
TsIsSingleSession(
    VOID
    );

BOOL
TsIsWelcomeSwitching(
    PTERMINAL pTerm
    );

BOOL
TsDesktopReady(
    PTERMINAL pTerm
    );

VOID
TsLogonBegins(
    VOID
    );

VOID
TsLogonKnown(
    VOID
    );

VOID
TsReportLock(
    PTERMINAL pTerm,
    BOOL Locked
    );

BOOL
TsSessionNotify(
    PTERMINAL pTerm,
    WPARAM wParam,
    LPARAM lParam
    );

VOID
TsWaitBeforeLogon(
    PTERMINAL pTerm
    );

int
TsSwitchUser(
    PTERMINAL pTerm
    );

int
TsLogon(
    PTERMINAL pTerm,
    PWLX_MPR_NOTIFY_INFO pMprInfo,
    HANDLE hToken,
    BOOL Transferred
    );

BOOL
TsLogonTransferred(
    PWLX_MPR_NOTIFY_INFO pMprInfo,
    HANDLE hToken,
    PSID *ppLogonSid
    );

BOOL
TsReceiveCredentials(
    PWLX_CONSOLESWITCH_CREDENTIALS_INFO_V1_0 pInfo
    );

VOID
TsAcquireLogonMutex(
    PTERMINAL pTerm
    );

VOID
TsReleaseLogonMutex(
    PTERMINAL pTerm
    );

extern BOOL g_fHelpAssistantSession;

typedef enum _TS_VISUALS {
    VisualsLogon,
    VisualsReconnect,
    VisualsDisconnect,
    VisualsLogoff,
    VisualsHelpStarts,
    VisualsHelpEnds
} TS_VISUALS;

VOID
TsLimitVisuals(
    PTERMINAL pTerm,
    TS_VISUALS When
    );

VOID
TsConnected(
    VOID
    );

VOID
TsAutoReconnect(
    VOID
    );

VOID
TsLeave(
    PTERMINAL pTerm
    );

VOID
TsHangUp(
    PTERMINAL pTerm,
    BOOL Own
    );

#endif
