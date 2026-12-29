/*
 * sp3.c: the security of the places Dfs roots are kept in, which netapi32.dll has since Service Pack 2: NetDfsGetSecurity,
 * NetDfsSetSecurity and the same for the containers of stand-alone and domain roots. Written for the port from the
 * behaviour of Service Pack 3's.
 *
 * A stand-alone root is a registry key on its server, a domain root an object under CN=Dfs-Configuration,CN=System of its
 * domain; the security of the root is that of the key or object. What comes back is freed with NetApiBufferFree.
 */
#include <nt.h>
#include <ntrtl.h>
#include <nturtl.h>
#include <windows.h>
#include <stdlib.h>
#include <lm.h>
#include <lmdfs.h>
#include <dsgetdc.h>
#include <winldap.h>

#define ROOTS L"SOFTWARE\\Microsoft\\Dfs\\Roots\\Standalone"
#define MAX_DN 260                      // of an object's name, with the end

extern CRITICAL_SECTION NetDfsApiCriticalSection;

// dfsstub.c and dfsacl.c
NET_API_STATUS DfspGetDfsNameFromEntryPath(LPWSTR wszEntryPath, DWORD cwEntryPath, LPWSTR *ppwszDfsName);
NET_API_STATUS DfspGetMachineNameFromEntryPath(LPWSTR wszEntryPath, DWORD cwEntryPath, LPWSTR *ppwszMachineName);
DWORD DfspLdapOpen(LPWSTR wszDcName, LDAP **ppldap, LPWSTR *pwszObjectName);
DWORD ReadDSObjSecDesc(PLDAP pLDAP, PWSTR pwszObject, SECURITY_INFORMATION SeInfo, PSECURITY_DESCRIPTOR *ppSD, PULONG pcSDSize);
DWORD DfsStampSD(PWSTR pwszObject, ULONG cSDSize, SECURITY_INFORMATION SeInfo, PSECURITY_DESCRIPTOR pSD, PLDAP pLDAP);

// \\server\root, \server\root or server\root
static BOOL ValidPath(LPCWSTR psz)
{
    size_t c;

    if (!psz || !*psz)
        return FALSE;
    c = wcslen(psz);
    return psz[0] != L'\\' || (c > 2 && psz[1] == L'\\') || (c > 1 && psz[1] != L'\\');
}

// the second part of such a path; malloc
static DWORD RootOfPath(LPCWSTR psz, LPWSTR *ppszRoot)
{
    LPCWSTR pszEnd;
    size_t c;

    while (*psz == L'\\')
        psz++;
    psz = wcschr(psz, L'\\');
    if (!psz)
        return ERROR_INVALID_NAME;
    psz++;
    for (pszEnd = psz; *pszEnd && *pszEnd != L'\\'; pszEnd++)
        ;
    c = pszEnd - psz;
    *ppszRoot = malloc((c + 1) * sizeof(WCHAR));
    if (!*ppszRoot)
        return ERROR_NOT_ENOUGH_MEMORY;
    memcpy(*ppszRoot, psz, c * sizeof(WCHAR));
    (*ppszRoot)[c] = 0;
    return NERR_Success;
}

static DWORD OpenServerKey(LPWSTR pszServer, LPCWSTR pszKey, HKEY *phkServer, HKEY *phk)
{
    DWORD dwErr;

    *phkServer = *phk = NULL;
    dwErr = RegConnectRegistryW(pszServer, HKEY_LOCAL_MACHINE, phkServer);
    if (dwErr != ERROR_SUCCESS)
        return dwErr;
    dwErr = RegOpenKeyExW(*phkServer, pszKey, 0, KEY_ALL_ACCESS, phk);
    if (dwErr != ERROR_SUCCESS)
        RegCloseKey(*phkServer);
    return dwErr;
}

