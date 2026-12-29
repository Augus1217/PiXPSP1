/*
 * feature.cxx: the "feature controls" of Internet Explorer 6 SP2, which urlmon.dll of XP SP2 and SP3 exports
 * (CoInternetIsFeatureEnabled, CoInternetIsFeatureEnabledForUrl, CoInternetIsFeatureZoneElevationEnabled,
 * CoInternetSetFeatureEnabled, CoInternetFeatureSettingsChanged), written for the port from the behaviour of SP3's.
 *
 * A feature is a safety measure a program may have on or off. Which are on is worked out once in a process: Internet
 * Explorer and the shell start with all but one on, any other program with three; over that goes the registry,
 * ...\Main\FeatureControl\FEATURE_x, by the name of the program or "*", and the policy keys over that. A program may
 * change them for its process or for a thread; a new thread starts with those of the process. The five bits of a
 * thread at the top of the same word are the lockdown of a protocol by zone (GET_FEATURE_FROM_THREAD_LOCALMACHINE...).
 *
 * The rest of this urlmon is SP1's and asks for none of the features itself: what is set here is for the programs that
 * ask (Internet controls hosted by a program, the shell's extensions).
 */
#include "zonepch.h"
#pragma hdrstop
#include <commctrl.h>
#include <windowsx.h>
#include <shfusion.h>

#define FEATURES        19
#define ZONE_ELEVATION  1       // FEATURE_ZONE_ELEVATION
#define PROTOCOL_LOCKDOWN 14    // FEATURE_PROTOCOL_LOCKDOWN
#define ALL_ZONES       0xf8000000
#define FEATURE_TEXT_SIZE 256   // of a line of the elevation question

#define FROM_THREAD     0x01    // GET_FEATURE_FROM_THREAD, SET_FEATURE_ON_THREAD
#define FROM_PROCESS    0x02    // GET_FEATURE_FROM_PROCESS, SET_FEATURE_ON_PROCESS
// 8, 10, 20, 40, 80: a thread's zone, local machine, intranet, trusted, Internet, restricted

static const struct
{
    LPCWSTR pwzName;
    DWORD   dwBrowser;          // in iexplore.exe and explorer.exe; also what is said when nothing better is known
    DWORD   dwOther;            // in any other program
    DWORD   dwAction;           // the URL action that decides for one address, 0: none
} s_Features[FEATURES] =
{
    { L"FEATURE_OBJECT_CACHING",                    1, 0, 0 },
    { L"FEATURE_ZONE_ELEVATION",                    1, 0, 0x2101 },
    { L"FEATURE_MIME_HANDLING",                     1, 0, 0 },
    { L"FEATURE_MIME_SNIFFING",                     1, 0, 0x2100 },
    { L"FEATURE_WINDOW_RESTRICTIONS",               1, 0, 0x2102 },
    { L"FEATURE_WEBOC_POPUPMANAGEMENT",             1, 0, 0 },
    { L"FEATURE_BEHAVIORS",                         1, 1, 0x2000 },
    { L"FEATURE_DISABLE_MK_PROTOCOL",               1, 1, 0 },
    { L"FEATURE_LOCALMACHINE_LOCKDOWN",             1, 0, 0 },
    { L"FEATURE_SECURITYBAND",                      1, 0, 0 },
    { L"FEATURE_RESTRICT_ACTIVEXINSTALL",           1, 0, 0 },
    { L"FEATURE_VALIDATE_NAVIGATE_URL",             1, 0, 0 },
    { L"FEATURE_RESTRICT_FILEDOWNLOAD",             1, 0, 0 },
    { L"FEATURE_ADDON_MANAGEMENT",                  1, 0, 0 },
    { L"FEATURE_PROTOCOL_LOCKDOWN",                 0, 0, 0 },
    { L"FEATURE_HTTP_USERNAME_PASSWORD_DISABLE",    1, 0, 0 },
    { L"FEATURE_SAFE_BINDTOOBJECT",                 1, 0, 0 },
    { L"FEATURE_UNC_SAVEDFILECHECK",                1, 0, 0 },
    { L"FEATURE_GET_URL_DOM_FILEPATH_UNENCODED",    1, 1, 0 },
};

static DWORD s_rgProcess[FEATURES];     // on or off in this process
static BOOL  s_fKnown;                  // s_rgProcess is worked out
static DWORD s_iTls = (DWORD)-1;        // a bit for each feature on in the thread, and the zones from the top
static IInternetSecurityManager *s_pSecMgr;

