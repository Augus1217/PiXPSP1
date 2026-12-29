/*
 * compat.cxx: CompatFlagsFromClsid and InstallFlash of the urlmon.dll of XP SP2 and SP3, written for the port from the
 * behaviour of SP3's.
 */
#include "zonepch.h"
#pragma hdrstop

typedef struct _COMPAT_ENTRY
{
    CLSID clsid;
    DWORD dwCompatFlags;
    DWORD dwMiscStatusFlags;
    struct _COMPAT_ENTRY *pNext;
} COMPAT_ENTRY;

static COMPAT_ENTRY * volatile s_pCompat;       // what was asked for in this process, never freed

// a value of a control: a DWORD, or the same as text, "0x...", as older .inf files wrote it
static void ReadCompatValue(HKEY hkey, LPCSTR pszValue, DWORD *pdw)
{
    union { DWORD dw; char sz[12]; } value;
    DWORD dwType, cb = sizeof(value) - 1;

    ZeroMemory(&value, sizeof(value));
    if (RegQueryValueExA(hkey, pszValue, NULL, &dwType, (LPBYTE)&value, &cb) != ERROR_SUCCESS)
        return;
    if (dwType == REG_DWORD)
        *pdw = value.dw;
    else if (dwType == REG_SZ && cb > 2)
        *pdw = strtoul(value.sz + 2, NULL, 16);
}

// The flags the registry has for an ActiveX control (0x400: Internet Explorer must not start it). S_FALSE: it has none,
// but S_OK when the same control is asked for again, as in SP3, which remembers the answer and not that.
STDAPI CompatFlagsFromClsid(REFCLSID rclsid, LPDWORD pdwCompatFlags, LPDWORD pdwMiscStatusFlags)
{
    COMPAT_ENTRY *pEntry;
    HKEY hkeyRoot = NULL, hkeyClsid = NULL;
    char szClsid[40];
    WCHAR wzClsid[40];
    HRESULT hr;
    LONG lError;
    const CLSID * volatile pclsid = &rclsid;    // a caller in C may give NULL

    if (pclsid == NULL || pdwCompatFlags == NULL || pdwMiscStatusFlags == NULL)
        return E_INVALIDARG;

    for (pEntry = s_pCompat; pEntry != NULL; pEntry = pEntry->pNext)
    {
        if (IsEqualCLSID(pEntry->clsid, rclsid))
        {
            *pdwCompatFlags = pEntry->dwCompatFlags;
            *pdwMiscStatusFlags = pEntry->dwMiscStatusFlags;
            return S_OK;
        }
    }

    *pdwCompatFlags = 0;
    *pdwMiscStatusFlags = 0;
    lError = RegOpenKeyExA(HKEY_LOCAL_MACHINE, "Software\\Microsoft\\Internet Explorer\\ActiveX Compatibility", 0,
                           KEY_READ, &hkeyRoot);
    if (lError != ERROR_SUCCESS)
        return HRESULT_FROM_WIN32(lError);

    StringFromGUID2(rclsid, wzClsid, sizeof(wzClsid) / sizeof(wzClsid[0]));
    WideCharToMultiByte(CP_ACP, 0, wzClsid, -1, szClsid, sizeof(szClsid), NULL, NULL);
    if (RegOpenKeyExA(hkeyRoot, szClsid, 0, KEY_READ, &hkeyClsid) == ERROR_SUCCESS)
    {
        ReadCompatValue(hkeyClsid, "Compatibility Flags", pdwCompatFlags);
        ReadCompatValue(hkeyClsid, "MiscStatus Flags", pdwMiscStatusFlags);
        RegCloseKey(hkeyClsid);
        hr = S_OK;
    }
    else
        hr = S_FALSE;
    RegCloseKey(hkeyRoot);

    pEntry = (COMPAT_ENTRY *)HeapAlloc(GetProcessHeap(), 0, sizeof(*pEntry));
    if (pEntry != NULL)
    {
        pEntry->clsid = rclsid;
        pEntry->dwCompatFlags = *pdwCompatFlags;
        pEntry->dwMiscStatusFlags = *pdwMiscStatusFlags;
        do
            pEntry->pNext = s_pCompat;
        while (InterlockedCompareExchangePointer((PVOID *)&s_pCompat, pEntry, pEntry->pNext) != pEntry->pNext);
    }
    return hr;
}

// "6,0,79,0" as one number; FALSE for anything but four parts at most of digits
static BOOL ReadVersion(LPCWSTR pwz, ULONGLONG *pullVersion)
{
    WORD aw[4] = { 0, 0, 0, 0 };
    int i = 0;

    for (; *pwz != L'\0'; pwz++)
    {
        if (*pwz == L',')
        {
            if (++i >= 4)
                return FALSE;
        }
        else if (*pwz >= L'0' && *pwz <= L'9')
            aw[i] = (WORD)(aw[i] * 10 + (*pwz - L'0'));
        else
            return FALSE;
    }
    *pullVersion = ((ULONGLONG)aw[0] << 48) | ((ULONGLONG)aw[1] << 32) | ((ULONGLONG)aw[2] << 16) | aw[3];
    return TRUE;
}

// rundll32 urlmon.dll,InstallFlash VERSION: the update of the Flash player Windows came with. Where the machine has a
// player no newer than VERSION, swflash.inf of the Windows folder installs. The port ships neither, and then this does
// nothing, like SP3 on a machine whose player is newer or gone.
STDAPI_(int) InstallFlash(HWND hwnd, HINSTANCE hinst, LPSTR pszCmdLine, int nShow)
{
    WCHAR wzOffered[50], wzInstalled[50];
    char szInf[MAX_PATH], szSection[MAX_PATH + 32];
    DWORD cb = sizeof(wzInstalled);
    ULONGLONG ullOffered, ullInstalled;
    HRESULT (WINAPI *pfnLaunch)(HWND, HINSTANCE, LPSTR, int);
    HMODULE hmod;

    wzOffered[0] = L'\0';
    if (pszCmdLine != NULL && !MultiByteToWideChar(CP_ACP, 0, pszCmdLine, -1, wzOffered, 50))
        wzOffered[0] = L'\0';

    if (SHGetValueW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Active Setup\\Installed Components\\"
                    L"{D27CDB6E-AE6D-11cf-96B8-444553540000}", L"Version", NULL, wzInstalled, &cb) != ERROR_SUCCESS ||
        !ReadVersion(wzInstalled, &ullInstalled) || !ReadVersion(wzOffered, &ullOffered) || ullInstalled > ullOffered)
        return 0;

    hmod = LoadLibraryA("advpack.dll");
    if (hmod != NULL)
    {
        *(FARPROC *)&pfnLaunch = GetProcAddress(hmod, "LaunchINFSectionEx");
        if (pfnLaunch != NULL)
        {
            GetWindowsDirectoryA(szInf, MAX_PATH);
            PathCombineA(szInf, szInf, "inf\\swflash.inf");
            wnsprintfA(szSection, sizeof(szSection), "%s,%s%s", szInf, "UpdateInstall", ",,4,N");
            (*pfnLaunch)(hwnd, hinst, szSection, nShow);
        }
        FreeLibrary(hmod);
    }
    return 0;
}