static DWORD GetKeySecurity(LPWSTR pszServer, LPCWSTR pszKey, SECURITY_INFORMATION si, PSECURITY_DESCRIPTOR *ppSD, LPDWORD pcb)
{
    HKEY hkServer, hk;
    DWORD dwErr, cb;
    PVOID pSD = NULL;

    dwErr = OpenServerKey(pszServer, pszKey, &hkServer, &hk);
    if (dwErr != ERROR_SUCCESS)
        return dwErr;

    dwErr = RegQueryInfoKeyW(hk, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &cb, NULL);
    while (dwErr == ERROR_SUCCESS)
    {
        dwErr = NetApiBufferAllocate(cb, &pSD);
        if (dwErr != NERR_Success)
        {
            pSD = NULL;
            break;
        }
        dwErr = RegGetKeySecurity(hk, si, pSD, &cb);
        if (dwErr == ERROR_SUCCESS)
        {
            *ppSD = pSD;
            *pcb = cb;
            break;
        }
        NetApiBufferFree(pSD);
        pSD = NULL;
        if (dwErr == ERROR_INSUFFICIENT_BUFFER)     // it grew meanwhile, cb says how much
            dwErr = ERROR_SUCCESS;
    }

    RegCloseKey(hk);
    RegCloseKey(hkServer);
    return dwErr;
}

static DWORD SetKeySecurity(LPWSTR pszServer, LPCWSTR pszKey, SECURITY_INFORMATION si, PSECURITY_DESCRIPTOR pSD)
{
    HKEY hkServer, hk;
    DWORD dwErr;

    dwErr = OpenServerKey(pszServer, pszKey, &hkServer, &hk);
    if (dwErr != ERROR_SUCCESS)
        return dwErr;
    dwErr = RegSetKeySecurity(hk, si, pSD);
    RegCloseKey(hk);
    RegCloseKey(hkServer);
    return dwErr;
}

/* the server and key of a stand-alone root */
static DWORD StdRoot(LPWSTR pszPath, LPWSTR *ppszServer, LPWSTR *ppszKey)
{
    LPWSTR pszRoot;
    DWORD dwErr;

    dwErr = DfspGetMachineNameFromEntryPath(pszPath, (DWORD)wcslen(pszPath), ppszServer);
    if (dwErr != NERR_Success)
        return dwErr;
    dwErr = RootOfPath(pszPath, &pszRoot);
    if (dwErr == NERR_Success)
    {
        *ppszKey = malloc(sizeof(ROOTS L"\\") + wcslen(pszRoot) * sizeof(WCHAR));
        if (*ppszKey)
        {
            wcscpy(*ppszKey, ROOTS L"\\");
            wcscat(*ppszKey, pszRoot);
        }
        else
            dwErr = ERROR_NOT_ENOUGH_MEMORY;        // Service Pack 3 says success here
        free(pszRoot);
    }
    if (dwErr != NERR_Success)
        free(*ppszServer);
    return dwErr;
}

/* the object of a domain's root, or of all its roots (pszRoot NULL), and a connection to the domain's PDC */
static DWORD OpenFtObject(LPWSTR pszDomain, LPWSTR pszRoot, LDAP **ppldap, LPWSTR *ppszObject)
{
    PDOMAIN_CONTROLLER_INFOW pInfo;
    LPWSTR pszContainer, psz;
    size_t c;
    DWORD dwErr;

    dwErr = DsGetDcNameW(NULL, pszDomain, NULL, NULL, DS_FORCE_REDISCOVERY | DS_PDC_REQUIRED, &pInfo);
    if (dwErr != NO_ERROR)
        return dwErr;

    psz = pInfo->DomainControllerName;
    while (*psz == L'\\')
        psz++;
    dwErr = DfspLdapOpen(psz, ppldap, &pszContainer);
    NetApiBufferFree(pInfo);
    if (dwErr != ERROR_SUCCESS)
        return dwErr;

    if (!pszRoot)
    {
        *ppszObject = pszContainer;
        return ERROR_SUCCESS;
    }

    psz = NULL;
    c = 3 + wcslen(pszRoot) + 1 + wcslen(pszContainer);
    if (c > MAX_DN)
        dwErr = ERROR_DS_NAME_TOO_LONG;
    else
    {
        psz = malloc((c + 1) * sizeof(WCHAR));
        if (!psz)
            dwErr = ERROR_OUTOFMEMORY;
        else
        {
            wcscpy(psz, L"CN=");
            wcscat(psz, pszRoot);
            wcscat(psz, L",");
            wcscat(psz, pszContainer);
        }
    }
    free(pszContainer);
    if (dwErr != ERROR_SUCCESS)
        ldap_unbind(*ppldap);
    *ppszObject = psz;
    return dwErr;
}

