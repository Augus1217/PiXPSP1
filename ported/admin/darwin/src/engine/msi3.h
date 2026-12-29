// msi3.h - what the functions of Windows Installer 3 share (msi3.cpp, msi3p.cpp)
//
// The port's Windows Installer is the 2.0 of Service Pack 1. Service Pack 3 has 3.1, whose new functions these two
// files add. They work on the registry of 2.0, which 3.x kept and extended.

#ifndef __MSI3_H
#define __MSI3_H

#ifndef MSIINSTALLCONTEXT_MACHINE
#define MSIINSTALLCONTEXT_USERMANAGED    1
#define MSIINSTALLCONTEXT_USERUNMANAGED  2
#define MSIINSTALLCONTEXT_MACHINE        4
#define MSIINSTALLCONTEXT_ALL            7

#define MSIPATCHSTATE_APPLIED            1
#define MSIPATCHSTATE_SUPERSEDED         2
#define MSIPATCHSTATE_OBSOLETED          4
#define MSIPATCHSTATE_REGISTERED         8
#define MSIPATCHSTATE_ALL                15

#define MSICODE_PRODUCT                  0x00000000
#define MSICODE_PATCH                    0x40000000
#define MSISOURCETYPE_NETWORK            1
#define MSISOURCETYPE_URL                2
#define MSISOURCETYPE_MEDIA              4

#define MSIPATCH_DATATYPE_PATCHFILE      0
#define MSIPATCH_DATATYPE_XMLPATH        1
#define MSIPATCH_DATATYPE_XMLBLOB        2

typedef struct _MSIPATCHSEQUENCEINFOW
{
	LPCWSTR szPatchData;
	DWORD   ePatchDataType;
	DWORD   dwOrder;
	UINT    uStatus;
} MSIPATCHSEQUENCEINFOW;
typedef struct _MSIPATCHSEQUENCEINFOA
{
	LPCSTR  szPatchData;
	DWORD   ePatchDataType;
	DWORD   dwOrder;
	UINT    uStatus;
} MSIPATCHSEQUENCEINFOA;
#endif

#ifndef ERROR_UNKNOWN_PATCH
#define ERROR_UNKNOWN_PATCH              1647
#endif
#ifndef ERROR_PATCH_NO_SEQUENCE
#define ERROR_PATCH_NO_SEQUENCE          1648
#endif
#ifndef ERROR_PATCH_REMOVAL_UNSUPPORTED
#define ERROR_PATCH_REMOVAL_UNSUPPORTED  1646
#endif
#ifndef ERROR_PATCH_REMOVAL_DISALLOWED
#define ERROR_PATCH_REMOVAL_DISALLOWED   1649
#endif
#ifndef ERROR_INVALID_PATCH_XML
#define ERROR_INVALID_PATCH_XML          1650
#endif

#define ERROR_INSTALL_FAILURE_3          1627     // ERROR_FUNCTION_FAILED, as 3.x gives for anything unexpected
#define CONDITION_DROPPED3               L"0 AND 0"           // a component that goes with the patch that brought it
#define IPROPNAME_MSIPATCHREMOVE         L"MSIPATCHREMOVE"   // the patches to remove, for the engine

// what is asked of the service for a source list (IMsiServer::SourceListChange)
enum srcopEnum
{
	srcopAdd      = 0,   // at the end
	srcopAddAt    = 1,   // at an index, the others move
	srcopClear    = 2,   // one source or disk
	srcopClearAll = 3,
	srcopResolve  = 4,   // forget the last used one
};

// a string of any length on the process's heap; no installer services needed
class CText
{
public:
	CText() : m_pch(0), m_cch(0) {}
	~CText() { Free(); }
	void Free() { if (m_pch) HeapFree(GetProcessHeap(), 0, m_pch); m_pch = 0; m_cch = 0; }
	bool Set(const ICHAR* sz) { return Set(sz, sz ? lstrlenW(sz) : 0); }
	bool Set(const ICHAR* sz, unsigned int cch);
	bool Add(const ICHAR* sz) { return Add(sz, lstrlenW(sz)); }
	bool Add(const ICHAR* sz, unsigned int cch);
	bool Room(unsigned int cch);          // cch characters and the end, contents lost
	void Fit() { m_cch = m_pch ? lstrlenW(m_pch) : 0; }
	ICHAR* Buffer() { return m_pch; }
	void SetLength(unsigned int cch) { m_cch = cch; }
	unsigned int Length() const { return m_cch; }
	operator const ICHAR*() const { return m_pch ? m_pch : L""; }
private:
	CText(const CText&);
	CText& operator=(const CText&);
	ICHAR*       m_pch;
	unsigned int m_cch;
};

// an ANSI argument as a wide one; a null pointer stays one
class CWideArg
{
public:
	CWideArg(LPCSTR sz);
	operator const ICHAR*() const { return m_fNull ? 0 : (const ICHAR*)m_str; }
private:
	CText m_str;
	bool  m_fNull;
};

// a registry key that closes itself; reads the 64-bit part of the registry on 64-bit Windows
class CKey3
{
public:
	CKey3() : m_h(0) {}
	~CKey3() { Close(); }
	void Close() { if (m_h) RegCloseKey(m_h); m_h = 0; }
	LONG Open(HKEY hRoot, const ICHAR* szPath, REGSAM sam = 0);
	LONG Create(HKEY hRoot, const ICHAR* szPath);
	LONG Value(const ICHAR* szName, CText& rText, DWORD* pdwType = 0) const;  // a number as its text
	bool EnumKey(DWORD i, ICHAR* szName, DWORD cchName) const;
	LONG EnumValue(DWORD i, CText& rName) const;
	LONG SetText(const ICHAR* szName, const ICHAR* sz, DWORD dwType = REG_SZ) const;
	operator HKEY() const { return m_h; }
private:
	CKey3(const CKey3&);
	CKey3& operator=(const CKey3&);
	HKEY m_h;
};

