//+------------------------------------------------------------
//
// File:        syssd.cxx
//
// Contents:    CoGetSystemSecurityPermissions of Service Pack 2 of
//              Windows XP: the security descriptors of this machine
//              for launching and for calling COM servers
//
// Functions:   CoGetSystemSecurityPermissions
//
// Notes:       The service of DCOM of Service Pack 2 reads these and
//              hands them to each process. That of the port is that
//              of Service Pack 1, so they are read here. A limit of
//              the machine is reported and, as in Service Pack 1,
//              not enforced.
//
//-------------------------------------------------------------
#include <ole2int.h>
#include <sddl.h>

#define OLE_KEY     L"SOFTWARE\\Microsoft\\Ole"
#define POLICY_KEY  L"SOFTWARE\\Policies\\Microsoft\\Windows NT\\DCOM"

//
// The value of each descriptor by its number, COMSD of objbase.h, and
// the descriptor where the registry has none.
//

static const struct
{
    LPCWSTR pwszValue;
    BOOL    fPolicy;        // a limit, which the policy may set
    LPCWSTR pwszDefault;
}
s_Descriptors[] =
{
    { L"DefaultLaunchPermission",  FALSE, L"O:BAG:BAD:(A;;0x1f;;;BA)(A;;0xb;;;IU)(A;;0xb;;;SY)" },
    { L"DefaultAccessPermission",  FALSE, L"O:BAG:BAD:(A;;0x7;;;PS)(A;;0x3;;;SY)" },
    { L"MachineLaunchRestriction", TRUE,  L"O:BAG:BAD:(A;;0x1f;;;BA)(A;;0xb;;;WD)" },
    { L"MachineAccessRestriction", TRUE,  L"O:BAG:BAD:(A;;0x7;;;WD)(A;;0x3;;;AN)" }
};

//+------------------------------------------------------------
//
// Function:    IsUsable
//
// Synopsis:    Whether a descriptor is one COM takes: valid, with an
//              owner and a group, and with rights that are either all
//              of the old kind (COM_RIGHTS_EXECUTE alone) or all of
//              the new (local or remote named)
//
//-------------------------------------------------------------
static BOOL IsUsable(PSECURITY_DESCRIPTOR psd)
{
    PSID pOwner = NULL, pGroup = NULL;
    PACL pDacl = NULL;
    BOOL fDefaulted, fPresent = FALSE, fOld = FALSE, fNew = FALSE;

    if (!IsValidSecurityDescriptor(psd) ||
        !GetSecurityDescriptorOwner(psd, &pOwner, &fDefaulted) || pOwner == NULL ||
        !GetSecurityDescriptorGroup(psd, &pGroup, &fDefaulted) || pGroup == NULL ||
        !GetSecurityDescriptorDacl(psd, &fPresent, &pDacl, &fDefaulted))
        return FALSE;

    if (!fPresent || pDacl == NULL)
        return TRUE;

    for (DWORD i = 0; i < pDacl->AceCount; i++)
    {
        PACCESS_ALLOWED_ACE pAce;

        if (!GetAce(pDacl, i, (LPVOID *) &pAce) || !(pAce->Mask & 1))
            return FALSE;
        if (pAce->Mask & 0x1e)
            fNew = TRUE;
        else
            fOld = TRUE;
    }
    return !(fOld && fNew);
}

//+------------------------------------------------------------
//
// Function:    ReadDescriptor
//
// Synopsis:    A value of the registry as a descriptor: the bytes of
//              one or, of a policy, its text
//
//-------------------------------------------------------------
static PSECURITY_DESCRIPTOR ReadDescriptor(LPCWSTR pwszKey, LPCWSTR pwszValue, BOOL fText)
{
    PSECURITY_DESCRIPTOR psd = NULL;
    HKEY hKey;
    DWORD cb = 0, dwType;
    LPWSTR pBytes;

    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, pwszKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS)
        return NULL;

    if (RegQueryValueExW(hKey, pwszValue, NULL, &dwType, NULL, &cb) == ERROR_SUCCESS &&
        (pBytes = (LPWSTR) LocalAlloc(LPTR, cb + sizeof(WCHAR))) != NULL)
    {
        if (RegQueryValueExW(hKey, pwszValue, NULL, &dwType, (LPBYTE) pBytes, &cb) == ERROR_SUCCESS)
        {
            if (fText)
            {
                if (dwType == REG_SZ && *pBytes != L'\0' &&
                    !ConvertStringSecurityDescriptorToSecurityDescriptorW(pBytes, SDDL_REVISION_1, &psd, NULL))
                    psd = NULL;
            }
            else if (dwType == REG_BINARY && cb >= sizeof(SECURITY_DESCRIPTOR_RELATIVE))
            {
                psd = pBytes;
                pBytes = NULL;
            }
        }
        if (pBytes != NULL)
            LocalFree(pBytes);
    }
    RegCloseKey(hKey);

    if (psd != NULL && !IsUsable(psd))
    {
        LocalFree(psd);
        psd = NULL;
    }
    return psd;
}

//+------------------------------------------------------------
//
// Function:    CoGetSystemSecurityPermissions
//
// Synopsis:    One of the four descriptors, self-relative
//
// Arguments:   [comSDType] - 0 launch, 1 access, 2 limit of launch,
//                            3 limit of access
//              [ppSD]      - receives it; the caller frees it with
//                            LocalFree
//
//-------------------------------------------------------------
STDAPI CoGetSystemSecurityPermissions(int comSDType, PSECURITY_DESCRIPTOR *ppSD)
{
    if (ppSD == NULL || comSDType < 0 || comSDType >= (int)(sizeof(s_Descriptors) / sizeof(s_Descriptors[0])))
        return E_INVALIDARG;

    *ppSD = NULL;
    if (s_Descriptors[comSDType].fPolicy)
        *ppSD = ReadDescriptor(POLICY_KEY, s_Descriptors[comSDType].pwszValue, TRUE);
    if (*ppSD == NULL)
        *ppSD = ReadDescriptor(OLE_KEY, s_Descriptors[comSDType].pwszValue, FALSE);
    if (*ppSD == NULL &&
        !ConvertStringSecurityDescriptorToSecurityDescriptorW(s_Descriptors[comSDType].pwszDefault, SDDL_REVISION_1,
                                                              ppSD, NULL))
    {
        *ppSD = NULL;
        return E_OUTOFMEMORY;
    }
    return S_OK;
}
