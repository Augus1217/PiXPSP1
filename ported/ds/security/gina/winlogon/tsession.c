/*++

Module Name:

    tsession.c

Abstract:

    The sessions of Terminal Services in winlogon: what winlogon answers when its
    session is disconnected and connected again, which session a logon gets, and the
    switch to another user from the Welcome screen.

    A file of the port. The winlogon of the port is that of Windows 2000, whose
    Terminal Services knew neither a console that moves between sessions nor Fast
    User Switching, and the source of XP's is not there. What is here does what the
    winlogon.exe of the XP CD does (read from the binary; clanker/docs/
    remote-desktop-map.md has the whole of it), in terms of the source of Windows 2000.

    The two designs of XP Professional (AllowMultipleTSSessions of the Winlogon key):
    1, several sessions of which one is active (Fast User Switching); 0, one session,
    into which every logon goes (the machine is in a domain, or switching is off).

--*/

#include "precomp.h"
#pragma hdrstop

#include <stdio.h>
#include <stdarg.h>
#include <ras.h>
#include <raserror.h>
#include <rasuip.h>
#include <rdfilter.h>
#include "callback.h"
#include "tsession.h"

//
// The event termsrv waits for (45 seconds) before it switches the display of a
// session that is disconnected or connected (WinStationDoReconnect). It is set
// as long as the desktop of the session may be switched.
//

HANDLE g_hReconEvent;
BOOL g_fReconEventReset;

//
// Local\WinlogonTSSynchronizeEvent of session 0: termsrv refuses to connect that
// session while it is not set, from a logon at the console until termsrv has been
// told of it (WinStationConnectWorker).
//

HANDLE g_hTSSynchronizeEvent;

//
// This session is one the helper of a Remote Assistance logs on to (as HelpAssistant),
// to look at the session of the one who asked. It has no desktop of its own to set up.
//

BOOL g_fHelpAssistantSession;

BOOL g_fDisconnectWhileLocked;
BOOL g_fConnectAborted;
BOOL g_fPreReconnectAtLogon;
HANDLE g_hWaitForReconnect;

static
VOID
TsMakePipe(
    VOID
    );

static
VOID
TsListen(
    VOID
    );

extern HANDLE g_hCredentialsPipe;

//
// (wlx.c)
//

VOID
ConsoleNotifyLogon(
    PTERMINAL pTerm,
    PWSTR UserName,
    PWSTR Domain,
    HANDLE hToken
    );

VOID
ConsoleLogonTold(
    VOID
    );

BOOL
SetPowerProfile(
    PTERMINAL pTerm
    );

int
DoScreenSaver(
    PTERMINAL pTerm,
    BOOL WkstaLocked
    );

VOID
SuspendComputer(
    BOOL bHibernate,
    BOOL bDisableWakeupEvents
    );

VOID
ShellNotifyThemeUserChange(
    PTERMINAL pTerm,
    UINT eUserLogType,
    HANDLE hToken
    );

VOID
ShellStatusHostBegin(
    PTERMINAL pTerm,
    UINT uiStartType
    );

VOID
ShellStatusHostEnd(
    PTERMINAL pTerm,
    UINT uiEndType
    );

#define MSGINA_DLG_SWITCH_FAILURE   119         // (msgina.h: the session chosen could not be connected)

#define CONFIRM_TIMEOUT             20          // seconds, of the question to the one who logs on
#define REFUSED_TIMEOUT             10          // and of the answer that the active user refused

/***************************************************************************\
*
* The trace: with SessionTrace (REG_DWORD, not 0) in the Winlogon key, what the
* sessions are told and what is decided goes to a file for each session,
* %SystemRoot%\Debug\session<N>.log. No names or passwords of users are written.
*
\***************************************************************************/

