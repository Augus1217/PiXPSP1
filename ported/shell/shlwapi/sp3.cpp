/*
 * sp3.cpp: functions that shlwapi.dll of Windows XP exports from Service Pack 2 and 3 on: AssocGetPerceivedType,
 * IsCharSpaceA and SHCreateThreadRef. (SHRegGetValue is in reg.c.) Written from what SP3's x86 code does; the object
 * of SHCreateThreadRef is the one browseui has had for itself since SP1, util.cpp there.
 */
#include "priv.h"
#include <w95wraps.h>
#include "sp3.h"

//
// What an extension is taken for. An extension in a list here is that, whatever the
// registry says; any other by HKCR\.ext, PerceivedType.
//

static const LPCWSTR c_rgImage[] = { L".bmp", L".dib", L".emf", L".gif", L".ico", L".jfif", L".jpg", L".jpe", L".jpeg",
                                     L".png", L".rle", L".tif", L".tiff", L".wmf", NULL };
static const LPCWSTR c_rgAudio[] = { L".mp3", L".wav", L".wma", L".mid", L".midi", L".aif", L".aifc", L".aiff", L".au",
                                     L".m3u", L".rmi", L".snd", L".wax", NULL };
static const LPCWSTR c_rgVideo[] = { L".avi", L".asf", L".asx", L".avi", L".IVF", L".m1v", L".mp2", L".mp2v", L".mpa",
                                     L".mpe", L".mpeg", L".mpg", L".mpv2", L".wm", L".wmv", L".wmx", L".wvx", L".dvr-ms", NULL };
static const LPCWSTR c_rgCompressed[] = { L".zip", NULL };
static const LPCWSTR c_rgApplication[] = { L".bas", L".bat", L".cmd", L".com", L".exe", L".hta", L".msi", L".pif",
                                           L".reg", L".scr", L".vb", NULL };
static const LPCWSTR c_rgNone[] = { NULL };

typedef struct
{
    PERCEIVED ptype;
    PERCEIVEDFLAG flagSoft;             // when the name was found in the registry
    LPCWSTR pszType;
    const LPCWSTR *prgExt;
    PERCEIVEDFLAG flagHard;             // when the extension is in the list
} PERCEIVEDTYPE;

static const PERCEIVEDTYPE c_rgPerceived[] =
{
    { PERCEIVED_TYPE_IMAGE,       PERCEIVEDFLAG_SOFTCODED, L"image",       c_rgImage,
      PERCEIVEDFLAG_HARDCODED | PERCEIVEDFLAG_NATIVESUPPORT | PERCEIVEDFLAG_GDIPLUS },
    { PERCEIVED_TYPE_AUDIO,       PERCEIVEDFLAG_SOFTCODED, L"audio",       c_rgAudio,
      PERCEIVEDFLAG_HARDCODED | PERCEIVEDFLAG_NATIVESUPPORT | PERCEIVEDFLAG_WMSDK },
    { PERCEIVED_TYPE_DOCUMENT,    PERCEIVEDFLAG_SOFTCODED, L"document",    c_rgNone, PERCEIVEDFLAG_HARDCODED },
    { PERCEIVED_TYPE_TEXT,        PERCEIVEDFLAG_SOFTCODED | PERCEIVEDFLAG_NATIVESUPPORT, L"text", c_rgNone,
      PERCEIVEDFLAG_HARDCODED | PERCEIVEDFLAG_NATIVESUPPORT },
    { PERCEIVED_TYPE_VIDEO,       PERCEIVEDFLAG_SOFTCODED, L"video",       c_rgVideo,
      PERCEIVEDFLAG_HARDCODED | PERCEIVEDFLAG_NATIVESUPPORT | PERCEIVEDFLAG_WMSDK },
    { PERCEIVED_TYPE_COMPRESSED,  PERCEIVEDFLAG_SOFTCODED, L"compressed",  c_rgCompressed,
      PERCEIVEDFLAG_HARDCODED | PERCEIVEDFLAG_NATIVESUPPORT | PERCEIVEDFLAG_ZIPFOLDER },
    { PERCEIVED_TYPE_SYSTEM,      PERCEIVEDFLAG_SOFTCODED, L"system",      c_rgNone, PERCEIVEDFLAG_HARDCODED },
    { PERCEIVED_TYPE_APPLICATION, PERCEIVEDFLAG_SOFTCODED, L"application", c_rgApplication, PERCEIVEDFLAG_HARDCODED },
};