// The word of a thread that starts with the features of the process.
static DWORD
ProcessBits()
{
    DWORD dw = 0;

    for (int i = 0; i < FEATURES; i++)
    {
        dw |= s_rgProcess[i] << i;
    }
    if (s_rgProcess[PROTOCOL_LOCKDOWN])
    {
        dw |= ALL_ZONES;
    }
    return dw;
}

// What FEATURE_x below hkey says of the program, or else of every program ("*"). The policies are written as the
// strings "0" and "1", the settings as numbers; anything else is as if it were not there.
static BOOL
ReadFeature(HKEY hkey, LPCWSTR pwzFeature, LPCWSTR pwzExe, BOOL fPolicy, DWORD *pdwOn)
{
    LPCWSTR rgpwz[2];
    HKEY    hkeyFeature;
    BOOL    fFound = FALSE;

    if (!hkey || RegOpenKeyExW(hkey, pwzFeature, 0, KEY_QUERY_VALUE, &hkeyFeature) != ERROR_SUCCESS)
    {
        return FALSE;
    }
    rgpwz[0] = pwzExe;
    rgpwz[1] = L"*";
    for (int i = 0; i < 2 && !fFound; i++)
    {
        DWORD dw = 0, cb = sizeof(dw), dwType;

        if (RegQueryValueExW(hkeyFeature, rgpwz[i], NULL, &dwType, (LPBYTE)&dw, &cb) != ERROR_SUCCESS)
        {
            continue;
        }
        if (fPolicy)
        {
            if (dwType != REG_SZ || (dw != L'0' && dw != L'1'))
            {
                continue;
            }
            dw -= L'0';
        }
        else if (dwType != REG_DWORD || dw > 1)
        {
            continue;
        }
        *pdwOn = dw;
        fFound = TRUE;
    }
    RegCloseKey(hkeyFeature);
    return fFound;
}

static VOID
InitFeatures(BOOL fNewThread)
{
    static const struct { HKEY hkey; LPCWSTR pwz; BOOL fPolicy; } rgKeys[4] =
    {
        { HKEY_LOCAL_MACHINE, L"Software\\Policies\\Microsoft\\Internet Explorer\\Main\\FeatureControl", TRUE },
        { HKEY_CURRENT_USER,  L"Software\\Policies\\Microsoft\\Internet Explorer\\Main\\FeatureControl", TRUE },
        { HKEY_CURRENT_USER,  L"Software\\Microsoft\\Internet Explorer\\Main\\FeatureControl", FALSE },
        { HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Internet Explorer\\Main\\FeatureControl", FALSE },
    };
    WCHAR   wzPath[MAX_PATH];
    LPCWSTR pwzExe;
    HKEY    rghkey[4], hkey;
    BOOL    fBrowser, fMachineOnly = FALSE;
    DWORD   dw, cb, dwType;
    int     i, k;

    if (s_fKnown)
    {
        if (fNewThread)
        {
            TlsSetValue(s_iTls, ULongToPtr(ProcessBits()));
        }
        return;
    }

    for (i = 0; i < FEATURES; i++)
    {
        s_rgProcess[i] = s_Features[i].dwBrowser;
    }
    dw = GetModuleFileNameW(NULL, wzPath, ARRAYSIZE(wzPath));
    if (dw == 0 || dw >= ARRAYSIZE(wzPath) || *(pwzExe = PathFindFileNameW(wzPath)) == 0)
    {
        s_fKnown = TRUE;
        return;
    }
    fBrowser = StrCmpICW(pwzExe, L"iexplore.exe") == 0 || StrCmpICW(pwzExe, L"explorer.exe") == 0;

    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Policies\\Microsoft\\Windows\\CurrentVersion\\Internet Settings",
                      0, KEY_QUERY_VALUE, &hkey) == ERROR_SUCCESS)
    {
        cb = sizeof(dw);
        fMachineOnly = RegQueryValueExW(hkey, L"Security_HKLM_only", NULL, &dwType, (LPBYTE)&dw, &cb) == ERROR_SUCCESS
                       && dwType == REG_DWORD && dw == 1;
        RegCloseKey(hkey);
    }
    for (k = 0; k < 4; k++)
    {
        if ((fMachineOnly && rgKeys[k].hkey == HKEY_CURRENT_USER)
            || RegOpenKeyExW(rgKeys[k].hkey, rgKeys[k].pwz, 0, KEY_READ, &rghkey[k]) != ERROR_SUCCESS)
        {
            rghkey[k] = NULL;
        }
    }
    for (i = 0; i < FEATURES; i++)
    {
        for (k = 0; k < 4; k++)
        {
            if (ReadFeature(rghkey[k], s_Features[i].pwzName, pwzExe, rgKeys[k].fPolicy, &s_rgProcess[i]))
            {
                break;
            }
        }
        if (k == 4 && !fBrowser)
        {
            s_rgProcess[i] = s_Features[i].dwOther;
        }
    }
    for (k = 0; k < 4; k++)
    {
        if (rghkey[k])
        {
            RegCloseKey(rghkey[k]);
        }
    }
    TlsSetValue(s_iTls, ULongToPtr(ProcessBits()));
    s_fKnown = TRUE;
}