static DWORD GetFtSecurity(LPWSTR pszDomain, LPWSTR pszRoot, SECURITY_INFORMATION si, PSECURITY_DESCRIPTOR *ppSD, LPDWORD pcb)
{
    LDAP *pldap;
    LPWSTR pszObject;
    PSECURITY_DESCRIPTOR pSD = NULL;
    PVOID pOut;
    ULONG cb = 0;
    DWORD dwErr;

    dwErr = OpenFtObject(pszDomain, pszRoot, &pldap, &pszObject);
    if (dwErr != ERROR_SUCCESS)
        return dwErr;

    dwErr = ReadDSObjSecDesc(pldap, pszObject, si, &pSD, &cb);
    if (dwErr == ERROR_SUCCESS)
    {
        dwErr = NetApiBufferAllocate(cb, &pOut);
        if (dwErr == NERR_Success)
        {
            memcpy(pOut, pSD, cb);
            *ppSD = pOut;
            *pcb = cb;
        }
        free(pSD);
    }
    ldap_unbind(pldap);
    free(pszObject);
    return dwErr;
}

static DWORD SetFtSecurity(LPWSTR pszDomain, LPWSTR pszRoot, SECURITY_INFORMATION si, PSECURITY_DESCRIPTOR pSD)
{
    LDAP *pldap;
    LPWSTR pszObject;
    DWORD dwErr;

    dwErr = OpenFtObject(pszDomain, pszRoot, &pldap, &pszObject);
    if (dwErr != ERROR_SUCCESS)
        return dwErr;
    dwErr = DfsStampSD(pszObject, RtlLengthSecurityDescriptor(pSD), si, pSD, pldap);
    ldap_unbind(pldap);
    free(pszObject);
    return dwErr;
}

/* the kind of a root, DFS_VOLUME_FLAVOR_... */
static DWORD RootFlavor(LPWSTR pszPath, LPDWORD pdwFlavor)
{
    LPBYTE pInfo;
    DWORD dwErr;

    if (!ValidPath(pszPath))
        return ERROR_INVALID_PARAMETER;
    dwErr = NetDfsGetInfo(pszPath, NULL, NULL, 2, &pInfo);
    if (dwErr != NERR_Success)
        return dwErr;
    *pdwFlavor = ((PDFS_INFO_2)pInfo)->State & DFS_VOLUME_FLAVORS;
    NetApiBufferFree(pInfo);
    return NERR_Success;
}

NET_API_STATUS NET_API_FUNCTION NetDfsGetSecurity(LPWSTR pszPath, SECURITY_INFORMATION si, PSECURITY_DESCRIPTOR *ppSD,
    LPDWORD pcb)
{
    LPWSTR pszServer, pszName;
    DWORD dwErr, dwFlavor;

    dwErr = RootFlavor(pszPath, &dwFlavor);
    if (dwErr != NERR_Success)
        return dwErr;

    EnterCriticalSection(&NetDfsApiCriticalSection);
    if (dwFlavor == DFS_VOLUME_FLAVOR_STANDALONE)
    {
        dwErr = StdRoot(pszPath, &pszServer, &pszName);
        if (dwErr == NERR_Success)
        {
            dwErr = GetKeySecurity(pszServer, pszName, si, ppSD, pcb);
            free(pszServer);
            free(pszName);
        }
    }
    else if (dwFlavor == DFS_VOLUME_FLAVOR_AD_BLOB)
    {
        dwErr = DfspGetDfsNameFromEntryPath(pszPath, (DWORD)wcslen(pszPath), &pszServer);
        if (dwErr == NERR_Success)
        {
            dwErr = RootOfPath(pszPath, &pszName);
            if (dwErr == NERR_Success)
            {
                dwErr = GetFtSecurity(pszServer, pszName, si, ppSD, pcb);
                free(pszName);
            }
            free(pszServer);
        }
    }
    else
        dwErr = ERROR_NOT_SUPPORTED;
    LeaveCriticalSection(&NetDfsApiCriticalSection);
    return dwErr;
}

