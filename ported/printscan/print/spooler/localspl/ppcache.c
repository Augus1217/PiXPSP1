/*
 * ppcache.c: the capabilities of print processors that localspl.dll keeps for printers of other computers, since Service
 * Pack 2: SplSetPrintProcCacheData, SplGetPrintProcCacheData, SplEnumPrintProcCacheData, SplDeletePrintProcCacheData.
 * Written for the port from the behaviour of Service Pack 3's.
 *
 * They are for server handles of a cache (SPL_TYPE_CACHE), in which win32spl.dll keeps what it knows of remote printers.
 * Under the printer's key: PrintProcCacheData\<data type>, value PrintProcCaps1, a PRINTPROCESSOR_CAPS_1 (four DWORDs, the
 * same for a 32-bit and a 64-bit caller, so it is not converted). All return a Win32 error.
 */
#include <precomp.h>
#pragma hdrstop
#include "clusspl.h"

#define CACHE_KEY L"PrintProcCacheData"
#define CAPS_VALUE L"PrintProcCaps1"

static BOOL IsCacheHandle(PSPOOL pSpool)
{
    return ValidateSpoolHandle(pSpool, PRINTER_HANDLE_SERVER) && (pSpool->pIniSpooler->SpoolerFlags & SPL_TYPE_CACHE);
}

/*
 * As the service, not the caller: the printer's key, which must be there, and in it the key of the cache. *phToken is for
 * CloseCacheKey, whatever comes back.
 */
static DWORD OpenCacheKey(PSPOOL pSpool, REGSAM sam, BOOL bCreate, HANDLE *phToken, PHKEY phPrinter, PHKEY phCache)
{
    PINIPRINTER pIniPrinter = pSpool->pIniPrinter;
    PINISPOOLER pIniSpooler = pSpool->pIniSpooler;
    DWORD dwErr;

    *phPrinter = *phCache = NULL;
    EnterSplSem();
    INCPRINTERREF(pIniPrinter);
    LeaveSplSem();

    *phToken = RevertToPrinterSelf();
    if (!*phToken && (dwErr = GetLastError()) != ERROR_SUCCESS)
        return dwErr;

    EnterSplSem();
    dwErr = OpenPrinterKey(pIniPrinter, sam, phPrinter, NULL, TRUE);
    LeaveSplSem();
    if (dwErr == ERROR_SUCCESS)
    {
        if (bCreate)
            dwErr = SplRegCreateKey(*phPrinter, CACHE_KEY, 0, sam, NULL, phCache, NULL, pIniSpooler);
        else
            dwErr = SplRegOpenKey(*phPrinter, CACHE_KEY, sam, phCache, pIniSpooler);
    }
    if (dwErr != ERROR_SUCCESS)
        *phCache = NULL;
    return dwErr;
}

static VOID CloseCacheKey(PSPOOL pSpool, HANDLE hToken, HKEY hPrinter, HKEY hCache)
{
    PINIPRINTER pIniPrinter = pSpool->pIniPrinter;

    if (hCache)
        SplRegCloseKey(hCache, pSpool->pIniSpooler);
    EnterSplSem();
    if (hPrinter)
        SplRegCloseKey(hPrinter, pSpool->pIniSpooler);
    DECPRINTERREF(pIniPrinter);
    LeaveSplSem();
    if (hToken)
        ImpersonatePrinterClient(hToken);
}

DWORD SplSetPrintProcCacheData(HANDLE hPrinter, LPWSTR pszDatatype, LPBYTE pCaps, DWORD cbCaps)
{
    PSPOOL pSpool = (PSPOOL)hPrinter;
    PINISPOOLER pIniSpooler;
    HANDLE hToken;
    HKEY hkPrinter, hkCache, hkType;
    DWORD dwErr;

    if (!pszDatatype || !pCaps || cbCaps < sizeof(PRINTPROCESSOR_CAPS_1) || !IsCacheHandle(pSpool))
        return ERROR_INVALID_PARAMETER;
    pIniSpooler = pSpool->pIniSpooler;

    dwErr = OpenCacheKey(pSpool, KEY_READ | KEY_WRITE, TRUE, &hToken, &hkPrinter, &hkCache);
    if (dwErr == ERROR_SUCCESS)
    {
        dwErr = SplRegCreateKey(hkCache, pszDatatype, 0, KEY_READ | KEY_WRITE, NULL, &hkType, NULL, pIniSpooler);
        if (dwErr == ERROR_SUCCESS)
        {
            dwErr = SplRegSetValue(hkType, CAPS_VALUE, REG_BINARY, pCaps, sizeof(PRINTPROCESSOR_CAPS_1), pIniSpooler);
            SplRegCloseKey(hkType, pIniSpooler);
        }
    }
    CloseCacheKey(pSpool, hToken, hkPrinter, hkCache);
    return dwErr;
}