// From DllMain (mon\urldll.cxx).
VOID
FeaturesDllMain(DWORD dwReason)
{
    switch (dwReason)
    {
    case DLL_PROCESS_ATTACH:
        s_iTls = TlsAlloc();
        break;

    case DLL_THREAD_ATTACH:
        InitFeatures(TRUE);
        break;

    case DLL_PROCESS_DETACH:
        TlsFree(s_iTls);
        break;
    }
}

inline BOOL
IsFeature(int iFeature)
{
    return iFeature >= 0 && iFeature < FEATURES;
}

inline HRESULT
DefaultOf(int iFeature)
{
    return s_Features[iFeature].dwBrowser ? S_OK : S_FALSE;
}

// The bit of a zone in the word of a thread, 0 when the flags name none.
static DWORD
ZoneBit(DWORD dwFlags)
{
    switch (dwFlags)
    {
    case 0x08: return 0x80000000;       // the local machine
    case 0x10: return 0x40000000;       // the intranet
    case 0x20: return 0x20000000;       // trusted sites
    case 0x40: return 0x10000000;       // the Internet
    case 0x80: return 0x08000000;       // restricted sites
    }
    return 0;
}

STDAPI
CoInternetIsFeatureEnabled(int iFeature, DWORD dwFlags)
{
    InitFeatures(FALSE);

    if (!IsFeature(iFeature))
    {
        return E_FAIL;
    }
    if (dwFlags == FROM_PROCESS)
    {
        return s_rgProcess[iFeature] ? S_OK : S_FALSE;
    }
    if (dwFlags == FROM_THREAD)
    {
        return PtrToUlong(TlsGetValue(s_iTls)) & (1 << iFeature) ? S_OK : S_FALSE;
    }
    if (ZoneBit(dwFlags))
    {
        return PtrToUlong(TlsGetValue(s_iTls)) & ZoneBit(dwFlags) ? S_OK : S_FALSE;
    }
    return DefaultOf(iFeature);
}

STDAPI
CoInternetSetFeatureEnabled(int iFeature, DWORD dwFlags, BOOL fEnable)
{
    DWORD dwBit;

    InitFeatures(FALSE);

    if (!IsFeature(iFeature))
    {
        return E_FAIL;
    }
    if (dwFlags == FROM_PROCESS)
    {
        s_rgProcess[iFeature] = fEnable != 0;
        return S_OK;
    }
    dwBit = dwFlags == FROM_THREAD ? 1 << iFeature : ZoneBit(dwFlags);
    if (dwBit)
    {
        DWORD dw = PtrToUlong(TlsGetValue(s_iTls));

        TlsSetValue(s_iTls, ULongToPtr(fEnable ? dw | dwBit : dw & ~dwBit));
    }
    return S_OK;
}