NET_API_STATUS NET_API_FUNCTION NetDfsSetSecurity(LPWSTR pszPath, SECURITY_INFORMATION si, PSECURITY_DESCRIPTOR pSD)
{
    LPWSTR pszServer, pszName;
    DWORD dwErr, dwFlavor;

    dwErr = RootFlavor(pszPath, &dwFlavor);
    if (dwErr != NERR_Success)
        return dwErr;

    EnterCriticalSection(&NetDfsApiCriticalSection);
    if (dwFlavor == DFS_VOLUME_FLAVOR_STANDALONE)
    {
        dwErr = StdRoot(pszPath, &pszServer, &pszName);
        if (dwErr == NERR_Success)
        {
            dwErr = SetKeySecurity(pszServer, pszName, si, pSD);
            free(pszServer);
            free(pszName);
        }
    }
    else if (dwFlavor == DFS_VOLUME_FLAVOR_AD_BLOB)
    {
        dwErr = DfspGetDfsNameFromEntryPath(pszPath, (DWORD)wcslen(pszPath), &pszServer);
        if (dwErr == NERR_Success)
        {
            dwErr = RootOfPath(pszPath, &pszName);
            if (dwErr == NERR_Success)
            {
                dwErr = SetFtSecurity(pszServer, pszName, si, pSD);
                free(pszName);
            }
            free(pszServer);
        }
    }
    else
        dwErr = ERROR_NOT_SUPPORTED;
    LeaveCriticalSection(&NetDfsApiCriticalSection);
    return dwErr;
}

NET_API_STATUS NET_API_FUNCTION NetDfsGetStdContainerSecurity(LPWSTR pszServer, SECURITY_INFORMATION si,
    PSECURITY_DESCRIPTOR *ppSD, LPDWORD pcb)
{
    DWORD dwErr;

    if (!pszServer || !*pszServer)
        return ERROR_INVALID_PARAMETER;
    EnterCriticalSection(&NetDfsApiCriticalSection);
    dwErr = GetKeySecurity(pszServer, ROOTS, si, ppSD, pcb);
    LeaveCriticalSection(&NetDfsApiCriticalSection);
    return dwErr;
}

NET_API_STATUS NET_API_FUNCTION NetDfsSetStdContainerSecurity(LPWSTR pszServer, SECURITY_INFORMATION si,
    PSECURITY_DESCRIPTOR pSD)
{
    DWORD dwErr;

    if (!pszServer || !*pszServer)
        return ERROR_INVALID_PARAMETER;
    EnterCriticalSection(&NetDfsApiCriticalSection);
    dwErr = SetKeySecurity(pszServer, ROOTS, si, pSD);
    LeaveCriticalSection(&NetDfsApiCriticalSection);
    return dwErr;
}

NET_API_STATUS NET_API_FUNCTION NetDfsGetFtContainerSecurity(LPWSTR pszDomain, SECURITY_INFORMATION si,
    PSECURITY_DESCRIPTOR *ppSD, LPDWORD pcb)
{
    DWORD dwErr;

    if (!pszDomain || !*pszDomain)
        return ERROR_INVALID_PARAMETER;
    EnterCriticalSection(&NetDfsApiCriticalSection);
    dwErr = GetFtSecurity(pszDomain, NULL, si, ppSD, pcb);
    LeaveCriticalSection(&NetDfsApiCriticalSection);
    return dwErr;
}

NET_API_STATUS NET_API_FUNCTION NetDfsSetFtContainerSecurity(LPWSTR pszDomain, SECURITY_INFORMATION si,
    PSECURITY_DESCRIPTOR pSD)
{
    DWORD dwErr;

    if (!pszDomain || !*pszDomain)
        return ERROR_INVALID_PARAMETER;
    EnterCriticalSection(&NetDfsApiCriticalSection);
    dwErr = SetFtSecurity(pszDomain, NULL, si, pSD);
    LeaveCriticalSection(&NetDfsApiCriticalSection);
    return dwErr;
}