VOID
TsTrace(
    PCSTR Format,
    ...
    )
{
    static int Enabled = -1;
    HKEY hKey;
    DWORD Value;
    DWORD Size;
    DWORD Type;
    WCHAR Directory[MAX_PATH];
    WCHAR Name[MAX_PATH + 32];
    CHAR Line[400];
    HANDLE File;
    SYSTEMTIME Now;
    int Length;
    int More;
    va_list Arguments;
    DWORD Error;

    Error = GetLastError();

    if (Enabled == -1) {
        Enabled = 0;
        if (RegOpenKeyEx(HKEY_LOCAL_MACHINE, WINLOGON_KEY, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            Size = sizeof(Value);
            if (RegQueryValueEx(hKey, TEXT("SessionTrace"), NULL, &Type, (PBYTE)&Value, &Size) == ERROR_SUCCESS &&
                Type == REG_DWORD && Value != 0) {
                Enabled = 1;
            }

            RegCloseKey(hKey);
        }
    }

    if (Enabled == 1 && GetWindowsDirectoryW(Directory, MAX_PATH) != 0) {
        GetLocalTime(&Now);
        Length = _snprintf(Line, sizeof(Line) - 3, "%02d:%02d:%02d.%03d %4lx ",
                           Now.wHour, Now.wMinute, Now.wSecond, Now.wMilliseconds, GetCurrentThreadId());
        va_start(Arguments, Format);
        More = _vsnprintf(Line + Length, sizeof(Line) - 3 - Length, Format, Arguments);
        va_end(Arguments);
        Length = (More < 0) ? (int)(sizeof(Line) - 3) : Length + More;
        Line[Length++] = '\r';
        Line[Length++] = '\n';

        wsprintfW(Name, L"%s\\Debug\\session%lu.log", Directory, g_SessionId);
        File = CreateFileW(Name, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (File != INVALID_HANDLE_VALUE) {
            SetFilePointer(File, 0, NULL, FILE_END);
            WriteFile(File, Line, Length, &Size, NULL);
            CloseHandle(File);
        }
    }

    SetLastError(Error);
}

/***************************************************************************\
*
* The objects, and the questions about the design
*
\***************************************************************************/

BOOL
TsInitialize(
    PTERMINAL pTerm
    )

/*++

Routine Description:

    Opens or makes the events of the session. termsrv makes the event of a session
    other than 0 before it starts the session's winlogon; for session 0 there is no
    termsrv yet.

--*/

{
    WCHAR Name[64];
    UNICODE_STRING EventName;
    OBJECT_ATTRIBUTES Attributes;
    NTSTATUS Status;

    pTerm->SavedScreenSaverTimeout = -1;
    if (!g_IsTerminalServer) {
        return TRUE;
    }

    if (g_Console) {
        wcscpy(Name, L"\\BaseNamedObjects\\ReconEvent");
    } else {
        wsprintfW(Name, L"\\Sessions\\%d\\BaseNamedObjects\\ReconEvent", g_SessionId);
    }

    RtlInitUnicodeString(&EventName, Name);
    InitializeObjectAttributes(&Attributes, &EventName, OBJ_CASE_INSENSITIVE | OBJ_OPENIF, NULL, NULL);
    Status = NtCreateEvent(&g_hReconEvent, EVENT_ALL_ACCESS, &Attributes, NotificationEvent, TRUE);
    if (!NT_SUCCESS(Status)) {
        g_hReconEvent = NULL;
        TsTrace("ReconEvent: %lx", Status);
        return FALSE;
    }

    if (g_Console) {
        TsMakePipe();
    }

    TsTrace("winlogon of session %lu, console %lu", g_SessionId, USER_SHARED_DATA->ActiveConsoleId);
    return TRUE;
}

BOOL
TsIsSingleSession(
    VOID
    )

/*++

Return Value:

    TRUE for the design with one session: AllowMultipleTSSessions is there and 0.

--*/

{
    HKEY hKey;
    DWORD Value = 1;
    DWORD Size;
    DWORD Type;

    if (RegOpenKeyEx(HKEY_LOCAL_MACHINE, WINLOGON_KEY, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        Size = sizeof(Value);
        if (RegQueryValueEx(hKey, TEXT("AllowMultipleTSSessions"), NULL, &Type, (PBYTE)&Value, &Size) != ERROR_SUCCESS) {
            Value = 1;
        }

        RegCloseKey(hKey);
    }

    return (Value == 0);
}

BOOL
TsIsWelcomeSwitching(
    PTERMINAL pTerm
    )

/*++

Return Value:

    TRUE if users are switched at the Welcome screen: the friendly logon and several
    sessions, and the GINA of XP.

--*/

{
    return (pTerm->Gina.pShellIsFriendlyUIActive != NULL &&
            pTerm->Gina.pShellIsMultipleUsersEnabled != NULL &&
            pTerm->Gina.pShellReturnToWelcome != NULL &&
            pTerm->Gina.pShellIsFriendlyUIActive() &&
            pTerm->Gina.pShellIsMultipleUsersEnabled());
}

VOID
TsAcquireLogonMutex(
    PTERMINAL pTerm
    )
{
    if (pTerm->Gina.pShellAcquireLogonMutex != NULL) {
        pTerm->Gina.pShellAcquireLogonMutex();
    }
}

VOID
TsReleaseLogonMutex(
    PTERMINAL pTerm
    )
{
    if (pTerm->Gina.pShellReleaseLogonMutex != NULL) {
        pTerm->Gina.pShellReleaseLogonMutex(FALSE);
    }
}

/***************************************************************************\
*
* The two events
*
\***************************************************************************/

VOID
TsDesktopBusy(
    VOID
    )

/*++

Routine Description:

    The lock dialog, the screen saver or the logon dialog has to go before the
    display of the session is switched: termsrv waits from here until TsDesktopReady.

--*/

{
    if (g_hReconEvent != NULL) {
        ResetEvent(g_hReconEvent);
        g_fReconEventReset = TRUE;
    }
}

BOOL
TsDesktopReady(
    PTERMINAL pTerm
    )

/*++

Return Value:

    TRUE if termsrv waited for it.

--*/

{
    if (!pTerm->fDisconnected || !g_fReconEventReset) {
        return FALSE;
    }

    g_fReconEventReset = FALSE;
    SetEvent(g_hReconEvent);
    TsTrace("desktop ready for the switch");
    return TRUE;
}

VOID
TsLogonBegins(
    VOID
    )
{
    if (g_hTSSynchronizeEvent != NULL) {
        ResetEvent(g_hTSSynchronizeEvent);
    }
}

VOID
TsLogonKnown(
    VOID
    )
{
    if (g_hTSSynchronizeEvent != NULL) {
        SetEvent(g_hTSSynchronizeEvent);
    }
}

VOID
TsReportLock(
    PTERMINAL pTerm,
    BOOL Locked
    )

/*++

Routine Description:

    Tells termsrv and the notify packages that the session is locked or not.
    termsrv answers others with it (a locked session may be disconnected without a
    question), and a session that was locked is not opened by the client that
    reconnects of itself after a broken line: not even when the disconnection ended
    the lock dialog.

--*/

{
    ULONG State = (Locked ? 1 : 0);
    BOOLEAN DisallowAutoReconnect;

    TsTrace("locked: %lu", State);

    if (g_IsTerminalServer) {
        WinStationSetInformationW(SERVERNAME_CURRENT, LOGONID_CURRENT, WinStationLockedState, &State, sizeof(State));
    }

    WlWalkNotifyList(pTerm, Locked ? WL_NOTIFY_LOCK : WL_NOTIFY_UNLOCK);

    if (g_IsTerminalServer && !IsActiveConsole()) {
        if (!Locked && g_fDisconnectWhileLocked) {
            g_fDisconnectWhileLocked = FALSE;
        } else {
            DisallowAutoReconnect = (BOOLEAN) State;
            WinStationSetInformationW(SERVERNAME_CURRENT, LOGONID_CURRENT, WinStationDisallowAutoReconnect,
                                      &DisallowAutoReconnect, sizeof(DisallowAutoReconnect));
        }
    }
}

//
// The desktop with the input, for the trace
//

VOID
TsTraceDesktop(
    PCSTR Where
    )
{
    WCHAR Name[64];
    DWORD Length;
    HDESK hDesk;

    hDesk = OpenInputDesktop(0, FALSE, MAXIMUM_ALLOWED);
    if (hDesk == NULL) {
        TsTrace("%s: no input desktop, %lu", Where, GetLastError());
        return;
    }

    if (GetUserObjectInformationW(hDesk, UOI_NAME, Name, sizeof(Name), &Length)) {
        TsTrace("%s: input desktop %S", Where, Name);
    }

    CloseDesktop(hDesk);
}

/***************************************************************************\
*
* RAS connections of others
*
\***************************************************************************/

static
BOOL
TsRasOfUser(
    LPRASCONNW pConnection,
    PLUID pLogonId
    )

/*++

Return Value:

    TRUE if the connection is that of the user of the session, or of the system.

--*/

{
    static const LUID System = { 0x3e7, 0 };

    return (RtlEqualLuid(&pConnection->luid, pLogonId) ||
            RtlEqualLuid(&pConnection->luid, &System));
}

static
BOOL
TsRasForAll(
    LPRASCONNW pConnection
    )
{
    return ((pConnection->dwFlags & (RASCF_AllUsers | RASCF_GlobalCreds)) ==
            (RASCF_AllUsers | RASCF_GlobalCreds));
}

VOID
TsHangUp(
    PTERMINAL pTerm,
    BOOL Own
    )

/*++

Routine Description:

    Hangs up dial-up connections: at a logoff those of the user of this session (Own),
    and when the session is given to its user those of the others. The shared
    connection stays, and so do connections made for all users with a password for all,
    which only a logoff ends, after a question (a shutdown asks nothing).
    KeepRasConnections of the Winlogon key keeps them all.

--*/

{
    typedef DWORD (APIENTRY *PRASENUM)(LPRASCONNW, LPDWORD, LPDWORD);
    typedef DWORD (APIENTRY *PRASHANGUP)(HRASCONN);
    typedef DWORD (APIENTRY *PRASSHARED)(LPRASSHARECONN);
    SC_HANDLE hScm;
    SC_HANDLE hService;
    SERVICE_STATUS ServiceStatus;
    HMODULE hRas;
    PRASENUM pfnEnum;
    PRASHANGUP pfnHangUp;
    PRASSHARED pfnShared;
    LPRASCONNW pConnections = NULL;
    RASSHARECONN Shared;
    PLUID pLogonId = &pTerm->pWinStaWinlogon->LogonId;
    WCHAR Text[MAX_STRING_BYTES * 2];
    WCHAR Format[MAX_STRING_BYTES];
    WCHAR Title[MAX_STRING_BYTES];
    BOOL Running = FALSE;
    BOOL CloseShared = TRUE;
    BOOL ForAll;
    DWORD Size;
    DWORD Count = 0;
    DWORD Asked = 0;
    DWORD Last = 0;
    DWORD i;

    if (GetProfileInt(APPLICATION_NAME, TEXT("KeepRasConnections"), 0)) {
        return;
    }

    //
    // (without the service running there are none, and asking would start it)
    //

    hScm = OpenSCManager(NULL, NULL, SC_MANAGER_CONNECT);
    if (hScm != NULL) {
        hService = OpenService(hScm, TEXT("RASMAN"), SERVICE_QUERY_STATUS);
        if (hService != NULL) {
            Running = QueryServiceStatus(hService, &ServiceStatus) &&
                      ServiceStatus.dwCurrentState == SERVICE_RUNNING;
            CloseServiceHandle(hService);
        }

        CloseServiceHandle(hScm);
    }

    if (!Running || (hRas = LoadLibraryW(L"rasapi32.dll")) == NULL) {
        return;
    }

    pfnEnum = (PRASENUM) GetProcAddress(hRas, "RasEnumConnectionsW");
    pfnHangUp = (PRASHANGUP) GetProcAddress(hRas, "RasHangUpW");
    pfnShared = (PRASSHARED) GetProcAddress(hRas, "RasQuerySharedConnection");

    Size = sizeof(RASCONNW) * 16;
    pConnections = LocalAlloc(LPTR, Size);
    if (pfnEnum != NULL && pfnHangUp != NULL && pConnections != NULL) {
        pConnections->dwSize = sizeof(RASCONNW);
        if (pfnEnum(pConnections, &Size, &Count) != ERROR_SUCCESS) {
            Count = 0;
        }

        ZeroMemory(&Shared, sizeof(Shared));
        Shared.dwSize = sizeof(Shared);
        if (Count != 0 &&
            (pfnShared == NULL || pfnShared(&Shared) != ERROR_SUCCESS || Shared.fIsLanConnection)) {
            Shared.name.szEntryName[0] = 0;
        }

        if (Own) {
            for (i = 0; i < Count; i++) {
                if (TsRasOfUser(&pConnections[i], pLogonId) &&
                    TsRasForAll(&pConnections[i]) &&
                    lstrcmpiW(pConnections[i].szDeviceType, RASDT_Vpn) != 0 &&
                    (Shared.name.szEntryName[0] == 0 ||
                     lstrcmpiW(pConnections[i].szEntryName, Shared.name.szEntryName) != 0)) {
                    Asked++;
                    Last = i;
                }
            }

            CloseShared = FALSE;
            if (Asked != 0) {
                CloseShared = TRUE;
                if ((pTerm->LogoffFlags & (EWX_SHUTDOWN | EWX_REBOOT | EWX_POWEROFF |
                                           EWX_WINLOGON_OLD_SHUTDOWN | EWX_WINLOGON_OLD_REBOOT |
                                           EWX_WINLOGON_API_SHUTDOWN | EWX_WINLOGON_OLD_POWEROFF)) == 0) {
                    LoadStringW(NULL, (Asked == 1) ? IDS_RAS_CLOSE_ONE : IDS_RAS_CLOSE_SEVERAL,
                                Format, MAX_STRING_BYTES);
                    _snwprintf(Text, MAX_STRING_BYTES * 2 - 1, Format, pConnections[Last].szEntryName);
                    Text[MAX_STRING_BYTES * 2 - 1] = 0;
                    LoadStringW(NULL, IDS_WINDOWS_MESSAGE, Title, MAX_STRING_BYTES);
                    CloseShared = (TimeoutMessageBoxlpstr(pTerm, NULL, Text, Title,
                                                          MB_YESNO | MB_ICONQUESTION | MB_SERVICE_NOTIFICATION,
                                                          CONFIRM_TIMEOUT) == IDYES);
                }
            }
        }

        for (i = 0; i < Count; i++) {
            ForAll = TsRasForAll(&pConnections[i]);
            if (TsRasOfUser(&pConnections[i], pLogonId) != Own ||
                (ForAll && (!Own || !CloseShared ||
                            lstrcmpiW(pConnections[i].szDeviceType, RASDT_Vpn) == 0)) ||
                (Shared.name.szEntryName[0] != 0 &&
                 lstrcmpiW(pConnections[i].szEntryName, Shared.name.szEntryName) == 0)) {
                continue;
            }

            pfnHangUp(pConnections[i].hrasconn);
        }
    }

    if (pConnections != NULL) {
        LocalFree(pConnections);
    }

    FreeLibrary(hRas);
}

/***************************************************************************\
*
* The notices of a session (WM_LOGONNOTIFY of the SAS window)
*
\***************************************************************************/

static
BOOL
TsOthersRun(
    VOID
    )

/*++

Return Value:

    TRUE if a process other than this one and csrss runs in the session.

--*/

{
    SYSTEM_SESSION_PROCESS_INFORMATION Request;
    PSYSTEM_PROCESS_INFORMATION pProcess;
    UNICODE_STRING Csrss;
    PBYTE pBuffer;
    ULONG Size = 32 * 1024;
    ULONG Length = 0;
    NTSTATUS Status;
    BOOL Found = FALSE;

    for (;;) {
        pBuffer = LocalAlloc(LPTR, Size);
        if (pBuffer == NULL) {
            return FALSE;
        }

        Request.SessionId = g_SessionId;
        Request.SizeOfBuf = Size;
        Request.Buffer = pBuffer;
        Status = NtQuerySystemInformation(SystemSessionProcessInformation, &Request, sizeof(Request), &Length);
        if (Status != STATUS_INFO_LENGTH_MISMATCH) {
            break;
        }

        LocalFree(pBuffer);
        Size *= 2;
    }

    if (NT_SUCCESS(Status) && Length != 0) {
        RtlInitUnicodeString(&Csrss, L"CSRSS");
        pProcess = (PSYSTEM_PROCESS_INFORMATION) pBuffer;
        for (;;) {
            if (pProcess->UniqueProcessId != UlongToHandle(GetCurrentProcessId()) &&
                !RtlPrefixUnicodeString(&Csrss, &pProcess->ImageName, TRUE)) {
                Found = TRUE;
                break;
            }

            if (pProcess->NextEntryOffset == 0) {
                break;
            }

            pProcess = (PSYSTEM_PROCESS_INFORMATION)((PBYTE)pProcess + pProcess->NextEntryOffset);
        }
    }

    LocalFree(pBuffer);
    return Found;
}

VOID
TsLeave(
    PTERMINAL pTerm
    )

/*++

Routine Description:

    The last a winlogon of a session other than 0 does: the Welcome screen goes, and
    is waited for. A process that is still there when winlogon has ended costs 30
    seconds in termsrv (WinStationTerminate sleeps that long before it looks again);
    for that time the session is "down", and a shutdown waits for it.

--*/

{
    int i;

    ShellStatusHostEnd(pTerm, HOST_END_TERMINATE);
    for (i = 0; i < 60 && TsOthersRun(); i++) {
        Sleep(50);
    }

    TsTrace("the session ends, %d", i);
}

static
VOID
TsEndProcess(
    PTERMINAL pTerm
    )

/*++

Routine Description:

    Ends the winlogon of a session nobody is logged on to. termsrv ends the session
    with it.

--*/

{
    TsTrace("nobody logged on");
    TsLeave(pTerm);
    TerminateProcess(GetCurrentProcess(), 0);
}

static
VOID
TsDisconnected(
    PTERMINAL pTerm
    )
{
    pTerm->fDisconnected = TRUE;
    TsTraceDesktop("disconnected");
    TsLimitVisuals(pTerm, VisualsDisconnect);

    //
    // No screen saver where nobody looks, neither one that runs nor another
    //

    if (pTerm->SavedScreenSaverTimeout < 0) {
        SystemParametersInfoW(SPI_GETSCREENSAVETIMEOUT, 0, &pTerm->SavedScreenSaverTimeout, 0);
    }

    SystemParametersInfoW(SPI_SETSCREENSAVETIMEOUT, 0, NULL, 0);

    if (pTerm->UserLoggedOn) {

        if (pTerm->ScreenSaverActive) {
            TsDesktopBusy();
            CADNotify(pTerm, WLX_SAS_TYPE_SCRNSVR_ACTIVITY);

        } else if (IsLocked(pTerm->WinlogonState) && !pTerm->fSwitchFailed) {

            //
            // The lock dialog goes. Who connects to the session has to log on
            // first, so it is no less closed than it was.
            //

            g_fDisconnectWhileLocked = TRUE;
            TsDesktopBusy();
            CADNotify(pTerm, WLX_SAS_TYPE_AUTHENTICATED);
        }

        pTerm->fSwitchFailed = FALSE;

    } else if (!ExitWindowsInProgress && !g_Console) {
        TsEndProcess(pTerm);
    }

    if (pTerm->Gina.pWlxDisconnectNotify != NULL) {
        pTerm->Gina.pWlxDisconnectNotify(pTerm->Gina.pGinaContext);
    }

    WlWalkNotifyList(pTerm, WL_NOTIFY_DISCONNECT);
}

static
VOID
TsReconnected(
    PTERMINAL pTerm
    )
{
    PWINSTATIONINFORMATIONW pInformation;
    ULONG Length;

    //
    // Who reconnects has just logged on: no lock dialog for them
    //

    if (IsLocked(pTerm->WinlogonState)) {
        CADNotify(pTerm, WLX_SAS_TYPE_AUTHENTICATED);
    }

    pTerm->fDisconnected = FALSE;
    TsTraceDesktop("reconnected");

    ShellNotifyThemeUserChange(pTerm, SHELL_ULT_TSRECONNECT, NULL);

    if (pTerm->SavedScreenSaverTimeout >= 0) {
        SystemParametersInfoW(SPI_SETSCREENSAVETIMEOUT, pTerm->SavedScreenSaverTimeout, NULL, 0);
        pTerm->SavedScreenSaverTimeout = -1;
    }

    if (!g_Console && (pInformation = LocalAlloc(LPTR, sizeof(*pInformation))) != NULL) {
        if (WinStationQueryInformationW(SERVERNAME_CURRENT, LOGONID_CURRENT, WinStationInformation,
                                        pInformation, sizeof(*pInformation), &Length)) {
            SetUserEnvironmentVariable(&pTerm->pWinStaWinlogon->UserProcessData.pEnvironment,
                                       WINSTATIONNAME_VARIABLE,
                                       pInformation->WinStationName, TRUE);
        }

        LocalFree(pInformation);
    }

    if (g_hWaitForReconnect != NULL) {
        SetEvent(g_hWaitForReconnect);
    }

    if (IsActiveConsole() && pTerm->UserLoggedOn) {
        SetPowerProfile(pTerm);
    }

    if (pTerm->Gina.pWlxReconnectNotify != NULL) {
        pTerm->Gina.pWlxReconnectNotify(pTerm->Gina.pGinaContext);
    }

    WlWalkNotifyList(pTerm, WL_NOTIFY_RECONNECT);
}

static
VOID
TsLockWorkstation(
    PTERMINAL pTerm
    )

/*++

Routine Description:

    Win+L and LockWorkStation. With switching at the Welcome screen this is a switch:
    at the monitor the Welcome screen comes (msgina posts the SAS of TsSwitchUser),
    and a remote session is disconnected. Otherwise the lock dialog.

--*/

{
    HANDLE uh;
    BOOL Switched = FALSE;

    if (!pTerm->UserLoggedOn ||
        !pTerm->Gina.pWlxIsLockOk(pTerm->Gina.pGinaContext) ||
        (pTerm->WinlogonState != Winsta_LoggedOnUser && pTerm->WinlogonState != Winsta_LoggedOn_SAS)) {
        return;
    }

    if (TsIsWelcomeSwitching(pTerm) && pTerm->Gina.pShellSwitchUser != NULL) {
        uh = ImpersonateUser(&pTerm->pWinStaWinlogon->UserProcessData, NULL);
        if (uh != NULL) {
            Switched = (pTerm->Gina.pShellSwitchUser(TRUE) == ERROR_SUCCESS);
            StopImpersonating(uh);
        }

        TsTrace("lock: a switch, %d", Switched);
        if (Switched) {
            return;
        }
    }

    ShellStatusHostEnd(pTerm, HOST_END_HIDE);

    if (pTerm->ScreenSaverActive) {
        pTerm->fLockAfterScreenSaver = TRUE;
        CADNotify(pTerm, WLX_SAS_TYPE_SCRNSVR_ACTIVITY);
        return;
    }

    if (pTerm->WinlogonState == Winsta_LoggedOn_SAS) {
        CADNotify(pTerm, WLX_SAS_TYPE_TIMEOUT);
    }

    SetActiveDesktop(pTerm, Desktop_Winlogon);
    if (DoLockWksta(pTerm, FALSE) == WLX_SAS_ACTION_LOGOFF) {
        CADNotify(pTerm, WLX_SAS_TYPE_USER_LOGOFF);
    }
}

BOOL
TsSessionNotify(
    PTERMINAL pTerm,
    WPARAM wParam,
    LPARAM lParam
    )

/*++

Return Value:

    TRUE if the notice is dealt with, FALSE if the code of Windows 2000 (sas.c) goes on
    with it.

--*/

{
    switch (wParam) {

    case SESSION_RECONNECTED:
    case SESSION_DISCONNECTED:
    case SESSION_LOGOFF:
    case SESSION_PRERECONNECT:
    case SESSION_PRERECONNECTDESKTOPSWITCH:
    case LOGON_LOCKWORKSTATION:
        TsTrace("notice %lu: state %d, user %d, console %lu, disconnected %d",
                (ULONG)wParam, pTerm->WinlogonState, pTerm->UserLoggedOn,
                USER_SHARED_DATA->ActiveConsoleId, pTerm->fDisconnected);
        break;
    }

    switch (wParam) {

    case SESSION_DISCONNECTED:
        TsDisconnected(pTerm);
        return TRUE;

    case SESSION_RECONNECTED:
        TsReconnected(pTerm);
        return TRUE;

    case SESSION_LOGOFF:

        if (g_Console) {
            if (!ExitWindowsInProgress && pTerm->UserLoggedOn) {
                pTerm->LogoffFlags = EWX_FORCE;
                pTerm->fForcedLogoff = TRUE;
                CADNotify(pTerm, WLX_SAS_TYPE_USER_LOGOFF);
            }

        } else if (!ExitWindowsInProgress && !pTerm->UserLoggedOn) {
            TsEndProcess(pTerm);
        }

        return FALSE;

    case SESSION_PRERECONNECT:

        //
        // A logon is about to be handed to session 0 (one session): its logon dialog
        // goes, and it takes what comes
        //

        if (!pTerm->UserLoggedOn && g_Console && TsIsSingleSession()) {
            g_fPreReconnectAtLogon = TRUE;
            TsDesktopBusy();
            CADNotify(pTerm, WLX_SAS_TYPE_AUTHENTICATED);
        }

        return TRUE;

    case SESSION_PRERECONNECTDESKTOPSWITCH:

        if (!pTerm->fSingleSession) {
            TsHangUp(pTerm, FALSE);
        }

        TsLimitVisuals(pTerm, VisualsReconnect);
        return TRUE;

    case SESSION_HELPASSISTANTSHADOWSTART:
        TsLimitVisuals(pTerm, VisualsHelpStarts);
        return TRUE;

    case SESSION_HELPASSISTANTSHADOWFINISH:
        TsLimitVisuals(pTerm, VisualsHelpEnds);
        return TRUE;

    case SESSION_DISCONNECTPIPE:

        if (g_hCredentialsPipe != INVALID_HANDLE_VALUE) {
            DisconnectNamedPipe(g_hCredentialsPipe);
            TsListen();
        }

        return TRUE;

    case SESSION_DISABLESCRNSAVER:
        pTerm->fScreenSaverOff = TRUE;
        return TRUE;

    case SESSION_ENABLESCRNSAVER:
        pTerm->fScreenSaverOff = FALSE;
        return TRUE;

    case LOGON_INPUT_TIMEOUT:
        return ((pTerm->fDisconnected && lParam != 2) || pTerm->fScreenSaverOff || g_fHelpAssistantSession);

    case LOGON_LOCKWORKSTATION:
        TsLockWorkstation(pTerm);
        return TRUE;
    }

    return FALSE;
}

/***************************************************************************\
*
* What a client leaves out of the desktop (wallpaper, themes, animations: the
* "Experience" page), which termsrv\rdfilter puts into the user's registry for this
* session only and tells the desktop about
*
\***************************************************************************/

static
DWORD
TsPerformanceFlags(
    VOID
    )
{
    PWINSTATIONCLIENTW pClient;
    ULONG Length;
    DWORD Flags = 0;

    pClient = LocalAlloc(LPTR, sizeof(*pClient));
    if (pClient != NULL) {
        if (WinStationQueryInformationW(SERVERNAME_CURRENT, LOGONID_CURRENT, WinStationClient,
                                        pClient, sizeof(*pClient), &Length)) {
            Flags = pClient->PerformanceFlags;
        }

        LocalFree(pClient);
    }

    return Flags;
}

VOID
TsLimitVisuals(
    PTERMINAL pTerm,
    TS_VISUALS When
    )

/*++

Arguments:

    When - VisualsLogon: the user's profile is loaded, the desktop is not there yet
           VisualsReconnect: a client is connected to the session
           VisualsDisconnect, VisualsLogoff: the client has gone, or the user goes
           VisualsHelpStarts, VisualsHelpEnds: a helper looks at the session

--*/

{
    HANDLE hToken = pTerm->pWinStaWinlogon->UserProcessData.UserToken;
    HKEY hKey;
    DWORD Flags;
    DWORD Shadow;
    DWORD Size;
    DWORD Type;
    DWORD Error = 0;

    if (!g_IsTerminalServer || hToken == NULL) {
        return;
    }

    if (When == VisualsHelpStarts) {

        //
        // These also at the monitor. The limits of the machine for it, or no wallpaper,
        // no windows moved with their contents, no animations and no cursor shadow
        //

        Shadow = TS_PERF_DISABLE_WALLPAPER | TS_PERF_DISABLE_FULLWINDOWDRAG |
                 TS_PERF_DISABLE_MENUANIMATIONS | TS_PERF_DISABLE_CURSOR_SHADOW;
        if (RegOpenKeyEx(HKEY_LOCAL_MACHINE, TEXT("Software\\Microsoft\\Remote Desktop"), 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
            Size = sizeof(Flags);
            if (RegQueryValueEx(hKey, TEXT("ShadowFilter"), NULL, &Type, (PBYTE)&Flags, &Size) == ERROR_SUCCESS &&
                Type == REG_DWORD) {
                Shadow = Flags;
            }

            RegCloseKey(hKey);
        }

        Flags = TsPerformanceFlags() | Shadow;
        Error = RDFilter_ApplyRemoteFilter(hToken, Flags, FALSE, 0);
        TsTrace("a helper: visuals without %lx, %lu", Flags, Error);
        return;
    }

    if (IsActiveConsole()) {
        if (When == VisualsHelpEnds) {
            RDFilter_ClearRemoteFilter(hToken, FALSE, 0);
        }

        return;
    }

    switch (When) {

    case VisualsLogon:
        Flags = TsPerformanceFlags();
        Error = RDFilter_ApplyRemoteFilter(hToken, Flags, TRUE, RDFILTER_SKIPTHEMESREFRESH);
        TsTrace("visuals without %lx, %lu", Flags, Error);
        break;

    case VisualsReconnect:
        Flags = TsPerformanceFlags();
        if (Flags != 0) {
            Error = RDFilter_ApplyRemoteFilter(hToken, Flags, FALSE, RDFILTER_SKIPTHEMESREFRESH);
        }

        TsTrace("visuals without %lx, %lu", Flags, Error);
        break;

    case VisualsHelpEnds:
        RDFilter_ApplyRemoteFilter(hToken, TsPerformanceFlags(), FALSE, 0);
        break;

    case VisualsDisconnect:
        RDFilter_ClearRemoteFilter(hToken, FALSE, RDFILTER_SKIPTHEMESREFRESH);
        break;

    case VisualsLogoff:
        RDFilter_ClearRemoteFilter(hToken, FALSE, RDFILTER_SKIPTHEMESREFRESH | RDFILTER_SKIPUSERREFRESH |
                                                  RDFILTER_SKIPSHELLREFRESH);
        break;
    }
}

/***************************************************************************\
*
* A client that lost its connection, and a helper
*
\***************************************************************************/

VOID
TsConnected(
    VOID
    )

/*++

Routine Description:

    A client is at this session now, before anything is shown.

--*/

{
    if (g_IsTerminalServer && !g_Console && !IsActiveConsole()) {
        g_fHelpAssistantSession = WinStationIsHelpAssistantSession(SERVERNAME_CURRENT, LOGONID_CURRENT);
        if (g_fHelpAssistantSession) {
            TsTrace("the session of a helper");
        }
    }
}

VOID
TsAutoReconnect(
    VOID
    )

/*++

Routine Description:

    A client whose connection broke comes back with the secret termsrv gave it, and
    termsrv connects it to its session, without a logon. This session is then over.

--*/

{
    NTSTATUS Status;

    if (!g_IsTerminalServer || IsActiveConsole()) {
        return;
    }

    Status = (NTSTATUS)WinStationAutoReconnect(0);
    TsTrace("auto reconnect: %lx", Status);
    if (NT_SUCCESS(Status)) {
        TerminateProcess(GetCurrentProcess(), 0);
    }
}

/***************************************************************************\
*
* The logon screen of a session that is not connected
*
\***************************************************************************/

VOID
TsWaitBeforeLogon(
    PTERMINAL pTerm
    )

/*++

Routine Description:

    Session 0 after a logoff, when the monitor belongs to another session by now: it has
    no one to show a logon screen to. It gives up the logon mutex, so that the session
    at the monitor has its Welcome screen, and waits until it is connected.

--*/

{
    PWINSTATIONINFORMATIONW pInformation;
    ULONG Length;
    BOOL Disconnected = FALSE;
    WinstaState State;
    MSG Message;
    HANDLE Event;

    if (!g_IsTerminalServer || g_fHelpAssistantSession || !TsIsWelcomeSwitching(pTerm) || IsActiveConsole()) {
        return;
    }

    pInformation = LocalAlloc(LPTR, sizeof(*pInformation));
    if (pInformation != NULL) {
        Disconnected = WinStationQueryInformationW(SERVERNAME_CURRENT, LOGONID_CURRENT, WinStationInformation,
                                                   pInformation, sizeof(*pInformation), &Length) &&
                       pInformation->ConnectState == State_Disconnected;
        LocalFree(pInformation);
    }

    if (!Disconnected) {
        return;
    }

    TsTrace("disconnected: waits before the logon screen");
    State = pTerm->WinlogonState;
    ShellStatusHostEnd(pTerm, HOST_END_HIDE);

    Event = CreateEvent(NULL, FALSE, FALSE, NULL);
    if (Event != NULL) {
        g_hWaitForReconnect = Event;
        TsReleaseLogonMutex(pTerm);

        while (pTerm->WinlogonState == State &&
               MsgWaitForMultipleObjects(1, &Event, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0 + 1) {

            while (pTerm->WinlogonState == State && PeekMessage(&Message, NULL, 0, 0, PM_REMOVE)) {
                TranslateMessage(&Message);
                DispatchMessage(&Message);
            }
        }

        TsAcquireLogonMutex(pTerm);
        g_hWaitForReconnect = NULL;
        CloseHandle(Event);
    }

    TsTrace("goes on in state %d", pTerm->WinlogonState);
    if (pTerm->WinlogonState == State) {
        ShellStatusHostBegin(pTerm, HOST_START_NORMAL);
    }
}

/***************************************************************************\
*
* Switch User
*
\***************************************************************************/

int
TsSwitchUser(
    PTERMINAL pTerm
    )

/*++

Routine Description:

    The SAS of the switch (msgina posts it for Switch User and Win+L at the monitor):
    the session is locked, and the Welcome screen lies over it until somebody chose a
    user. ShellReturnToWelcome does the choosing: the same user unlocks; another with a
    session gets it connected in place of this one; another without one has the name
    and password wait for the winlogon of the new session (msgina's own pipe), and this
    session is disconnected.

Return Value:

    What the user who is logged on wants, as from WlxLoggedOnSAS.

--*/

{
    PWINDOWSTATION pWS = pTerm->pWinStaWinlogon;
    WinstaState Prior = pTerm->WinlogonState;
    BOOL Unlock = FALSE;
    DWORD Flags;
    int Result;

    TsTrace("switch user");
    TsAcquireLogonMutex(pTerm);
    SetActiveDesktop(pTerm, Desktop_Winlogon);
    LockWindowStation(pWS->hwinsta);
    pTerm->WinlogonState = Winsta_Locked_Display;
    TsReportLock(pTerm, TRUE);

    for (;;) {

        Result = (int) pTerm->Gina.pShellReturnToWelcome(Unlock);
        TsTrace("the Welcome screen: %d, SAS %lu, disconnected %d", Result, pTerm->SasType, pTerm->fDisconnected);
        Unlock = FALSE;

        if (IsSuspend(Result)) {
            SuspendComputer(Result == WLX_SAS_ACTION_SHUTDOWN_HIBERNATE,
                            Result == WLX_SAS_ACTION_SHUTDOWN_SLEEP2);
            continue;
        }

        if (Result == MSGINA_DLG_SWITCH_FAILURE) {
            pTerm->fSwitchFailed = TRUE;
            continue;
        }

        if (Result == WLX_SAS_ACTION_NONE) {

            if (pTerm->SasType == WLX_SAS_TYPE_SWITCHUSER) {
                continue;
            }

            if (pTerm->SasType == WLX_SAS_TYPE_SCRNSVR_TIMEOUT) {
                pTerm->WinlogonState = Winsta_Locked_Display;
                Result = DoScreenSaver(pTerm, TRUE);
                if (Result != WLX_SAS_ACTION_LOGOFF &&
                    Result != WLX_SAS_ACTION_FORCE_LOGOFF &&
                    !IsShutdown(Result)) {
                    continue;
                }
            }
        }

        if (Result == WLX_SAS_ACTION_LOGON) {

            if (pTerm->SasType == WLX_SAS_TYPE_AUTHENTICATED) {
                TsDesktopReady(pTerm);
            }

            TsReportLock(pTerm, FALSE);
            pTerm->WinlogonState = Prior;
            SetActiveDesktop(pTerm, Desktop_Application);
            TickleMessenger();
            Result = WLX_SAS_ACTION_NONE;
            break;
        }

        if (Result == WLX_SAS_ACTION_LOCK_WKSTA) {
            TsReportLock(pTerm, FALSE);
            pTerm->WinlogonState = Prior;
            Result = DoLockWksta(pTerm, FALSE);
            break;
        }

        switch (Result) {

        case WLX_SAS_ACTION_LOGOFF:
        case WLX_SAS_ACTION_FORCE_LOGOFF:
            Flags = EWX_LOGOFF | EWX_FORCE;
            break;

        case WLX_SAS_ACTION_SHUTDOWN:
            Flags = EWX_LOGOFF | EWX_FORCE | EWX_WINLOGON_OLD_SHUTDOWN;
            break;

        case WLX_SAS_ACTION_SHUTDOWN_REBOOT:
            Flags = EWX_LOGOFF | EWX_FORCE | EWX_WINLOGON_OLD_REBOOT;
            break;

        case WLX_SAS_ACTION_SHUTDOWN_POWER_OFF:
            Flags = EWX_LOGOFF | EWX_FORCE | EWX_WINLOGON_OLD_POWEROFF;
            break;

        default:
            Flags = 0;
            break;
        }

        if (Flags == 0) {

            //
            // Another SAS ended the dialog: it goes where it belongs
            //

            TsReportLock(pTerm, FALSE);
            pTerm->WinlogonState = Prior;
            if (pTerm->SasType != WLX_SAS_TYPE_SWITCHUSER) {
                CADNotify(pTerm, pTerm->SasType);
            }

            break;
        }

        if (InitiateLogoff(pTerm, Flags) == DLG_FAILURE) {
            Unlock = TRUE;
            continue;
        }

        TsReportLock(pTerm, FALSE);
        pTerm->WinlogonState = Prior;
        ShellStatusHostBegin(pTerm, IsShutdown(Result) ? HOST_START_SHUTDOWN : HOST_START_NORMAL);
        break;
    }

    TsReleaseLogonMutex(pTerm);
    pTerm->LastGinaRet = Result;
    TsTrace("switch user ends: %d, state %d", Result, pTerm->WinlogonState);
    return Result;
}

/***************************************************************************\
*
* Which session a logon gets
*
\***************************************************************************/

static
PTOKEN_USER
TsTokenUser(
    HANDLE hToken
    )
{
    PTOKEN_USER pUser;
    DWORD Size = 0;

    GetTokenInformation(hToken, TokenUser, NULL, 0, &Size);
    if (Size == 0 || (pUser = LocalAlloc(LPTR, Size)) == NULL) {
        return NULL;
    }

    if (!GetTokenInformation(hToken, TokenUser, pUser, Size, &Size)) {
        LocalFree(pUser);
        return NULL;
    }

    return pUser;
}

static
PTOKEN_USER
TsSessionUser(
    ULONG SessionId
    )

/*++

Return Value:

    The user of a session (to be freed), or NULL: nobody is logged on there, or termsrv
    has not been told yet.

--*/

{
    WINSTATIONUSERTOKEN Token;
    PTOKEN_USER pUser;
    ULONG Length;

    Token.ProcessId = UlongToHandle(GetCurrentProcessId());
    Token.ThreadId = UlongToHandle(GetCurrentThreadId());
    Token.UserToken = NULL;
    if (!WinStationQueryInformationW(SERVERNAME_CURRENT, SessionId, WinStationUserToken,
                                     &Token, sizeof(Token), &Length) ||
        Token.UserToken == NULL) {
        return NULL;
    }

    pUser = TsTokenUser(Token.UserToken);
    CloseHandle(Token.UserToken);
    return pUser;
}

static
BOOL
TsNextSession(
    PULONG pIndex,
    PLOGONIDW pId
    )
{
    ULONG Count = 1;
    ULONG Size = sizeof(*pId);

    return WinStationEnumerate_IndexedW(SERVERNAME_CURRENT, &Count, pId, &Size, pIndex);
}

static
BOOL
TsUserHasSession(
    PTOKEN_USER pUser
    )
{
    LOGONIDW Id;
    ULONG Index = 0;
    PTOKEN_USER pOther;
    BOOL Found = FALSE;

    while (!Found && TsNextSession(&Index, &Id)) {
        if (Id.LogonId != g_SessionId &&
            (Id.State == State_Active || Id.State == State_Disconnected) &&
            (pOther = TsSessionUser(Id.LogonId)) != NULL) {
            Found = EqualSid(pOther->User.Sid, pUser->User.Sid);
            LocalFree(pOther);
        }
    }

    return Found;
}

static
int
TsMessage(
    PTERMINAL pTerm,
    UINT TextId,
    PWSTR Domain,
    PWSTR UserName,
    UINT Type,
    TIMEOUT Timeout
    )
{
    WCHAR Format[MAX_STRING_BYTES];
    WCHAR Title[MAX_STRING_BYTES];
    WCHAR Text[MAX_STRING_BYTES * 3];

    LoadStringW(NULL, TextId, Format, MAX_STRING_BYTES);
    _snwprintf(Text, MAX_STRING_BYTES * 3 - 1, Format, Domain, UserName, UserName);
    Text[MAX_STRING_BYTES * 3 - 1] = 0;
    LoadStringW(NULL, IDS_LOGON_MESSAGE, Title, MAX_STRING_BYTES);
    return TimeoutMessageBoxlpstr(pTerm, NULL, Text, Title, Type, Timeout);
}

static
BOOL
TsMayDisconnect(
    PTERMINAL pTerm,
    PLOGONIDW pId,
    PTOKEN_USER pUser
    )

/*++

Routine Description:

    May the active session be disconnected for this logon? Nobody is asked at the
    monitor (who sits there may take it), for one's own session, and for one that is
    locked or has no user. For another user's session two are asked: the one who logs
    on, and the user of the session, whose silence of 20 seconds is a yes (termsrv
    asks that one).

--*/

{
    PWINDOWSTATION pWS = pTerm->pWinStaWinlogon;
    PWINSTATIONINFORMATIONW pInformation;
    PTOKEN_USER pOther;
    ULONG LockedState = 0;
    ULONG Length;
    BOOL Same;
    int Answer = IDYES;

    if (IsActiveConsole()) {
        return TRUE;
    }

    WinStationQueryInformationW(SERVERNAME_CURRENT, pId->LogonId, WinStationLockedState,
                                &LockedState, sizeof(LockedState), &Length);
    if (LockedState != 0) {
        return TRUE;
    }

    pOther = TsSessionUser(pId->LogonId);
    if (pOther == NULL) {
        return TRUE;
    }

    Same = EqualSid(pOther->User.Sid, pUser->User.Sid);
    LocalFree(pOther);
    if (Same) {
        return TRUE;
    }

    pInformation = LocalAlloc(LPTR, sizeof(*pInformation));
    if (pInformation == NULL) {
        return FALSE;
    }

    if (WinStationQueryInformationW(SERVERNAME_CURRENT, pId->LogonId, WinStationInformation,
                                    pInformation, sizeof(*pInformation), &Length)) {
        Answer = TsMessage(pTerm, IDS_MULTIUSER_OTHER_USER_ACTIVE,
                           pInformation->Domain, pInformation->UserName,
                           MB_YESNO | MB_DEFBUTTON2 | MB_ICONEXCLAMATION, CONFIRM_TIMEOUT);
    }

    TsTrace("session %lu of another user: the newcomer answers %d", pId->LogonId, Answer);

    if (Answer == IDYES &&
        !_WinStationFUSCanRemoteUserDisconnect(pId->LogonId, pWS->Domain, pWS->UserName)) {
        TsTrace("session %lu: its user refuses", pId->LogonId);
        TsMessage(pTerm, IDS_MULTIUSER_OTHER_USER_REFUSED,
                  pInformation->Domain, pInformation->UserName,
                  MB_OK | MB_ICONEXCLAMATION, REFUSED_TIMEOUT);
        Answer = IDNO;
    }

    LocalFree(pInformation);
    return (Answer == IDYES);
}

static
BOOL
TsSessionFits(
    ULONG SessionId,
    PWINSTATIONCLIENTW pOwnClient
    )

/*++

Routine Description:

    May the session be given to this client as to its settings? fReconnectSame of the
    session (a policy: only from the client, or the line, that started it), and no
    change to or from 16 colours, which the display drivers refuse. A session at the
    monitor has no client to ask about.

--*/

{
    PWINSTATIONCLIENTW pClient;
    PWINSTATIONCONFIGW pConfig;
    PDCONFIGW Pd;
    WINSTATIONNAMEW OwnName;
    WINSTATIONNAMEW Name;
    ULONG Length;
    BOOL Fits = TRUE;

    if (IsActiveConsole()) {
        return TRUE;
    }

    pClient = LocalAlloc(LPTR, sizeof(*pClient));
    pConfig = LocalAlloc(LPTR, sizeof(*pConfig));
    if (pClient != NULL && pConfig != NULL &&
        WinStationQueryInformationW(SERVERNAME_CURRENT, SessionId, WinStationClient,
                                    pClient, sizeof(*pClient), &Length) &&
        WinStationQueryInformationW(SERVERNAME_CURRENT, SessionId, WinStationConfiguration,
                                    pConfig, sizeof(*pConfig), &Length) &&
        WinStationQueryInformationW(SERVERNAME_CURRENT, SessionId, WinStationPd,
                                    &Pd, sizeof(Pd), &Length)) {

        if (pClient->ProtocolType == pOwnClient->ProtocolType &&
            pClient->ColorDepth != pOwnClient->ColorDepth &&
            (pClient->ColorDepth == 1 || pOwnClient->ColorDepth == 1)) {
            Fits = FALSE;
        }

        if (pConfig->User.fReconnectSame) {
            if (Pd.Create.PdFlag & PD_SINGLE_INST) {
                Fits = WinStationNameFromLogonIdW(SERVERNAME_CURRENT, LOGONID_CURRENT, OwnName) &&
                       WinStationNameFromLogonIdW(SERVERNAME_CURRENT, SessionId, Name) &&
                       lstrcmpiW(OwnName, Name) == 0;
            } else if (pClient->SerialNumber != pOwnClient->SerialNumber) {
                Fits = FALSE;
            }
        }
    }

    if (pClient != NULL) {
        LocalFree(pClient);
    }

    if (pConfig != NULL) {
        LocalFree(pConfig);
    }

    return Fits;
}

static
BOOL
TsFindSession(
    PTERMINAL pTerm,
    PTOKEN_USER pUser,
    PULONG pSessionId
    )

/*++

Routine Description:

    Goes through the sessions: the active one is disconnected, if that may be, and the
    first disconnected one of the user is the one to connect to.

Return Value:

    TRUE with the session. FALSE if there is none, or with g_fConnectAborted if the
    active one stays active: then nobody is logged on here.

--*/

{
    PWINSTATIONCLIENTW pOwnClient;
    PTOKEN_USER pOther;
    LOGONIDW Id;
    ULONG Index = 0;
    ULONG Length;
    BOOL Found = FALSE;
    BOOL Same;

    pOwnClient = LocalAlloc(LPTR, sizeof(*pOwnClient));
    if (pOwnClient == NULL) {
        return FALSE;
    }

    WinStationQueryInformationW(SERVERNAME_CURRENT, LOGONID_CURRENT, WinStationClient,
                                pOwnClient, sizeof(*pOwnClient), &Length);

    while (TsNextSession(&Index, &Id)) {

        if (Id.LogonId == g_SessionId) {
            continue;
        }

        if (Id.State == State_Active || Id.State == State_Shadow) {

            if (!TsMayDisconnect(pTerm, &Id, pUser) ||
                !WinStationDisconnect(SERVERNAME_CURRENT, Id.LogonId, TRUE)) {
                TsTrace("session %lu stays active, %lu", Id.LogonId, GetLastError());
                g_fConnectAborted = TRUE;
                break;
            }

            TsTrace("session %lu disconnected", Id.LogonId);
            Id.State = State_Disconnected;
        }

        if (Found || Id.State != State_Disconnected ||
            (pOther = TsSessionUser(Id.LogonId)) == NULL) {
            continue;
        }

        Same = EqualSid(pOther->User.Sid, pUser->User.Sid);
        LocalFree(pOther);
        if (Same && TsSessionFits(Id.LogonId, pOwnClient)) {
            *pSessionId = Id.LogonId;
            Found = TRUE;
        }
    }

    LocalFree(pOwnClient);
    return (Found && !g_fConnectAborted);
}

static
VOID
TsConnectFailed(
    PTERMINAL pTerm,
    ULONG SessionId,
    DWORD Error
    )
{
    WCHAR Format[MAX_STRING_BYTES];
    WCHAR Reason[MAX_STRING_BYTES];
    WCHAR Title[MAX_STRING_BYTES];
    WCHAR Text[MAX_STRING_BYTES * 3];

    LoadStringW(NULL, IDS_MULTIUSER_CONNECT_FAILED_NO_SESSION, Format, MAX_STRING_BYTES);
    Reason[0] = 0;
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                   NULL, Error, 0, Reason, MAX_STRING_BYTES, NULL);
    _snwprintf(Text, MAX_STRING_BYTES * 3 - 1, Format,
               pTerm->pWinStaWinlogon->UserName, SessionId, Reason);
    Text[MAX_STRING_BYTES * 3 - 1] = 0;
    LoadStringW(NULL, IDS_MULTIUSER_CONNECT_FAILED, Title, MAX_STRING_BYTES);
    TimeoutMessageBoxlpstr(pTerm, NULL, Text, Title, MB_OK | MB_ICONEXCLAMATION, CONFIRM_TIMEOUT);
}

static
int
TsConnectToSession(
    PTERMINAL pTerm,
    HANDLE hToken
    )

/*++

Return Value:

    WLX_SAS_ACTION_LOGON        no session of the user's: this one is theirs
    WLX_SAS_ACTION_RECONNECTED  the client, or the monitor, is at the user's session now
    WLX_SAS_ACTION_LOGOFF       nobody is logged on (refused, or the connection failed):
                                XP gives nobody a second session

--*/

{
    PTOKEN_USER pUser;
    ULONG SessionId = (ULONG) -1;
    DWORD Error;
    int Result = WLX_SAS_ACTION_LOGON;

    g_fConnectAborted = FALSE;
    pUser = TsTokenUser(hToken);
    if (pUser == NULL) {
        return WLX_SAS_ACTION_LOGOFF;
    }

    WlxSetTimeout(pTerm, LOGON_TIMEOUT);

    if (TsFindSession(pTerm, pUser, &SessionId)) {

        if (WinStationConnectW(SERVERNAME_CURRENT, SessionId, g_SessionId, L"", TRUE)) {
            TsTrace("connected to session %lu", SessionId);
            Result = WLX_SAS_ACTION_RECONNECTED;

        } else {
            Error = GetLastError();
            TsTrace("session %lu not connected: %lu", SessionId, Error);
            _WinStationNotifyDisconnectPipe();
            TsConnectFailed(pTerm, SessionId, Error);
            Result = IsActiveConsole() ? WLX_SAS_ACTION_LOGOFF : WLX_SAS_ACTION_RECONNECTED;
        }

    } else if (g_fConnectAborted) {
        g_fConnectAborted = FALSE;
        Result = WLX_SAS_ACTION_LOGOFF;

    } else if (TsUserHasSession(pUser)) {
        TsTrace("the user has a session that this one cannot connect to");
        Result = IsActiveConsole() ? WLX_SAS_ACTION_LOGOFF : WLX_SAS_ACTION_RECONNECTED;
    }

    LocalFree(pUser);
    return Result;
}

/***************************************************************************\
*
* One session (AllowMultipleTSSessions 0): the logon goes into session 0
*
\***************************************************************************/

//
// The winlogon of the session a client logs on in sends what its GINA knows of the
// user (the token too: the receiver takes a handle from the sender's process) through
// a pipe to the winlogon of session 0, whose GINA goes on as if the logon had been its
// own. Only LocalSystem can open the pipe. The name is XP's; it has nothing to do with
// reconnecting by itself.
//

#define CREDENTIALS_PIPE        L"\\\\.\\Pipe\\TerminalServer\\AutoReconnect"
#define CREDENTIALS_SIZE        0x2000
#define CREDENTIALS_WAIT        (120 * 1000)
#define CREDENTIALS_STRINGS     8

typedef struct _TS_CREDENTIALS {
    ULONG Size;                                     // of all, with the strings
    ULONG ProcessId;                                // whose handle Info.UserToken is
    WLX_CONSOLESWITCH_CREDENTIALS_INFO_V1_0 Info;   // (pointers not used)
    ULONG Offset[CREDENTIALS_STRINGS + 1];          // of the strings, the last the private data;
    ULONG Length[CREDENTIALS_STRINGS + 1];          // bytes without a terminator
} TS_CREDENTIALS, *PTS_CREDENTIALS;

HANDLE g_hCredentialsPipe = INVALID_HANDLE_VALUE;   // (session 0)
OVERLAPPED g_CredentialsConnect;
BOOL g_fCredentialsWait;                            // ConnectNamedPipe is pending
HANDLE g_hCredentialsThread;                        // (the sender)

static
VOID
TsCredentialStrings(
    PWLX_CONSOLESWITCH_CREDENTIALS_INFO_V1_0 pInfo,
    PWSTR **Strings
    )
{
    Strings[0] = &pInfo->UserName;
    Strings[1] = &pInfo->Domain;
    Strings[2] = &pInfo->LogonScript;
    Strings[3] = &pInfo->HomeDirectory;
    Strings[4] = &pInfo->FullName;
    Strings[5] = &pInfo->ProfilePath;
    Strings[6] = &pInfo->HomeDirectoryDrive;
    Strings[7] = &pInfo->LogonServer;
}

static
VOID
TsListen(
    VOID
    )
{
    g_fCredentialsWait = (g_hCredentialsPipe != INVALID_HANDLE_VALUE &&
                          !ConnectNamedPipe(g_hCredentialsPipe, &g_CredentialsConnect) &&
                          GetLastError() == ERROR_IO_PENDING);
}

static
VOID
TsMakePipe(
    VOID
    )
{
    SID_IDENTIFIER_AUTHORITY NtAuthority = SECURITY_NT_AUTHORITY;
    SECURITY_ATTRIBUTES Attributes;
    SECURITY_DESCRIPTOR Descriptor;
    PSID pSystem = NULL;
    PACL pAcl = NULL;
    ULONG Size;

    if (!AllocateAndInitializeSid(&NtAuthority, 1, SECURITY_LOCAL_SYSTEM_RID, 0, 0, 0, 0, 0, 0, 0, &pSystem)) {
        return;
    }

    Size = sizeof(ACL) + sizeof(ACCESS_ALLOWED_ACE) + GetLengthSid(pSystem);
    pAcl = LocalAlloc(LPTR, Size);
    if (pAcl != NULL &&
        InitializeSecurityDescriptor(&Descriptor, SECURITY_DESCRIPTOR_REVISION) &&
        InitializeAcl(pAcl, Size, ACL_REVISION) &&
        AddAccessAllowedAce(pAcl, ACL_REVISION, GENERIC_READ | GENERIC_WRITE, pSystem) &&
        SetSecurityDescriptorDacl(&Descriptor, TRUE, pAcl, FALSE)) {

        Attributes.nLength = sizeof(Attributes);
        Attributes.lpSecurityDescriptor = &Descriptor;
        Attributes.bInheritHandle = FALSE;

        g_CredentialsConnect.hEvent = CreateEvent(NULL, TRUE, TRUE, NULL);
        g_hCredentialsPipe = CreateNamedPipeW(CREDENTIALS_PIPE,
                                              PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
                                              PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE,
                                              1, CREDENTIALS_SIZE, CREDENTIALS_SIZE, 60 * 1000, &Attributes);
        if (g_hCredentialsPipe == INVALID_HANDLE_VALUE) {
            TsTrace("the pipe: %lu", GetLastError());
        }

        TsListen();
    }

    if (pAcl != NULL) {
        LocalFree(pAcl);
    }

    FreeSid(pSystem);
}

static
DWORD
WINAPI
TsSendCredentials(
    PVOID Context
    )

/*++

Routine Description:

    The sender's side, a thread: session 0 reads only when termsrv has told it of the
    connection, for which the caller waits in termsrv.

--*/

{
    PTERMINAL pTerm = (PTERMINAL) Context;
    WLX_CONSOLESWITCH_CREDENTIALS_INFO_V1_0 Info;
    PWSTR *Strings[CREDENTIALS_STRINGS];
    PTS_CREDENTIALS pMessage;
    OVERLAPPED Overlapped;
    HANDLE hPipe = INVALID_HANDLE_VALUE;
    ULONG Next = sizeof(TS_CREDENTIALS);
    ULONG Length;
    ULONG Error = ERROR_SUCCESS;
    BOOL Waited = FALSE;
    BOOL Sent = FALSE;
    int i;

    ZeroMemory(&Info, sizeof(Info));
    ZeroMemory(&Overlapped, sizeof(Overlapped));
    Info.dwType = WLX_CONSOLESWITCHCREDENTIAL_TYPE_V1_0;
    pMessage = LocalAlloc(LPTR, CREDENTIALS_SIZE);
    Overlapped.hEvent = CreateEvent(NULL, TRUE, FALSE, NULL);

    if (pMessage == NULL || Overlapped.hEvent == NULL ||
        pTerm->Gina.pWlxGetConsoleSwitchCredentials == NULL ||
        !pTerm->Gina.pWlxGetConsoleSwitchCredentials(pTerm->Gina.pGinaContext, &Info)) {
        Error = ERROR_NOT_SUPPORTED;
        goto Done;
    }

    pMessage->ProcessId = GetCurrentProcessId();
    pMessage->Info = Info;

    TsCredentialStrings(&Info, Strings);
    for (i = 0; i <= CREDENTIALS_STRINGS; i++) {
        PVOID pData = (i < CREDENTIALS_STRINGS) ? (PVOID) *Strings[i] : (PVOID) Info.PrivateData;

        if (pData == NULL) {
            continue;
        }

        Length = (i < CREDENTIALS_STRINGS) ? wcslen(pData) * sizeof(WCHAR) : Info.PrivateDataLen;
        if (Length > CREDENTIALS_SIZE - Next) {
            Error = ERROR_INSUFFICIENT_BUFFER;
            goto Done;
        }

        memcpy((PBYTE)pMessage + Next, pData, Length);
        pMessage->Offset[i] = Next;
        pMessage->Length[i] = Length;
        Next = (Next + Length + sizeof(WCHAR) - 1) & ~(sizeof(WCHAR) - 1);
        if (Next > CREDENTIALS_SIZE) {
            Next = CREDENTIALS_SIZE;
        }
    }

    pMessage->Size = Next;

    for (;;) {
        hPipe = CreateFileW(CREDENTIALS_PIPE, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
                            FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_ANONYMOUS, NULL);
        if (hPipe != INVALID_HANDLE_VALUE) {
            break;
        }

        Error = GetLastError();
        if (Error != ERROR_PIPE_BUSY || Waited || !WaitNamedPipeW(CREDENTIALS_PIPE, 20 * 1000)) {
            goto Done;
        }

        Waited = TRUE;
    }

    Sent = WriteFile(hPipe, pMessage, pMessage->Size, &Length, &Overlapped);
    if (!Sent && (Error = GetLastError()) == ERROR_IO_PENDING) {
        if (WaitForSingleObject(Overlapped.hEvent, CREDENTIALS_WAIT) == WAIT_OBJECT_0) {
            Sent = GetOverlappedResult(hPipe, &Overlapped, &Length, FALSE);
        } else {
            CancelIo(hPipe);
            GetOverlappedResult(hPipe, &Overlapped, &Length, TRUE);
        }
    }

    //
    // Closed before it is read, what was written would still be there for the reader:
    // closing the client's end leaves the message in the pipe
    //

Done:
    TsTrace("credentials for session 0: sent %d, %lu", Sent, Sent ? 0 : Error);

    if (hPipe != INVALID_HANDLE_VALUE) {
        CloseHandle(hPipe);
    }

    if (Overlapped.hEvent != NULL) {
        CloseHandle(Overlapped.hEvent);
    }

    TsCredentialStrings(&Info, Strings);
    for (i = 0; i < CREDENTIALS_STRINGS; i++) {
        if (*Strings[i] != NULL) {
            LocalFree(*Strings[i]);
        }
    }

    if (Info.PrivateData != NULL) {
        RtlSecureZeroMemory(Info.PrivateData, Info.PrivateDataLen);
        LocalFree(Info.PrivateData);
    }

    if (pMessage != NULL) {
        RtlSecureZeroMemory(pMessage, CREDENTIALS_SIZE);
        LocalFree(pMessage);
    }

    if (!Sent) {
        _WinStationNotifyDisconnectPipe();
    }

    return Sent;
}

BOOL
TsReceiveCredentials(
    PWLX_CONSOLESWITCH_CREDENTIALS_INFO_V1_0 pInfo
    )

/*++

Routine Description:

    Session 0's side (WlxQueryConsoleSwitchCredentials, asked by the GINA on
    WLX_SAS_TYPE_AUTHENTICATED).

--*/

{
    PWSTR *Strings[CREDENTIALS_STRINGS];
    PTS_CREDENTIALS pMessage = NULL;
    OVERLAPPED Overlapped;
    HANDLE hProcess = NULL;
    HANDLE hToken = NULL;
    ULONG Length = 0;
    ULONG Error = ERROR_SUCCESS;
    BOOL Read = FALSE;
    BOOL Good = FALSE;
    int i;

    if (pInfo->dwType != WLX_CONSOLESWITCHCREDENTIAL_TYPE_V1_0 ||
        g_hCredentialsPipe == INVALID_HANDLE_VALUE) {
        return FALSE;
    }

    ZeroMemory(pInfo, sizeof(*pInfo));
    ZeroMemory(&Overlapped, sizeof(Overlapped));
    pMessage = LocalAlloc(LPTR, CREDENTIALS_SIZE);
    Overlapped.hEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (pMessage == NULL || Overlapped.hEvent == NULL) {
        Error = ERROR_NOT_ENOUGH_MEMORY;
        goto Done;
    }

    if (g_fCredentialsWait &&
        WaitForSingleObject(g_CredentialsConnect.hEvent, CREDENTIALS_WAIT) != WAIT_OBJECT_0) {
        Error = ERROR_TIMEOUT;
        goto Done;
    }

    Read = ReadFile(g_hCredentialsPipe, pMessage, CREDENTIALS_SIZE, &Length, &Overlapped);
    if (!Read && (Error = GetLastError()) == ERROR_IO_PENDING) {
        if (WaitForSingleObject(Overlapped.hEvent, CREDENTIALS_WAIT) == WAIT_OBJECT_0) {
            Read = GetOverlappedResult(g_hCredentialsPipe, &Overlapped, &Length, FALSE);
        } else {
            CancelIo(g_hCredentialsPipe);
            GetOverlappedResult(g_hCredentialsPipe, &Overlapped, &Length, TRUE);
        }
    }

    if (!Read) {
        goto Done;
    }

    Error = ERROR_INVALID_DATA;
    if (Length < sizeof(TS_CREDENTIALS) || pMessage->Size != Length ||
        pMessage->Info.dwType != WLX_CONSOLESWITCHCREDENTIAL_TYPE_V1_0) {
        goto Done;
    }

    for (i = 0; i <= CREDENTIALS_STRINGS; i++) {
        if (pMessage->Offset[i] != 0 &&
            (pMessage->Offset[i] < sizeof(TS_CREDENTIALS) || pMessage->Offset[i] > Length ||
             pMessage->Length[i] > Length - pMessage->Offset[i] ||
             ((pMessage->Offset[i] | pMessage->Length[i]) & (sizeof(WCHAR) - 1)) != 0)) {
            goto Done;
        }
    }

    hProcess = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_DUP_HANDLE, FALSE, pMessage->ProcessId);
    if (hProcess == NULL ||
        !DuplicateHandle(hProcess, pMessage->Info.UserToken, GetCurrentProcess(), &hToken,
                         0, FALSE, DUPLICATE_SAME_ACCESS) ||
        !SetTokenInformation(hToken, TokenSessionId, &g_SessionId, sizeof(g_SessionId))) {
        Error = GetLastError();
        goto Done;
    }

    *pInfo = pMessage->Info;
    pInfo->UserToken = hToken;
    pInfo->PrivateData = NULL;
    pInfo->PrivateDataLen = 0;

    TsCredentialStrings(pInfo, Strings);
    for (i = 0; i < CREDENTIALS_STRINGS; i++) {
        *Strings[i] = NULL;
        if (pMessage->Offset[i] != 0) {
            *Strings[i] = LocalAlloc(LPTR, pMessage->Length[i] + sizeof(WCHAR));
            if (*Strings[i] != NULL) {
                memcpy(*Strings[i], (PBYTE)pMessage + pMessage->Offset[i], pMessage->Length[i]);
            }
        }
    }

    i = CREDENTIALS_STRINGS;
    if (pMessage->Offset[i] != 0 &&
        (pInfo->PrivateData = LocalAlloc(LPTR, pMessage->Length[i])) != NULL) {
        memcpy(pInfo->PrivateData, (PBYTE)pMessage + pMessage->Offset[i], pMessage->Length[i]);
        pInfo->PrivateDataLen = pMessage->Length[i];
    }

    Good = TRUE;

Done:
    TsTrace("credentials from a session: %d, %lu", Good, Good ? 0 : Error);

    if (!Good && hToken != NULL) {
        CloseHandle(hToken);
    }

    if (hProcess != NULL) {
        CloseHandle(hProcess);
    }

    if (Overlapped.hEvent != NULL) {
        CloseHandle(Overlapped.hEvent);
    }

    if (pMessage != NULL) {
        RtlSecureZeroMemory(pMessage, CREDENTIALS_SIZE);
        LocalFree(pMessage);
    }

    DisconnectNamedPipe(g_hCredentialsPipe);
    TsListen();
    return Good;
}

BOOL
TsLogonTransferred(
    PWLX_MPR_NOTIFY_INFO pMprInfo,
    HANDLE hToken,
    PSID *ppLogonSid
    )

/*++

Routine Description:

    A logon that came through the pipe: the logon SID is that of the token, which was
    made in the other session, and the password for the network providers comes from
    termsrv, which gives it once.

--*/

{
    PTOKEN_GROUPS pGroups;
    ExtendedClientCredentials Credentials;
    PSID pSid = NULL;
    PWSTR pPassword;
    ULONG Length = 0;
    ULONG i;

    GetTokenInformation(hToken, TokenGroups, NULL, 0, &Length);
    if (Length == 0 || (pGroups = LocalAlloc(LPTR, Length)) == NULL) {
        return FALSE;
    }

    if (GetTokenInformation(hToken, TokenGroups, pGroups, Length, &Length)) {
        for (i = 0; i < pGroups->GroupCount; i++) {
            if ((pGroups->Groups[i].Attributes & SE_GROUP_LOGON_ID) == SE_GROUP_LOGON_ID) {
                Length = GetLengthSid(pGroups->Groups[i].Sid);
                pSid = LocalAlloc(LPTR, Length);
                if (pSid != NULL) {
                    CopySid(Length, pSid, pGroups->Groups[i].Sid);
                }
                break;
            }
        }
    }

    LocalFree(pGroups);
    if (pSid == NULL) {
        TsTrace("no logon SID in the token");
        return FALSE;
    }

    DeleteLogonSid(*ppLogonSid);
    *ppLogonSid = pSid;

    if (WinStationQueryInformationW(SERVERNAME_CURRENT, LOGONID_CURRENT, WinStationMprNotifyInfo,
                                    &Credentials, sizeof(Credentials), &Length)) {
        Length = (wcslen(Credentials.Password) + 1) * sizeof(WCHAR);
        pPassword = LocalAlloc(LPTR, Length);
        if (pPassword != NULL) {
            memcpy(pPassword, Credentials.Password, Length);
            if (pMprInfo->pszPassword != NULL) {
                LocalFree(pMprInfo->pszPassword);
            }

            pMprInfo->pszPassword = pPassword;
        }
    }

    RtlSecureZeroMemory(&Credentials, sizeof(Credentials));
    return TRUE;
}

static
BOOL
TsProfileIs(
    PWSTR Name,
    PWSTR Value
    )
{
    WCHAR Text[256];

    GetProfileStringW(L"WINLOGON", Name, L"", Text, 256);
    return (lstrcmpiW(Text, Value) == 0);
}

static
BOOL
TsLogsOnByItself(
    PWSTR Domain,
    PWSTR UserName
    )

/*++

Return Value:

    TRUE for the user a kiosk always logs on again (AutoAdminLogon with
    ForceAutoLogon): ending that session gives nobody the place.

--*/

{
    return (GetProfileInt(APPLICATION_NAME, TEXT("AutoAdminLogon"), 0) != 0 &&
            GetProfileInt(APPLICATION_NAME, TEXT("ForceAutoLogon"), 0) != 0 &&
            TsProfileIs(L"DefaultDomainName", Domain) &&
            TsProfileIs(L"DefaultUserName", UserName));
}

static
BOOL
TsMayTakeSessionZero(
    PTERMINAL pTerm,
    HANDLE hToken,
    PBOOL pTransfer
    )

/*++

Return Value:

    FALSE if the user of session 0 keeps it. TRUE with *pTransfer: nobody is logged on
    there (any more), so this logon goes there. TRUE without: it is the user's own.

--*/

{
    PWINDOWSTATION pWS = pTerm->pWinStaWinlogon;
    PWINSTATIONINFORMATIONW pInformation;
    ULONG Length;
    BOOL May = FALSE;

    *pTransfer = FALSE;
    pInformation = LocalAlloc(LPTR, sizeof(*pInformation));
    if (pInformation == NULL) {
        return FALSE;
    }

    if (!WinStationQueryInformationW(SERVERNAME_CURRENT, 0, WinStationInformation,
                                     pInformation, sizeof(*pInformation), &Length)) {
        goto Done;
    }

    TsTrace("session 0: state %d, %S", pInformation->ConnectState, pInformation->UserName);

    if ((pInformation->ConnectState != State_Disconnected &&
         pInformation->ConnectState != State_Active &&
         pInformation->ConnectState != State_Shadow) ||
        pInformation->UserName[0] == 0) {
        *pTransfer = TRUE;
        May = TRUE;

    } else if (lstrcmpiW(pWS->UserName, pInformation->UserName) == 0 &&
               lstrcmpiW(pWS->Domain, pInformation->Domain) == 0) {
        May = TRUE;

    } else if (!TestTokenForAdmin(hToken)) {
        TsMessage(pTerm, IDS_SINGLE_USER_OR_ADMIN_ONLY, pInformation->Domain, pInformation->UserName,
                  MB_OK | MB_ICONEXCLAMATION, CONFIRM_TIMEOUT);

    } else if (USER_SHARED_DATA->ActiveConsoleId == 0 &&
               TsLogsOnByItself(pInformation->Domain, pInformation->UserName)) {
        TimeoutMessageBox(pTerm, NULL, IDS_MULTIUSER_ACCOUNT_RESTRICTION, IDS_LOGON_MESSAGE,
                          MB_OK | MB_ICONEXCLAMATION);

    } else if (TsMessage(pTerm, IDS_SINGLE_LOGOFF_USER_FOR_ADMIN, pInformation->Domain, pInformation->UserName,
                         MB_YESNO | MB_DEFBUTTON2 | MB_ICONEXCLAMATION, CONFIRM_TIMEOUT) == IDYES) {
        if (WinStationReset(SERVERNAME_CURRENT, 0, TRUE)) {
            *pTransfer = TRUE;
            May = TRUE;
        } else {
            TsTrace("session 0 not reset: %lu", GetLastError());
        }
    }

Done:
    LocalFree(pInformation);
    return May;
}

static
int
TsConnectToSessionZero(
    PTERMINAL pTerm,
    PWLX_MPR_NOTIFY_INFO pMprInfo,
    HANDLE hToken
    )

/*++

Return Value:

    WLX_SAS_ACTION_LOGON        this is session 0: the user is logged on here
    WLX_SAS_ACTION_RECONNECTED  the client, or the monitor, is at session 0 now
    WLX_SAS_ACTION_LOGOFF       nobody is logged on

--*/

{
    PWINSTATIONINFORMATIONW pInformation;
    ExtendedClientCredentials Credentials;
    PTOKEN_USER pUser;
    PTOKEN_USER pOther;
    HANDLE hMutex;
    ULONG Length;
    DWORD ThreadId;
    DWORD Error;
    BOOL Transfer;
    int Result = WLX_SAS_ACTION_LOGOFF;

    if (g_Console) {
        return WLX_SAS_ACTION_LOGON;
    }

    WlxSetTimeout(pTerm, LOGON_TIMEOUT);

    if (!TsMayTakeSessionZero(pTerm, hToken, &Transfer)) {
        return WLX_SAS_ACTION_LOGOFF;
    }

    //
    // One at a time
    //

    hMutex = CreateMutexW(NULL, FALSE, L"Global\\SingleSesMutex");
    if (hMutex == NULL) {
        return WLX_SAS_ACTION_LOGOFF;
    }

    Error = WaitForSingleObject(hMutex, 0);
    if (Error != WAIT_OBJECT_0 && Error != WAIT_ABANDONED) {
        CloseHandle(hMutex);
        TimeoutMessageBox(pTerm, NULL, IDS_SINGLE_CONNECTION_BUSY, IDS_LOGON_MESSAGE,
                          MB_OK | MB_ICONEXCLAMATION);
        return WLX_SAS_ACTION_LOGOFF;
    }

    if (Transfer) {

        //
        // (somebody may have logged on there in the meantime)
        //

        Error = ERROR_SUCCESS;
        pInformation = LocalAlloc(LPTR, sizeof(*pInformation));
        if (pInformation != NULL) {
            if (WinStationQueryInformationW(SERVERNAME_CURRENT, 0, WinStationInformation,
                                            pInformation, sizeof(*pInformation), &Length) &&
                (pInformation->UserName[0] != 0 || pInformation->Domain[0] != 0)) {
                Error = ERROR_CTX_WINSTATION_BUSY;
            }

            LocalFree(pInformation);
        }

        if (Error == ERROR_SUCCESS) {
            ZeroMemory(&Credentials, sizeof(Credentials));
            if (pMprInfo->pszUserName != NULL) {
                wcsncpy(Credentials.UserName, pMprInfo->pszUserName, EXTENDED_USERNAME_LEN);
            }

            if (pMprInfo->pszPassword != NULL) {
                wcsncpy(Credentials.Password, pMprInfo->pszPassword, EXTENDED_PASSWORD_LEN);
            }

            if (pMprInfo->pszDomain != NULL) {
                wcsncpy(Credentials.Domain, pMprInfo->pszDomain, EXTENDED_DOMAIN_LEN);
            }

            WinStationSetInformationW(SERVERNAME_CURRENT, LOGONID_CURRENT, WinStationMprNotifyInfo,
                                      &Credentials, sizeof(Credentials));
            RtlSecureZeroMemory(&Credentials, sizeof(Credentials));

            g_hCredentialsThread = CreateThread(NULL, 0, TsSendCredentials, pTerm, 0, &ThreadId);
            if (g_hCredentialsThread == NULL) {
                Error = GetLastError();
            }
        }

        if (Error != ERROR_SUCCESS) {
            TsConnectFailed(pTerm, 0, Error);
            goto Done;
        }
    }

    if (!WinStationConnectW(SERVERNAME_CURRENT, 0, g_SessionId, L"", TRUE)) {
        Error = GetLastError();
        TsTrace("session 0 not connected: %lu", Error);
        _WinStationNotifyDisconnectPipe();
        TsConnectFailed(pTerm, 0, Error);
        goto Done;
    }

    TsTrace("connected to session 0, transfer %d", Transfer);
    Result = WLX_SAS_ACTION_RECONNECTED;

    if (Transfer) {
        if (WaitForSingleObject(g_hCredentialsThread, 60 * 1000) != WAIT_OBJECT_0) {
            _WinStationNotifyDisconnectPipe();
        }

        //
        // Whoever is logged on there must be the one who logged on here
        //

        pOther = TsSessionUser(0);
        pUser = TsTokenUser(hToken);
        if (pOther != NULL && (pUser == NULL || !EqualSid(pOther->User.Sid, pUser->User.Sid))) {
            TsTrace("another user is logged on in session 0");
            WinStationDisconnect(SERVERNAME_CURRENT, 0, FALSE);
        }

        if (pOther != NULL) {
            LocalFree(pOther);
        }

        if (pUser != NULL) {
            LocalFree(pUser);
        }
    }

Done:
    if (g_hCredentialsThread != NULL) {
        CloseHandle(g_hCredentialsThread);
        g_hCredentialsThread = NULL;
    }

    ReleaseMutex(hMutex);
    CloseHandle(hMutex);
    return Result;
}

static
BOOL
TsCheckClient(
    PTERMINAL pTerm
    )

/*++

Routine Description:

    What is asked of a remote client before its user gets a session: the level of
    encryption the settings want, not to be this very computer, and to be called back
    if that is set. After that the encryption is settled for the session.

--*/

{
    PWINSTATIONCONFIGW pConfig;
    PWINSTATIONCLIENTW pClient;
    WCHAR ComputerName[MAX_COMPUTERNAME_LENGTH + 1];
    ULONG ClientSession;
    ULONG Length;
    BOOL ClientKnown;
    BOOL Allowed = FALSE;

    pConfig = LocalAlloc(LPTR, sizeof(*pConfig));
    pClient = LocalAlloc(LPTR, sizeof(*pClient));
    if (pConfig == NULL || pClient == NULL) {
        goto Done;
    }

    if (!WinStationQueryInformationW(SERVERNAME_CURRENT, LOGONID_CURRENT, WinStationConfiguration,
                                     pConfig, sizeof(*pConfig), &Length)) {
        Allowed = TRUE;
        goto Done;
    }

    ClientKnown = WinStationQueryInformationW(SERVERNAME_CURRENT, LOGONID_CURRENT, WinStationClient,
                                              pClient, sizeof(*pClient), &Length);

    if (pConfig->User.MinEncryptionLevel != 0 &&
        (!ClientKnown || pConfig->User.MinEncryptionLevel > pClient->EncryptionLevel)) {
        TimeoutMessageBox(pTerm, NULL, IDS_MULTIUSER_ENCRYPTION_LEVEL_REQUIRED,
                          IDS_LOGON_MESSAGE, MB_OK | MB_ICONEXCLAMATION);
        goto Done;
    }

    Length = MAX_COMPUTERNAME_LENGTH + 1;
    if (!GetComputerNameW(ComputerName, &Length)) {
        ComputerName[0] = 0;
    }

    if (ClientKnown && _wcsicmp(pClient->ClientName, ComputerName) == 0) {
        ClientSession = (ULONG) -1;
        WinStationQueryInformationW(SERVERNAME_CURRENT, LOGONID_CURRENT, WinStationLoadBalanceSessionTarget,
                                    &ClientSession, sizeof(ClientSession), &Length);
        if ((pTerm->fSingleSession || ClientSession == 0) &&
            (pClient->ProtocolType != PROTOCOL_RDP ||
             WinStationCheckLoopBack(SERVERNAME_CURRENT, pClient->ClientSessionId, ClientSession, ComputerName))) {
            TimeoutMessageBox(pTerm, NULL, IDS_MULTIUSER_LOOPBACK,
                              IDS_LOGON_MESSAGE, MB_OK | MB_ICONEXCLAMATION);
            goto Done;
        }
    }

    if (CallbackWinStation(NULL, pTerm, pConfig) != WLX_SAS_ACTION_LOGON) {
        goto Done;
    }

    WinStationSetInformationW(SERVERNAME_CURRENT, LOGONID_CURRENT,
                              pConfig->User.fDisableEncryption ? WinStationEncryptionOff : WinStationEncryptionPerm,
                              NULL, 0);
    Allowed = TRUE;

Done:
    if (pConfig != NULL) {
        LocalFree(pConfig);
    }

    if (pClient != NULL) {
        LocalFree(pClient);
    }

    return Allowed;
}

static
PBYTE
TsClientItem(
    PBYTE pNext,
    PVOID Name,
    ULONG NameSize,
    PWSTR Text
    )
{
    PWINSTATIONCLIENTDATA pData;
    ULONG Size = wcslen(Text) * sizeof(WCHAR);

    *(ULONG UNALIGNED *)pNext = sizeof(WINSTATIONCLIENTDATA) + Size;
    pNext += sizeof(ULONG);
    pData = (PWINSTATIONCLIENTDATA) pNext;
    memcpy(pData->DataName, Name, NameSize);
    pData->fUnicodeData = TRUE;
    memcpy(pNext + sizeof(WINSTATIONCLIENTDATA), Text, Size);
    return pNext + sizeof(WINSTATIONCLIENTDATA) + Size;
}

static
VOID
TsTellClient(
    PWLX_MPR_NOTIFY_INFO pMprInfo
    )

/*++

Routine Description:

    Sends the client the names of this computer, of the user and of the domain (it may
    keep them for the next connection).

--*/

{
    WCHAR ComputerName[MAX_COMPUTERNAME_LENGTH + 1];
    ULONG Length = MAX_COMPUTERNAME_LENGTH + 1;
    ULONG Size;
    PBYTE pItems;
    PBYTE pNext;

    if (!GetComputerNameW(ComputerName, &Length)) {
        ComputerName[0] = 0;
    }

    Size = 3 * (sizeof(ULONG) + sizeof(WINSTATIONCLIENTDATA)) + sizeof(ComputerName);
    if (pMprInfo->pszUserName != NULL) {
        Size += wcslen(pMprInfo->pszUserName) * sizeof(WCHAR);
    }

    if (pMprInfo->pszDomain != NULL) {
        Size += wcslen(pMprInfo->pszDomain) * sizeof(WCHAR);
    }

    pItems = LocalAlloc(LPTR, Size);
    if (pItems == NULL) {
        return;
    }

    pNext = TsClientItem(pItems, CLIENTDATA_SERVER, sizeof(CLIENTDATA_SERVER), ComputerName);
    if (pMprInfo->pszUserName != NULL) {
        pNext = TsClientItem(pNext, CLIENTDATA_USERNAME, sizeof(CLIENTDATA_USERNAME), pMprInfo->pszUserName);
    }

    if (pMprInfo->pszDomain != NULL) {
        pNext = TsClientItem(pNext, CLIENTDATA_DOMAIN, sizeof(CLIENTDATA_DOMAIN), pMprInfo->pszDomain);
    }

    WinStationSetInformationW(SERVERNAME_CURRENT, LOGONID_CURRENT, WinStationClientData,
                              pItems, (ULONG)(pNext - pItems));
    LocalFree(pItems);
}

int
TsLogon(
    PTERMINAL pTerm,
    PWLX_MPR_NOTIFY_INFO pMprInfo,
    HANDLE hToken,
    BOOL Transferred
    )

/*++

Routine Description:

    A user has been authenticated, and nothing of theirs is loaded yet: is it this
    session they get? termsrv is told of the logon only when it is.

Return Value:

    WLX_SAS_ACTION_LOGON, _LOGOFF (nobody is logged on) or _RECONNECTED (the user is at
    their other session by now).

--*/

{
    DWORD Error;
    int Result;

    pTerm->fSingleSession = TsIsSingleSession();
    TsTrace("logon: single session %d, console %lu", pTerm->fSingleSession, USER_SHARED_DATA->ActiveConsoleId);

    //
    // The settings of the user for Terminal Services; at the monitor they decide
    // nothing about the logon
    //

    if (g_Console) {
        pTerm->MuGlobals.ConfigQueryResult = ERROR_INVALID_DATA;
    }

    if (!(g_Console && IsActiveConsole())) {
        Error = pTerm->MuGlobals.ConfigQueryResult;
        if (Error == ERROR_INVALID_DATA) {
            Error = QueryTerminalServicesDataWorker(pTerm, pMprInfo->pszUserName, pMprInfo->pszDomain);
        }

        if (Error != ERROR_SUCCESS || pTerm->MuGlobals.UserConfig.fLogonDisabled) {
            TsTrace("logon refused by the settings of the user, %lu", Error);
            HandleFailedLogon(pTerm, NULL,
                              (NTSTATUS)(pTerm->MuGlobals.UserConfig.fLogonDisabled ? ERROR_CTX_LOGON_DISABLED : Error),
                              0, pMprInfo->pszUserName, pMprInfo->pszDomain);
            return WLX_SAS_ACTION_LOGOFF;
        }
    }

    if (!IsActiveConsole() && !Transferred && !TsCheckClient(pTerm)) {
        return WLX_SAS_ACTION_LOGOFF;
    }

    //
    // A helper does not take the place of a user
    //

    if (!g_fHelpAssistantSession) {
        Result = pTerm->fSingleSession ? TsConnectToSessionZero(pTerm, pMprInfo, hToken) :
                                         TsConnectToSession(pTerm, hToken);
        if (Result != WLX_SAS_ACTION_LOGON) {
            return Result;
        }
    }

    //
    // At the monitor in session 0 a thread tells termsrv, which may not run yet. Until
    // then the session is not to be connected to anything.
    //

    if (g_Console && IsActiveConsole()) {
        ConsoleNotifyLogon(pTerm, pMprInfo->pszUserName, pMprInfo->pszDomain, hToken);
        return WLX_SAS_ACTION_LOGON;
    }

    if (!_WinStationNotifyLogon((BOOLEAN)TestTokenForAdmin(hToken), hToken, pMprInfo->pszDomain,
                                pMprInfo->pszUserName, L"", 0, &pTerm->MuGlobals.UserConfig)) {
        Error = GetLastError();
        TsTrace("termsrv refuses the logon: %lu", Error);
        if (!IsActiveConsole()) {
            HandleFailedLogon(pTerm, NULL, (NTSTATUS)Error, 0, pMprInfo->pszUserName, pMprInfo->pszDomain);
            return WLX_SAS_ACTION_LOGOFF;
        }

    } else if (g_Console) {
        ConsoleLogonTold();
    }

    TsTellClient(pMprInfo);
    return WLX_SAS_ACTION_LOGON;
}