// The policy of the zone of an address on what the feature guards: URLPOLICY_ALLOW when the feature is off, and
// URLPOLICY_DISALLOW when nothing else is said. *ppSecMgr is the caller's security manager or, when that is NULL, set
// to the one kept here (without a reference of its own).
static HRESULT
PolicyForUrl(int iFeature, DWORD dwFlags, LPCWSTR pwzUrl, IInternetSecurityManager **ppSecMgr, DWORD *pdwPolicy)
{
    HRESULT hr;

    *pdwPolicy = URLPOLICY_DISALLOW;
    hr = CoInternetIsFeatureEnabled(iFeature, dwFlags);
    if (FAILED(hr))
    {
        return hr;
    }
    if (hr == S_FALSE)
    {
        *pdwPolicy = URLPOLICY_ALLOW;
        return S_OK;
    }
    if (s_Features[iFeature].dwAction == 0 || pwzUrl == NULL)
    {
        return S_FALSE;
    }
    if (*ppSecMgr == NULL)
    {
        if (s_pSecMgr == NULL)
        {
            IInternetSecurityManager *pSecMgr = NULL;

            hr = CoInternetCreateSecurityManager(NULL, &pSecMgr, 0);
            if (FAILED(hr))
            {
                *pdwPolicy = URLPOLICY_DISALLOW;
                return E_FAIL;
            }
            if (InterlockedCompareExchangePointer((PVOID *)&s_pSecMgr, pSecMgr, NULL) != NULL)
            {
                pSecMgr->Release();
            }
        }
        *ppSecMgr = s_pSecMgr;
    }
    hr = (*ppSecMgr)->ProcessUrlAction(pwzUrl, s_Features[iFeature].dwAction, (BYTE *)pdwPolicy, sizeof(*pdwPolicy),
                                       NULL, 0, PUAF_NOUI, 0);
    if (FAILED(hr))
    {
        *pdwPolicy = URLPOLICY_DISALLOW;
        return E_FAIL;
    }
    return *pdwPolicy ? S_FALSE : S_OK;
}

STDAPI
CoInternetIsFeatureEnabledForUrl(int iFeature, DWORD dwFlags, LPCWSTR pwzUrl, IInternetSecurityManager *pSecMgr)
{
    DWORD dwPolicy;

    if (!IsFeature(iFeature))
    {
        return E_FAIL;
    }
    if (FAILED(PolicyForUrl(iFeature, dwFlags, pwzUrl, &pSecMgr, &dwPolicy)))
    {
        return DefaultOf(iFeature);
    }
    return GetUrlPolicyPermissions(dwPolicy) != URLPOLICY_ALLOW ? S_OK : S_FALSE;
}

//
// The question whether a page may open one of a zone with more rights.
//

typedef struct
{
    LPCWSTR pwzFrom, pwzTo;
    DWORD   dwZoneTo;
    DWORD   dwActive;           // when the dialog last became the active one, 0 while it is not
    DWORD   dwDelay;
} ELEVATION;

// An address as the dialog shows it: the host of a server, the folder of a file, or all of it.
static VOID
SetAddress(HWND hdlg, int id, LPCWSTR pwzUrl)
{
    WCHAR wz[INTERNET_MAX_URL_LENGTH];
    DWORD cch = ARRAYSIZE(wz);

    wz[0] = 0;
    if (UrlIsFileUrlW(pwzUrl))
    {
        if (SUCCEEDED(PathCreateFromUrlW(pwzUrl, wz, &cch, 0)))
        {
            PathRemoveFileSpecW(wz);
        }
    }
    else if (FAILED(UrlGetPartW(pwzUrl, wz, &cch, URL_PART_HOSTNAME, 0)))
    {
        wz[0] = 0;
    }
    SetDlgItemTextW(hdlg, id, wz[0] ? wz : pwzUrl);
}