// whose installation of a product is meant
struct CWho3
{
	DWORD dwContext;               // one MSIINSTALLCONTEXT_*
	bool  fMe;                     // the calling user
	ICHAR szSid[cchMaxSID + 1];    // also S-1-5-18 for the machine
};

UINT Copy3(const CText& r, LPWSTR szBuf, DWORD* pcch);
UINT Copy3(const CText& r, LPSTR szBuf, DWORD* pcch);

bool PackCode3(const ICHAR* szGuid, ICHAR* szSquid);         // false if it is no GUID in braces
bool UnpackCode3(const ICHAR* szSquid, ICHAR* szGuid);
UINT Who3(const ICHAR* szSid, DWORD dwContext, CWho3& rWho); // checked, with the right to look at it
LONG OpenAdvertised3(const CWho3& rWho, const ICHAR* szWhat, const ICHAR* szSquid, const ICHAR* szSub, CKey3& rKey, REGSAM sam = 0);
LONG OpenUserData3(const CWho3& rWho, const ICHAR* szWhat, const ICHAR* szSquid, const ICHAR* szSub, CKey3& rKey);
bool ProductState3(const CWho3& rWho, const ICHAR* szSquid, INSTALLSTATE& rState);
UINT ProductInfo3(const CWho3& rWho, const ICHAR* szSquid, const ICHAR* szProperty, CText& rValue);
UINT PatchInfo3(const CWho3& rWho, const ICHAR* szPatchSquid, const ICHAR* szProductSquid, const ICHAR* szProperty, CText& rValue);
// the service's part of the changes of source lists; the caller's rights count
UINT SourceListChange3(const ICHAR* szCode, const ICHAR* szSid, DWORD dwContext, DWORD dwOptions, int iOperation, DWORD dwDiskOrIndex, const ICHAR* szText, const ICHAR* szPrompt);
UINT SourceListSetInfo3(const ICHAR* szCode, const ICHAR* szSid, DWORD dwContext, DWORD dwOptions, const ICHAR* szProperty, const ICHAR* szValue);
// what the registration of a patch keeps of its package
struct CPatchMetadata3
{
	bool  fRemovable, fNewer;      // newer: made for 3.0
	int   iType;                   // 1 major upgrade, 2 minor upgrade, 4 small update
	CText strDisplayName, strMoreInfoURL;
};
void PatchMetadata3(IMsiServices& riServices, const ICHAR* szPath, CPatchMetadata3& r);
// a list that owns its items
template <class T> class CList3
{
public:
	CList3() : m_pFirst(0), m_ppEnd(&m_pFirst), m_c(0) {}
	~CList3() { while (m_pFirst) { T* p = m_pFirst; m_pFirst = p->pNext; delete p; } }
	T* Add()
	{
		T* p = new T;
		if (p)
		{
			p->pNext = 0;
			*m_ppEnd = p;
			m_ppEnd = &p->pNext;
			m_c++;
		}
		return p;
	}
	T* First() const { return m_pFirst; }
	int Count() const { return m_c; }
private:
	CList3(const CList3&);
	CList3& operator=(const CList3&);
	T*  m_pFirst;
	T** m_ppEnd;
	int m_c;
};

// a patch that is, or was, part of an installed product
struct CPatchUsed3
{
	CPatchUsed3* pNext;
	CText strPackage;              // the cached package
	CText strTransforms;           // its transforms that count for the product
};
// a patch of an installed product, or one to come, and what becomes of it
struct CPlan3
{
	CPlan3() : pNext(0), iNew(-1), dwOldState(0), dwState(0), iOrder(0) {}
	CPlan3* pNext;
	CText   strCode;
	CText   strPackage;            // the cached package, or the new one
	CText   strTransforms;         // its transforms that count for the product, if it is applied
	int     iNew;                  // which new one it is, or -1
	DWORD   dwOldState, dwState;   // MSIPATCHSTATE_*, 0: not there
	int     iOrder;                // applied ones first, in the order of their transforms
};
// the patches that the product has
void ListPatches3(const ICHAR* szProduct, CList3<CPlan3>& rPlan);
// what becomes of them with the new ones on the list, and without some; false if nothing can be said
bool PlanPatches3(IMsiServices& riServices, IMsiDatabase& riPackage, const ICHAR* szRemove, CList3<CPlan3>& rPlan);
// the order
void OrderPatches3(CList3<CPlan3>& rPlan);
// is the patch applied to the product, and may it be removed again?
bool AppliedPatch3(const ICHAR* szProduct, const ICHAR* szPatch, bool& rfRemovable);
// what is in the tables with all patches, and neither in the package nor in the tables now: put there to be removed
void KeepAdded3(IMsiServices& riServices, IMsiDatabase& riPackage, IMsiDatabase& riPatched, IMsiDatabase& riNow, const ICHAR* szProduct);
// the installed features that the transforms of a patch touch (REINSTALL), and new ones that they bring (ADDLOCAL)
void PatchedFeatures3(IMsiServices& riServices, IMsiDatabase& riPatched, IMsiStorage& riPatch, const ICHAR* szTransforms, const ICHAR* szProduct,
							 CText& rReinstall, CText& rAdd);
UINT EnumPatches3(const CWho3& rWho, const ICHAR* szProductSquid, DWORD dwFilter, DWORD iIndex, ICHAR* szPatchSquid, DWORD& rdwState);

#endif