DWORD SplGetPrintProcCacheData(HANDLE hPrinter, LPWSTR pszDatatype, LPBYTE pCaps, DWORD cbCaps, LPDWORD pcbNeeded)
{
    PSPOOL pSpool = (PSPOOL)hPrinter;
    PINISPOOLER pIniSpooler;
    PRINTPROCESSOR_CAPS_1 Caps;
    HANDLE hToken;
    HKEY hkPrinter, hkCache, hkType;
    DWORD dwErr, dwType, cb = sizeof(Caps);

    if (!pszDatatype || !pcbNeeded || !IsCacheHandle(pSpool))
        return ERROR_INVALID_PARAMETER;
    pIniSpooler = pSpool->pIniSpooler;

    dwErr = OpenCacheKey(pSpool, KEY_READ, FALSE, &hToken, &hkPrinter, &hkCache);
    if (dwErr == ERROR_SUCCESS)
    {
        dwErr = SplRegOpenKey(hkCache, pszDatatype, KEY_READ, &hkType, pIniSpooler);
        if (dwErr == ERROR_SUCCESS)
        {
            dwErr = SplRegQueryValue(hkType, CAPS_VALUE, &dwType, (LPBYTE)&Caps, &cb, pIniSpooler);
            if (dwErr == ERROR_SUCCESS && (dwType != REG_BINARY || cb != sizeof(Caps)))
                dwErr = ERROR_INVALID_DATA;
            SplRegCloseKey(hkType, pIniSpooler);
        }
    }
    CloseCacheKey(pSpool, hToken, hkPrinter, hkCache);
    if (dwErr != ERROR_SUCCESS)
        return dwErr;

    if (!pCaps || cbCaps < sizeof(Caps))
    {
        *pcbNeeded = sizeof(Caps);
        return ERROR_MORE_DATA;
    }
    CopyMemory(pCaps, &Caps, sizeof(Caps));
    return ERROR_SUCCESS;
}

/* The data types there are entries for: an array of strings, it and each of them for the caller to free with FreeSplMem */
DWORD SplEnumPrintProcCacheData(HANDLE hPrinter, LPWSTR **pppszDatatypes, LPDWORD pcDatatypes)
{
    PSPOOL pSpool = (PSPOOL)hPrinter;
    PINISPOOLER pIniSpooler;
    LPWSTR *ppsz = NULL;
    FILETIME ft;
    HANDLE hToken;
    HKEY hkPrinter, hkCache;
    DWORD dwErr, c = 0, cchMax = 0, cch, i;

    if (!pppszDatatypes || !pcDatatypes || !IsCacheHandle(pSpool))
        return ERROR_INVALID_PARAMETER;
    pIniSpooler = pSpool->pIniSpooler;

    dwErr = OpenCacheKey(pSpool, KEY_READ | KEY_WRITE, FALSE, &hToken, &hkPrinter, &hkCache);
    if (dwErr == ERROR_SUCCESS)
        dwErr = SplRegQueryInfoKey(hkCache, &c, &cchMax, NULL, NULL, NULL, NULL, NULL, pIniSpooler);
    if (dwErr == ERROR_SUCCESS)
    {
        *pppszDatatypes = NULL;
        *pcDatatypes = 0;
        ppsz = AllocSplMem(c * sizeof(LPWSTR));
        if (!ppsz)
            dwErr = ERROR_OUTOFMEMORY;
        else
        {
            ZeroMemory(ppsz, c * sizeof(LPWSTR));
            for (i = 0; i < c && dwErr == ERROR_SUCCESS; i++)
            {
                cch = cchMax + 1;
                ppsz[i] = AllocSplMem(cch * sizeof(WCHAR));
                if (ppsz[i])
                    dwErr = SplRegEnumKey(hkCache, i, ppsz[i], &cch, &ft, pIniSpooler);
                else
                    dwErr = ERROR_OUTOFMEMORY;
            }
            if (dwErr == ERROR_SUCCESS)
            {
                *pppszDatatypes = ppsz;
                *pcDatatypes = c;
            }
            else
            {
                for (i = 0; i < c; i++)
                    if (ppsz[i])
                        FreeSplMem(ppsz[i]);
                FreeSplMem(ppsz);
            }
        }
    }
    CloseCacheKey(pSpool, hToken, hkPrinter, hkCache);
    return dwErr;
}

DWORD SplDeletePrintProcCacheData(HANDLE hPrinter, LPWSTR pszDatatype)
{
    PSPOOL pSpool = (PSPOOL)hPrinter;
    HANDLE hToken;
    HKEY hkPrinter, hkCache;
    DWORD dwErr;

    if (!pszDatatype || !IsCacheHandle(pSpool))
        return ERROR_INVALID_PARAMETER;

    dwErr = OpenCacheKey(pSpool, KEY_READ | KEY_WRITE, FALSE, &hToken, &hkPrinter, &hkCache);
    if (dwErr == ERROR_SUCCESS)
        dwErr = SplRegDeleteKey(hkCache, pszDatatype, pSpool->pIniSpooler);
    CloseCacheKey(pSpool, hToken, hkPrinter, hkCache);
    return dwErr;
}