static INT_PTR CALLBACK
ElevationDlgProc(HWND hdlg, UINT msg, WPARAM wParam, LPARAM lParam)
{
    ELEVATION *p = (ELEVATION *)GetWindowLongPtr(hdlg, DWLP_USER);

    switch (msg)
    {
    case WM_INITDIALOG:
        {
            WCHAR wzText[FEATURE_TEXT_SIZE];
            UINT  id;

            p = (ELEVATION *)lParam;
            SetWindowLongPtr(hdlg, DWLP_USER, lParam);
            id = p->dwZoneTo <= URLZONE_UNTRUSTED ? IDS_ELEVATE_FIRST + p->dwZoneTo : IDS_ELEVATE_OTHER;
            if (::LoadStringWrapW(g_hInst, id, wzText, ARRAYSIZE(wzText)))
            {
                SetDlgItemTextW(hdlg, IDC_ZONEALERTTEXT, wzText);
            }
            SetAddress(hdlg, IDC_ELEVATE_FROM, p->pwzFrom);
            SetAddress(hdlg, IDC_ELEVATE_TO, p->pwzTo);
            SetForegroundWindow(hdlg);
        }
        return TRUE;

    case WM_NCACTIVATE:
        if (p)
        {
            p->dwActive = wParam ? GetTickCount() : 0;
        }
        break;

    case WM_COMMAND:
        switch (GET_WM_COMMAND_ID(wParam, lParam))
        {
        case IDOK:
            // Not the click or key that was meant for the window the dialog came up over.
            if (p->dwDelay == 0 || (p->dwActive && GetTickCount() - p->dwActive > p->dwDelay))
            {
                EndDialog(hdlg, 0);
            }
            return TRUE;

        case IDCANCEL:
            EndDialog(hdlg, 1);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

static BOOL
AskElevation(HWND hwnd, LPCWSTR pwzFrom, LPCWSTR pwzTo, DWORD dwZoneTo)
{
    ELEVATION e;
    ULONG_PTR ulCookie = 0;
    HKEY      hkey;
    DWORD     dw, cb = sizeof(dw), dwType;
    INT_PTR   iResult;

    e.pwzFrom = pwzFrom;
    e.pwzTo = pwzTo;
    e.dwZoneTo = dwZoneTo;
    e.dwActive = 0;
    e.dwDelay = max(GetDoubleClickTime(), 300);
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Internet Settings", 0,
                      KEY_QUERY_VALUE, &hkey) == ERROR_SUCCESS)
    {
        if (RegQueryValueExW(hkey, L"SecurityDialogActivationDelay", NULL, &dwType, (LPBYTE)&dw, &cb) == ERROR_SUCCESS
            && dwType == REG_DWORD)
        {
            e.dwDelay = dw;
        }
        RegCloseKey(hkey);
    }
    SHActivateContext(&ulCookie);
    iResult = DialogBoxParamW(g_hInst, MAKEINTRESOURCEW(IDD_ELEVATE), hwnd, ElevationDlgProc, (LPARAM)&e);
    if (ulCookie)
    {
        SHDeactivateContext(ulCookie);
    }
    return iResult == 0;
}

STDAPI
CoInternetIsFeatureZoneElevationEnabled(LPCWSTR pwzFrom, LPCWSTR pwzTo, IInternetSecurityManager *pSecMgr, DWORD dwFlags)
{
    DWORD dwPolicy;

    if (FAILED(PolicyForUrl(ZONE_ELEVATION, dwFlags, pwzTo, &pSecMgr, &dwPolicy)))
    {
        return DefaultOf(ZONE_ELEVATION);
    }
    if (GetUrlPolicyPermissions(dwPolicy) == URLPOLICY_QUERY && pwzFrom && pwzTo)
    {
        IInternetSecurityMgrSite *pSite = NULL;
        DWORD dwZoneFrom = URLZONE_UNTRUSTED, dwZoneTo = 0;
        HWND  hwnd = NULL;
        BOOL  fAsk = TRUE;

        pSecMgr->MapUrlToZone(pwzFrom, &dwZoneFrom, 0);
        pSecMgr->MapUrlToZone(pwzTo, &dwZoneTo, 0);
        pSecMgr->GetSecuritySite(&pSite);
        if (pSite)
        {
            HRESULT hr = pSite->GetWindow(&hwnd);

            if (hr == S_FALSE && hwnd == (HWND)INVALID_HANDLE_VALUE)
            {
                fAsk = FALSE;       // the host wants no questions
            }
            else if (FAILED(hr))
            {
                hwnd = NULL;
            }
            pSite->EnableModeless(FALSE);
        }
        dwPolicy = fAsk && AskElevation(hwnd, pwzFrom, pwzTo, dwZoneTo) ? URLPOLICY_ALLOW : URLPOLICY_DISALLOW;
        if (pSite)
        {
            pSite->EnableModeless(TRUE);
            pSite->Release();
        }
    }
    return GetUrlPolicyPermissions(dwPolicy) != URLPOLICY_ALLOW ? S_OK : S_FALSE;
}

// The registry has other settings: this process reads them again, and the counter all processes share says so.
STDAPI
CoInternetFeatureSettingsChanged()
{
    LPDWORD lpdwCounter;

    s_fKnown = FALSE;
    lpdwCounter = (LPDWORD)g_SharedMem.GetPtr(SM_FEATURECHANGE_COUNTER);
    if (lpdwCounter)
    {
        InterlockedIncrement((LONG *)lpdwCounter);
    }
    return S_OK;
}
