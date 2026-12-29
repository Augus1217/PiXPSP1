/*
 * sp3.c: CheckXForestLogon, which userenv.dll has by name since Service Pack 2: whether a user belongs to another
 * forest than this computer. Written for the port from the behaviour of Service Pack 3's.
 *
 * S_OK: the same forest, a computer without a domain or in one of NT 4.0, or a policy says not to look. S_FALSE:
 * another forest. (Service Pack 3 refuses a roaming profile and the policy scripts to such a user; the rest of this
 * userenv is SP1's and does not ask.)
 */
#include "uenv.h"
#include <dsgetdc.h>

typedef DWORD (WINAPI *PFNENUMTRUSTS)(LPWSTR, ULONG, PDS_DOMAIN_TRUSTSW *, PULONG);
typedef NET_API_STATUS (WINAPI *PFNBUFFERFREE)(LPVOID);
typedef BOOL (WINAPI *PFNNAMECOMPARE)(LPCWSTR, LPCWSTR);

/* the DNS name of the user's domain, by LocalAlloc; NULL: last error */
static LPWSTR UserDomainDnsName(HANDLE hToken)
{
    HANDLE hOldToken;
    LPWSTR pszName, psz;

    if (!ImpersonateUser(hToken, &hOldToken))
        return NULL;
    pszName = MyGetUserName(NameDnsDomain);     // domain\user
    if (!RevertToUser(&hOldToken))
    {
        DWORD dwErr = GetLastError();
        if (pszName)
            LocalFree(pszName);
        SetLastError(dwErr);
        return NULL;
    }
    if (!pszName)
        return NULL;
    psz = wcschr(pszName, L'\\');
    if (!psz)
    {
        LocalFree(pszName);
        SetLastError(ERROR_INVALID_DATA);
        return NULL;
    }
    *psz = 0;
    return pszName;
}

static DWORD CheckUserInMachineForest(HANDLE hToken, BOOL *pfInForest)
{
    HMODULE hNetApi, hDnsApi;
    PFNENUMTRUSTS pfnEnum;
    PFNBUFFERFREE pfnFree;
    PFNNAMECOMPARE pfnCompare;
    PDS_DOMAIN_TRUSTSW pTrusts;
    LPWSTR pszDomain;
    ULONG c, i;
    DWORD dwErr;

    *pfInForest = FALSE;
    if (!hToken)
        return ERROR_INVALID_PARAMETER;

    pszDomain = UserDomainDnsName(hToken);
    if (!pszDomain)
        return GetLastError();

    dwErr = ERROR_PROC_NOT_FOUND;
    hNetApi = LoadLibraryW(L"netapi32.dll");
    hDnsApi = LoadLibraryW(L"dnsapi.dll");
    if (hNetApi && hDnsApi)
    {
        pfnEnum = (PFNENUMTRUSTS)GetProcAddress(hNetApi, "DsEnumerateDomainTrustsW");
        pfnFree = (PFNBUFFERFREE)GetProcAddress(hNetApi, "NetApiBufferFree");
        pfnCompare = (PFNNAMECOMPARE)GetProcAddress(hDnsApi, "DnsNameCompare_W");
        if (pfnEnum && pfnFree && pfnCompare)
        {
            pTrusts = NULL;
            c = 0;
            dwErr = pfnEnum(NULL, DS_DOMAIN_IN_FOREST, &pTrusts, &c);
            if (dwErr == NO_ERROR)
            {
                for (i = 0; i < c && !*pfInForest; i++)
                    *pfInForest = pfnCompare(pszDomain, pTrusts[i].DnsDomainName);
                if (pTrusts)
                    pfnFree(pTrusts);
            }
        }
    }
    else
        dwErr = GetLastError();

    if (hDnsApi)
        FreeLibrary(hDnsApi);
    if (hNetApi)
        FreeLibrary(hNetApi);
    LocalFree(pszDomain);
    return dwErr;
}

HRESULT WINAPI CheckXForestLogon(HANDLE hTokenUser)
{
    HKEY hKey;
    DWORD dwAllow = 0, cb, dwType, dwErr;
    int iRole;
    BOOL fInForest;

    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Policies\\Microsoft\\Windows\\System", 0, KEY_READ, &hKey) == ERROR_SUCCESS)
    {
        cb = sizeof(dwAllow);
        if (RegQueryValueExW(hKey, L"AllowX-ForestPolicy-and-RUP", NULL, &dwType, (LPBYTE)&dwAllow, &cb) != ERROR_SUCCESS)
            dwAllow = 0;
        RegCloseKey(hKey);
        if (dwAllow)
            return S_OK;
    }

    if (!GetMachineRole(&iRole))
    {
        dwErr = GetLastError();
        return HRESULT_FROM_WIN32(dwErr);
    }
    if (iRole < 2)                              // on its own, or in a domain of NT 4.0
        return S_OK;

    dwErr = CheckUserInMachineForest(hTokenUser, &fInForest);
    if (dwErr != ERROR_SUCCESS)
        return HRESULT_FROM_WIN32(dwErr);
    return fInForest ? S_OK : S_FALSE;
}
