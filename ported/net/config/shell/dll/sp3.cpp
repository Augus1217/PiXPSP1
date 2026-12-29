/*
 * sp3.cpp: functions netshell exports from Service Pack 2 and 3 on. They turn what a connection says of itself
 * (status, media, characteristics) into one "extended status", and that into the words the Network Connections
 * folder shows.
 *
 * Written from what SP3's x86 code does. The states "limited or no connectivity" come from two characteristics
 * that netman sets there after it has checked the addresses of a connection. The port's netman has no such check:
 * the states are understood here but no connection of the port reports them, and HrIsIpStateCheckingEnabled says
 * so. RaiseSupportDialog, the window that explains those states, is left out for the same reason.
 */
#include "pch.h"
#pragma hdrstop
#include "nsbase.h"
#include "nsres.h"
#include "netshell.h"
#include "ncnetcon.h"
#include "ncui.h"
#include <netconp.h>
#include "foldinc.h"
#include "..\folder\confold.h"
#include "..\folder\foldglob.h"

typedef enum tagNETCON_EXTENDED_STATUS
{
    NCES_DISCONNECTED,
    NCES_CONNECTING,
    NCES_CONNECTED,
    NCES_DISCONNECTING,
    NCES_HARDWARE_NOT_PRESENT,
    NCES_HARDWARE_DISABLED,
    NCES_HARDWARE_MALFUNCTION,
    NCES_MEDIA_DISCONNECTED,
    NCES_AUTHENTICATING,
    NCES_AUTHENTICATION_FAILED,
    NCES_INVALID_ADDRESS,
    NCES_CREDENTIALS_REQUIRED,
    NCES_NO_TEXT,                   // no status gives it and it has no words
    NCES_DISABLED,
    NCES_ENABLING,
    NCES_DISABLING,
    NCES_WIRELESS_DISCONNECTED,
    NCES_ACQUIRING,
    NCES_NO_ADDRESS
} NETCON_EXTENDED_STATUS;

// characteristics of Service Pack 2, beyond those of netcon.idl
#define NCCF_IP_CHECKED     0x00100000
#define NCCF_NO_ADDRESS     0x00200000
#define NCCF_ACQUIRING        0x00400000

#define NCSM_OF_CM          9       // SP2 has one more kind of sub media, after NCSM_CM; it is never "disabled"

static const USHORT StatusText[] =
{
    IDS_CONFOLD_STATUS_DISCONNECTED,
    IDS_CONFOLD_STATUS_CONNECTING,
    IDS_CONFOLD_STATUS_CONNECTED,
    IDS_CONFOLD_STATUS_DISCONNECTING,
    IDS_CONFOLD_STATUS_HARDWARE_NOT_PRESENT,
    IDS_CONFOLD_STATUS_HARDWARE_DISABLED,
    IDS_CONFOLD_STATUS_HARDWARE_MALFUNCTION,
    IDS_CONFOLD_STATUS_MEDIA_DISCONNECTED,
    IDS_CONFOLD_STATUS_AUTHENTICATING,
    IDS_CONFOLD_STATUS_AUTHENTICATION_FAILED,
    0,                              // NCES_INVALID_ADDRESS, below
    IDS_CONFOLD_STATUS_CREDENTIALS_REQUIRED,
    0,
    IDS_CONFOLD_STATUS_DISABLED,
    IDS_CONFOLD_STATUS_ENABLING,
    IDS_CONFOLD_STATUS_DISCONNECTING,
    0,                              // NCES_WIRELESS_DISCONNECTED, NCES_ACQUIRING, NCES_NO_ADDRESS: below
    0,
    0
};

static NETCON_EXTENDED_STATUS CheckedStatus(DWORD dwCharacteristics)
{
    if (dwCharacteristics & NCCF_ACQUIRING)
    {
        return NCES_ACQUIRING;
    }

    return (dwCharacteristics & NCCF_NO_ADDRESS) ? NCES_NO_ADDRESS : NCES_CONNECTED;
}

