/*
 * sp3.h: what the functions of Service Pack 2 and 3 in shlwapi need that the headers of XP SP1 do not declare: the
 * flags of SHRegGetValue (reg.c), and the types of AssocGetPerceivedType (sp3.cpp). Values as in the SDK of XP SP2.
 */
#ifndef _SHLWAPI_SP3_H_
#define _SHLWAPI_SP3_H_

typedef DWORD SRRF;

#define SRRF_RT_REG_NONE        0x00000001
#define SRRF_RT_REG_SZ          0x00000002
#define SRRF_RT_REG_EXPAND_SZ   0x00000004      // (only with SRRF_NOEXPAND, but in SRRF_RT_ANY)
#define SRRF_RT_REG_BINARY      0x00000008
#define SRRF_RT_REG_DWORD       0x00000010
#define SRRF_RT_REG_MULTI_SZ    0x00000020
#define SRRF_RT_REG_QWORD       0x00000040
#define SRRF_RT_DWORD           (SRRF_RT_REG_BINARY | SRRF_RT_REG_DWORD)
#define SRRF_RT_QWORD           (SRRF_RT_REG_BINARY | SRRF_RT_REG_QWORD)
#define SRRF_RT_ANY             0x0000ffff

#define SRRF_RM_NORMAL          0x00010000      // only when started so: normally, in safe mode, with networking
#define SRRF_RM_SAFE            0x00020000
#define SRRF_RM_SAFENETWORK     0x00040000

#define SRRF_NOEXPAND           0x10000000
#define SRRF_ZEROONFAILURE      0x20000000

STDAPI_(LONG) SHRegGetValueA(HKEY hkey, LPCSTR pszSubKey, LPCSTR pszValue, SRRF dwFlags, DWORD *pdwType, void *pvData, DWORD *pcbData);
STDAPI_(LONG) SHRegGetValueW(HKEY hkey, LPCWSTR pwszSubKey, LPCWSTR pwszValue, SRRF dwFlags, DWORD *pdwType, void *pvData, DWORD *pcbData);

typedef enum _PerceivedType
{
    PERCEIVED_TYPE_CUSTOM       = -3,           // the name in the registry is none of these
    PERCEIVED_TYPE_UNSPECIFIED  = -2,
    PERCEIVED_TYPE_FOLDER       = -1,
    PERCEIVED_TYPE_UNKNOWN      = 0,
    PERCEIVED_TYPE_TEXT         = 1,
    PERCEIVED_TYPE_IMAGE        = 2,
    PERCEIVED_TYPE_AUDIO        = 3,
    PERCEIVED_TYPE_VIDEO        = 4,
    PERCEIVED_TYPE_COMPRESSED   = 5,
    PERCEIVED_TYPE_DOCUMENT     = 6,
    PERCEIVED_TYPE_SYSTEM       = 7,
    PERCEIVED_TYPE_APPLICATION  = 8
} PERCEIVED;

typedef DWORD PERCEIVEDFLAG;

#define PERCEIVEDFLAG_UNDEFINED     0x0000
#define PERCEIVEDFLAG_SOFTCODED     0x0001      // from the registry
#define PERCEIVEDFLAG_HARDCODED     0x0002      // from the table here
#define PERCEIVEDFLAG_NATIVESUPPORT 0x0004
#define PERCEIVEDFLAG_GDIPLUS       0x0010
#define PERCEIVEDFLAG_WMSDK         0x0020
#define PERCEIVEDFLAG_ZIPFOLDER     0x0040

#endif
