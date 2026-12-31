//
// espartitionutil.cpp: the keys of the objects of COM+ Events with partitions (shared\espartitionutil.cpp
// of es.dll's tree): "ID-PARTITIONID-APPLICATIONID", each part a GUID string of 38 characters, GUID_NULL
// for an empty one. Written after es.dll of XP SP1 (76b8ca97, 76b8cb11, 76b8cbe0).
//

#include "es.h"

#define GUID_CCH    38

// (PiXP, 2026-12-31: every part of a key is taken up to the length of a GUID in text, which is what the callers'
// buffers of three of them and two dashes hold. The binary appends each part whole, and a subscription whose
// partition ID was put as a longer string wrote behind the buffer of whoever made its key.)

// 76b8cb11
void EsMakePartitionedID(LPCWSTR pszID, LPCWSTR pszPartitionID, LPCWSTR pszApplicationID,
                         LPWSTR pszOut)
{
    ES_CHECK_PTR(pszID, ES_CAT_TIER1);
    ES_CHECK_PTR(pszPartitionID, ES_CAT_TIER1);
    ES_CHECK_PTR(pszApplicationID, ES_CAT_TIER1);
    ES_CHECK_PTR(pszOut, ES_CAT_TIER1);

    LPOLESTR pszNull = NULL;
    StringFromCLSID(GUID_NULL, &pszNull);
    pszOut[0] = L'\0';
    wcsncat(pszOut, pszID, GUID_CCH);
    wcscat(pszOut, L"-");
    wcsncat(pszOut, wcslen(pszPartitionID) > 0 ? pszPartitionID : pszNull, GUID_CCH);
    wcscat(pszOut, L"-");
    wcsncat(pszOut, wcslen(pszApplicationID) > 0 ? pszApplicationID : pszNull, GUID_CCH);
    CoTaskMemFree(pszNull);
}

// 76b8ca97 (the fields are taken by value, as the binary has them: a VT_EMPTY one is GUID_NULL; the
// ID is taken as it is when not empty)
void EsMakePartitionedIDFromFields(PROPVARIANT varID, PROPVARIANT varPartitionID,
                                   PROPVARIANT varApplicationID, LPWSTR pszOut)
{
    LPOLESTR pszNull = NULL;
    StringFromCLSID(GUID_NULL, &pszNull);
    pszOut[0] = L'\0';
    if (varID.vt != VT_EMPTY)
        wcsncat(pszOut, varID.bstrVal, GUID_CCH);
    wcscat(pszOut, L"-");
    wcsncat(pszOut, varPartitionID.vt != VT_EMPTY ? varPartitionID.bstrVal : pszNull, GUID_CCH);
    wcscat(pszOut, L"-");
    wcsncat(pszOut, varApplicationID.vt != VT_EMPTY ? varApplicationID.bstrVal : pszNull, GUID_CCH);
    CoTaskMemFree(pszNull);
}

// 76b8cbe0 (the binary writes the ID part without checking pszID; the partition and the
// application only when the key is long enough to have them)
void EsSplitPartitionedID(LPCWSTR pszKey, LPWSTR pszID, LPWSTR pszPartitionID,
                          LPWSTR pszApplicationID)
{
    size_t cch = wcslen(pszKey);
    // (a key shorter than an identifier: what there is of it. The binary copies 38 characters whatever
    // the key, past its end.)
    memcpy(pszID, pszKey, (cch < GUID_CCH ? cch : GUID_CCH) * sizeof(WCHAR));
    pszID[cch < GUID_CCH ? cch : GUID_CCH] = L'\0';
    if (pszPartitionID != NULL)
    {
        pszPartitionID[0] = L'\0';
        if (cch > GUID_CCH)
        {
            memcpy(pszPartitionID, pszKey + GUID_CCH + 1, GUID_CCH * sizeof(WCHAR));
            pszPartitionID[GUID_CCH] = L'\0';
        }
    }
    if (pszApplicationID != NULL)
    {
        pszApplicationID[0] = L'\0';
        if (cch > 2 * GUID_CCH + 1)
        {
            memcpy(pszApplicationID, pszKey + 2 * (GUID_CCH + 1), GUID_CCH * sizeof(WCHAR));
            pszApplicationID[GUID_CCH] = L'\0';
        }
    }
}