EXTERN_C
HRESULT APIENTRY HrGetExtendedStatusFromNCS(NETCON_STATUS ncs, NETCON_MEDIATYPE ncm, NETCON_SUBMEDIATYPE ncsm,
                                            DWORD dwCharacteristics, BOOL * pfChecked, NETCON_EXTENDED_STATUS * pnces)
{
    BOOL fLan = (NCM_LAN == ncm) && (NCSM_OF_CM != (int) ncsm);

    *pfChecked = (dwCharacteristics & NCCF_IP_CHECKED) != 0;

    switch (ncs)
    {
    case NCS_DISCONNECTED:
        *pnces = ((NCM_LAN == ncm) || (NCM_BRIDGE == ncm) || (NCM_SHAREDACCESSHOST_LAN == ncm)) ?
                 NCES_DISABLED : NCES_DISCONNECTED;
        break;

    case NCS_CONNECTING:
        *pnces = fLan ? NCES_ENABLING : NCES_CONNECTING;
        break;

    case NCS_CONNECTED:
        *pnces = ((NCM_LAN == ncm) && ((NCSM_LAN == ncsm) || (NCSM_WIRELESS == ncsm))) ?
                 CheckedStatus(dwCharacteristics) : NCES_CONNECTED;
        break;

    case NCS_AUTHENTICATION_SUCCEEDED:
        *pnces = CheckedStatus(dwCharacteristics);
        break;

    case NCS_DISCONNECTING:
        *pnces = fLan ? NCES_DISABLING : NCES_DISCONNECTING;
        break;

    case NCS_HARDWARE_NOT_PRESENT:
        *pnces = NCES_HARDWARE_NOT_PRESENT;
        break;

    case NCS_HARDWARE_DISABLED:
        *pnces = NCES_HARDWARE_DISABLED;
        break;

    case NCS_HARDWARE_MALFUNCTION:
        *pnces = NCES_HARDWARE_MALFUNCTION;
        break;

    case NCS_MEDIA_DISCONNECTED:
        if ((NCM_LAN == ncm) && (NCSM_WIRELESS == ncsm))
        {
            *pnces = NCES_WIRELESS_DISCONNECTED;
        }
        else
        {
            *pnces = ((NCM_LAN == ncm) && !fLan) ? NCES_DISCONNECTED : NCES_MEDIA_DISCONNECTED;
        }
        break;

    case NCS_AUTHENTICATING:
        *pnces = NCES_AUTHENTICATING;
        break;

    case NCS_AUTHENTICATION_FAILED:
        *pnces = NCES_AUTHENTICATION_FAILED;
        break;

    case NCS_INVALID_ADDRESS:
        *pnces = NCES_INVALID_ADDRESS;
        break;

    case NCS_CREDENTIALS_REQUIRED:
        *pnces = NCES_CREDENTIALS_REQUIRED;
        break;

    default:
        *pnces = NCES_DISCONNECTED;
        break;
    }

    return S_OK;
}

EXTERN_C
HRESULT APIENTRY HrGetNetConExtendedStatusFromGuid(const GUID * pguid, BOOL * pfChecked, NETCON_EXTENDED_STATUS * pnces)
{
    if (NULL == pnces)
    {
        return E_INVALIDARG;
    }

    ConnListEntry cle;
    HRESULT hr = g_ccl.HrFindConnectionByGuid(pguid, cle);

    if (FAILED(hr))
    {
        return hr;
    }

    if (S_OK != hr)
    {
        // no such connection: as one that is not connected
        return HrGetExtendedStatusFromNCS(NCS_DISCONNECTED, NCM_NONE, NCSM_NONE, 0, pfChecked, pnces);
    }

    return HrGetExtendedStatusFromNCS(cle.ccfe.GetNetConStatus(), cle.ccfe.GetNetConMediaType(),
                                      cle.ccfe.GetNetConSubMediaType(), cle.ccfe.GetCharacteristics(),
                                      pfChecked, pnces);
}