//
// ppszType may be NULL. The name it gets is the caller's to free with CoTaskMemFree. An
// extension that has no type at all is the error of the registry, with
// PERCEIVED_TYPE_UNSPECIFIED and no flags, and *ppszType is left as it was.
//

STDAPI AssocGetPerceivedType(LPCWSTR pszExt, PERCEIVED *ptype, PERCEIVEDFLAG *pflag, LPWSTR *ppszType)
{
    HRESULT hr = S_OK;
    WCHAR szType[40];
    LPCWSTR pszType = NULL;
    const LPCWSTR *ppszExt;
    int i;

    *ptype = PERCEIVED_TYPE_UNSPECIFIED;
    *pflag = PERCEIVEDFLAG_UNDEFINED;

    for (i = 0; i < ARRAYSIZE(c_rgPerceived) && !pszType; i++)
    {
        for (ppszExt = c_rgPerceived[i].prgExt; *ppszExt; ppszExt++)
        {
            if (!StrCmpIW(pszExt, *ppszExt))
            {
                *ptype = c_rgPerceived[i].ptype;
                *pflag = c_rgPerceived[i].flagHard;
                pszType = c_rgPerceived[i].pszType;
                break;
            }
        }
    }

    if (!pszType)
    {
        DWORD cb = sizeof(szType);
        LONG lr = SHRegGetValueW(HKEY_CLASSES_ROOT, pszExt, L"PerceivedType", SRRF_RT_REG_SZ, NULL, szType, &cb);

        hr = HRESULT_FROM_WIN32(lr);
        if (FAILED(hr))
        {
            return hr;
        }

        for (i = 0; i < ARRAYSIZE(c_rgPerceived); i++)
        {
            if (!StrCmpICW(szType, c_rgPerceived[i].pszType))
            {
                break;
            }
        }

        if (i < ARRAYSIZE(c_rgPerceived))
        {
            *ptype = c_rgPerceived[i].ptype;
            *pflag = c_rgPerceived[i].flagSoft;
            pszType = c_rgPerceived[i].pszType;
        }
        else
        {
            *ptype = PERCEIVED_TYPE_CUSTOM;
            *pflag = PERCEIVEDFLAG_SOFTCODED;
            pszType = szType;
        }
    }

    if (ppszType)
    {
        hr = SHStrDupW(pszType, ppszType);
    }

    return hr;
}

//
// A character of one byte: the lead byte of a pair is no space.
//

STDAPI_(BOOL) IsCharSpaceA(CHAR ch)
{
    WCHAR wch;

    return MultiByteToWideChar(CP_ACP, 0, &ch, 1, &wch, 1) == 1 ? IsCharSpaceW(wch) : FALSE;
}

//
// The reference that keeps a thread alive while others need it: *pcRef counts, and at
// zero the thread, which waits for that in its message loop, is woken.
//

class CThreadRef : public IUnknown
{
public:
    STDMETHODIMP QueryInterface(REFIID riid, void **ppv)
    {
        static const QITAB qit[] = { { 0 } };
        return QISearch(this, qit, riid, ppv);
    }

    STDMETHODIMP_(ULONG) AddRef(void)
    {
        return InterlockedIncrement(_pcRef);
    }

    STDMETHODIMP_(ULONG) Release(void)
    {
        LONG cRef = InterlockedDecrement(_pcRef);
        if (cRef == 0)
        {
            delete this;
        }
        return cRef;
    }

    CThreadRef(LONG *pcRef) : _pcRef(pcRef), _idThread(GetCurrentThreadId())
    {
        *_pcRef = 1;
    }

private:
    ~CThreadRef()
    {
        IUnknown *punk;

        // (no second destruction while the reference of the process is looked at)
        *_pcRef = 1000;

        // The reference of the process, if this is it, goes too.
        SHGetInstanceExplorer(&punk);
        if (punk == this)
        {
            SHSetInstanceExplorer(NULL);
        }
        ATOMICRELEASE(punk);

        *_pcRef = 0;
        PostThreadMessageA(_idThread, WM_NULL, 0, 0);
    }

    LONG *_pcRef;
    DWORD _idThread;
};

STDAPI SHCreateThreadRef(LONG *pcRef, IUnknown **ppunk)
{
    *ppunk = new CThreadRef(pcRef);
    if (*ppunk)
    {
        return S_OK;
    }

    *pcRef = 0;
    return E_OUTOFMEMORY;
}