EXTERN_C
HRESULT APIENTRY HrGetNetConExtendedStatusFromINetConnection(INetConnection2 * pconn, BOOL * pfChecked,
                                                             NETCON_EXTENDED_STATUS * pnces)
{
    if ((NULL == pconn) || (NULL == pnces))
    {
        return E_INVALIDARG;
    }

    NETCON_PROPERTIES_EX * pProps = NULL;
    HRESULT hr = pconn->GetPropertiesEx(&pProps);

    if (SUCCEEDED(hr))
    {
        hr = HrGetExtendedStatusFromNCS(pProps->ncStatus, pProps->ncMediaType, pProps->ncSubMediaType,
                                        pProps->dwCharacter, pfChecked, pnces);
        SysFreeString(pProps->bstrName);
        SysFreeString(pProps->bstrDeviceName);
        SysFreeString(pProps->bstrPhoneOrHostAddress);
        SysFreeString(pProps->bstrPersistData);
        CoTaskMemFree(pProps);
    }

    return hr;
}

EXTERN_C
NETCON_EXTENDED_STATUS APIENTRY NormalizeExtendedStatus(NETCON_EXTENDED_STATUS nces, BOOL fChecked)
{
    // a connection whose address is not checked (yet) counts as connected
    if (!fChecked && ((NCES_INVALID_ADDRESS == nces) || (NCES_NO_ADDRESS == nces)))
    {
        return NCES_CONNECTED;
    }

    return nces;
}

EXTERN_C
HRESULT APIENTRY HrGetStatusStringFromNetConExtendedStatus(NETCON_EXTENDED_STATUS nces, BOOL fChecked, BSTR * pbstrStatus)
{
    PCWSTR pszStatus = NULL;

    if (NULL == pbstrStatus)
    {
        return E_INVALIDARG;
    }

    nces = NormalizeExtendedStatus(nces, fChecked);

    // (words Service Pack 2 changed or added)
    if ((NCES_INVALID_ADDRESS == nces) || (NCES_NO_ADDRESS == nces))
    {
        pszStatus = L"Limited or no connectivity";
    }
    else if (NCES_ACQUIRING == nces)
    {
        pszStatus = L"Acquiring network address";
    }
    else if (NCES_WIRELESS_DISCONNECTED == nces)
    {
        pszStatus = L"Not connected";
    }
    else if (((DWORD) nces < celems(StatusText)) && (0 != StatusText[nces]))
    {
        pszStatus = SzLoadIds(StatusText[nces]);
    }

    if (NULL == pszStatus)
    {
        return E_FAIL;
    }

    *pbstrStatus = SysAllocString(pszStatus);
    return S_OK;
}

EXTERN_C
HRESULT APIENTRY HrIsIpStateCheckingEnabled(const GUID * pguid)
{
    WCHAR szPath[MAX_PATH];
    WCHAR szGuid[40];
    HKEY  hkey;
    LONG  lr;

    // an adapter that does not exist is told so, as SP3 does
    if (pguid)
    {
        if (!StringFromGUID2(*pguid, szGuid, sizeof(szGuid) / sizeof(szGuid[0])))
        {
            return E_FAIL;
        }

        wsprintfW(szPath,
                  L"System\\CurrentControlSet\\Control\\Network\\{4D36E972-E325-11CE-BFC1-08002BE10318}\\%s\\Connection",
                  szGuid);
        lr = RegOpenKeyExW(HKEY_LOCAL_MACHINE, szPath, 0, KEY_READ, &hkey);
        if (lr != ERROR_SUCCESS)
        {
            return HRESULT_FROM_WIN32(lr);
        }
        RegCloseKey(hkey);
    }

    return S_FALSE;
}
