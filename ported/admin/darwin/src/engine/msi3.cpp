// msi3.cpp - functions of Windows Installer 3 over the registry: products, patches, source lists
//
// Written from the behaviour of msi.dll 3.1.4001.5512 (Service Pack 3). Names and values in the registry are those of
// 2.0, which 3.x kept:
//    advertised  HKLM\Software\Classes\Installer                                         for the machine
//                HKLM\Software\Microsoft\Windows\CurrentVersion\Installer\Managed\SID\Installer   managed, of a user
//                HKU\SID\Software\Microsoft\Installer                                    not managed, of a user
//       with Products\p, Features\p, Patches\p
//    installed   HKLM\Software\Microsoft\Windows\CurrentVersion\Installer\UserData\SID   (S-1-5-18 for the machine)
//       with Products\p\{InstallProperties,Features,Patches}, Components\c, Patches\p

#include "precomp.h"
#include "_msiutil.h"
#include "_msinst.h"
#include "_srcmgmt.h"
#include "_execute.h"
#include "resource.h"
#include "msi3.h"

const ICHAR szUserData3[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Installer\\UserData";
const ICHAR szManaged3[]  = L"Software\\Microsoft\\Windows\\CurrentVersion\\Installer\\Managed";
const ICHAR szEveryone3[] = L"S-1-1-0";
const int   cchSource3    = 0x104;     // the longest source, label and prompt

//____________________________________________________________________________
//
// strings and keys
//____________________________________________________________________________

bool CText::Room(unsigned int cch)
{
	Free();
	m_pch = (ICHAR*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (cch + 1) * sizeof(ICHAR));
	return m_pch != 0;
}

bool CText::Set(const ICHAR* sz, unsigned int cch)
{
	Free();
	return Add(sz, cch);
}

bool CText::Add(const ICHAR* sz, unsigned int cch)
{
	ICHAR* pch = (ICHAR*)HeapAlloc(GetProcessHeap(), 0, (m_cch + cch + 1) * sizeof(ICHAR));
	if (!pch)
		return false;
	if (m_cch)
		memcpy(pch, m_pch, m_cch * sizeof(ICHAR));
	if (cch)
		memcpy(pch + m_cch, sz, cch * sizeof(ICHAR));
	unsigned int cchNew = m_cch + cch;
	pch[cchNew] = 0;
	Free();
	m_pch = pch;
	m_cch = cchNew;
	return true;
}

CWideArg::CWideArg(LPCSTR sz)
{
	m_fNull = (sz == 0);
	if (!sz)
		return;
	int cch = MultiByteToWideChar(CP_ACP, 0, sz, -1, 0, 0);
	if (cch > 0 && m_str.Room(cch))
	{
		MultiByteToWideChar(CP_ACP, 0, sz, -1, m_str.Buffer(), cch);
		m_str.Fit();
	}
}

// what every function that returns a string does with buffer and size
UINT Copy3(const CText& r, LPWSTR szBuf, DWORD* pcch)
{
	if (!pcch)
		return ERROR_SUCCESS;
	DWORD cch = r.Length(), cchBuf = *pcch;
	*pcch = cch;
	if (!szBuf)
		return ERROR_SUCCESS;
	if (cch < cchBuf)
	{
		memcpy(szBuf, (const ICHAR*)r, (cch + 1) * sizeof(ICHAR));
		return ERROR_SUCCESS;
	}
	if (cchBuf)
	{
		memcpy(szBuf, (const ICHAR*)r, (cchBuf - 1) * sizeof(ICHAR));
		szBuf[cchBuf - 1] = 0;
	}
	return ERROR_MORE_DATA;
}

UINT Copy3(const CText& r, LPSTR szBuf, DWORD* pcch)
{
	if (!pcch)
		return ERROR_SUCCESS;
	DWORD cch = WideCharToMultiByte(CP_ACP, 0, r, r.Length(), 0, 0, 0, 0), cchBuf = *pcch;
	*pcch = cch;
	if (!szBuf)
		return ERROR_SUCCESS;
	if (cch < cchBuf)
	{
		WideCharToMultiByte(CP_ACP, 0, r, r.Length(), szBuf, cchBuf, 0, 0);
		szBuf[cch] = 0;
		return ERROR_SUCCESS;
	}
	if (cchBuf)
	{
		// as many whole characters as fit
		unsigned int n = r.Length();
		while (n && WideCharToMultiByte(CP_ACP, 0, r, n, 0, 0, 0, 0) >= (int)cchBuf)
			n--;
		int c = n ? WideCharToMultiByte(CP_ACP, 0, r, n, szBuf, cchBuf, 0, 0) : 0;
		szBuf[c] = 0;
	}
	return ERROR_MORE_DATA;
}

// a GUID or a like string of a fixed size
static void CopyCode(const ICHAR* sz, LPWSTR szBuf) { if (szBuf) IStrCopy(szBuf, sz); }
static void CopyCode(const ICHAR* sz, LPSTR szBuf)  { if (szBuf) WideCharToMultiByte(CP_ACP, 0, sz, -1, szBuf, cchGUID + 1, 0, 0); }

LONG CKey3::Open(HKEY hRoot, const ICHAR* szPath, REGSAM sam)
{
	Close();
	LONG lError = MsiRegOpen64bitKey(hRoot, szPath, 0, KEY_READ | sam, &m_h);
	if (lError)
		m_h = 0;
	return lError;
}

LONG CKey3::Create(HKEY hRoot, const ICHAR* szPath)
{
	Close();
	LONG lError = MsiRegCreate64bitKey(hRoot, szPath, 0, 0, 0, KEY_READ | KEY_WRITE, 0, &m_h, 0);
	if (lError)
		m_h = 0;
	return lError;
}

LONG CKey3::Value(const ICHAR* szName, CText& rText, DWORD* pdwType) const
{
	DWORD dwType = REG_NONE, cb = 0;
	rText.Free();
	LONG lError = RegQueryValueExW(m_h, szName, 0, &dwType, 0, &cb);
	if (lError == ERROR_SUCCESS)
	{
		if (!rText.Room(cb / sizeof(ICHAR) + 2))
			return ERROR_OUTOFMEMORY;
		lError = RegQueryValueExW(m_h, szName, 0, &dwType, (BYTE*)rText.Buffer(), &cb);
	}
	if (lError == ERROR_SUCCESS)
	{
		if (dwType == REG_DWORD)
		{
			ICHAR rgch[16];
			wsprintfW(rgch, L"%d", *(int*)rText.Buffer());
			rText.Set(rgch);
		}
		else if (dwType == REG_MULTI_SZ)
			rText.SetLength(cb / sizeof(ICHAR));
		else
			rText.Fit();
	}
	if (pdwType)
		*pdwType = dwType;
	return lError;
}

bool CKey3::EnumKey(DWORD i, ICHAR* szName, DWORD cchName) const
{
	// (a name too long for the caller's buffer is no key the Installer made: it is given as an empty name,
	// which is no product, patch or user, and the keys after it are still seen. It used to end the list.)
	LONG lError = RegEnumKeyExW(m_h, i, szName, &cchName, 0, 0, 0, 0);
	if (lError == ERROR_MORE_DATA)
	{
		szName[0] = 0;
		return true;
	}
	return lError == ERROR_SUCCESS;
}

LONG CKey3::EnumValue(DWORD i, CText& rName) const
{
	DWORD cchMax = 0;
	RegQueryInfoKeyW(m_h, 0, 0, 0, 0, 0, 0, 0, &cchMax, 0, 0, 0);
	if (!rName.Room(cchMax + 1))
		return ERROR_OUTOFMEMORY;
	DWORD cch = cchMax + 1;
	LONG lError = RegEnumValueW(m_h, i, rName.Buffer(), &cch, 0, 0, 0, 0);
	if (lError == ERROR_SUCCESS)
		rName.Fit();
	return lError;
}

LONG CKey3::SetText(const ICHAR* szName, const ICHAR* sz, DWORD dwType) const
{
	return RegSetValueExW(m_h, szName, 0, dwType, (const BYTE*)sz, (lstrlenW(sz) + 1) * sizeof(ICHAR));
}

//____________________________________________________________________________
//
// product codes, users, places in the registry
//____________________________________________________________________________

bool PackCode3(const ICHAR* szGuid, ICHAR* szSquid)
{
	if (!szGuid || lstrlenW(szGuid) != cchGUID)
		return false;
	ICHAR szUpper[cchGUID + 1];
	lstrcpynW(szUpper, szGuid, cchGUID + 1);
	CharUpperBuffW(szUpper, cchGUID);
	for (int i = 0; i < cchGUID; i++)
	{
		ICHAR ch = szUpper[i], chWant = i == 0 ? '{' : i == cchGUID - 1 ? '}' : (i == 9 || i == 14 || i == 19 || i == 24) ? '-' : 0;
		if (chWant ? ch != chWant : !((ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'F')))
			return false;
	}
	return PackGUID(szUpper, szSquid) != 0;
}

bool UnpackCode3(const ICHAR* szSquid, ICHAR* szGuid)
{
	return lstrlenW(szSquid) == cchGUIDPacked && UnpackGUID(szSquid, szGuid);
}

// the user and context of a function about one installation; the caller has checked that szSid is not empty
UINT Who3(const ICHAR* szSid, DWORD dwContext, CWho3& rWho)
{
	ICHAR szMe[cchMaxSID + 1];
	rWho.dwContext = dwContext;
	rWho.fMe = false;
	if (dwContext == MSIINSTALLCONTEXT_MACHINE)
	{
		IStrCopy(rWho.szSid, szLocalSystemSID);
		return ERROR_SUCCESS;
	}
	DWORD dwError = GetCurrentUserStringSID(szMe);
	if (dwError != ERROR_SUCCESS)
	{
		DEBUGMSG1(TEXT("Failed to get the current user SID with error code=%d"), (const ICHAR*)(INT_PTR)dwError);
		return dwError;
	}
	if (!szSid || !lstrcmpiW(szSid, szMe))
	{
		IStrCopy(rWho.szSid, szMe);
		rWho.fMe = true;
		return ERROR_SUCCESS;
	}
	if (!IsAdmin())
		return ERROR_ACCESS_DENIED;
	if (lstrlenW(szSid) > cchMaxSID)
		return ERROR_INVALID_PARAMETER;
	IStrCopy(rWho.szSid, szSid);
	return ERROR_SUCCESS;
}

static LONG OpenJoined(HKEY hRoot, const ICHAR* const* rgsz, int c, CKey3& rKey, REGSAM sam)
{
	CText strPath;
	bool fFirst = true;
	for (int i = 0; i < c; i++)
	{
		if (!rgsz[i])
			continue;
		if ((!fFirst && !strPath.Add(L"\\")) || !strPath.Add(rgsz[i]))
			return ERROR_OUTOFMEMORY;
		fFirst = false;
	}
	return rKey.Open(hRoot, strPath, sam);
}

LONG OpenAdvertised3(const CWho3& rWho, const ICHAR* szWhat, const ICHAR* szSquid, const ICHAR* szSub, CKey3& rKey, REGSAM sam)
{
	const ICHAR* rgsz[6] = { 0, 0, 0, szWhat, szSquid, szSub };
	HKEY hRoot = HKEY_LOCAL_MACHINE;
	switch (rWho.dwContext)
	{
	case MSIINSTALLCONTEXT_MACHINE:
		rgsz[0] = L"Software\\Classes\\Installer";
		break;
	case MSIINSTALLCONTEXT_USERMANAGED:
		rgsz[0] = szManaged3, rgsz[1] = rWho.szSid, rgsz[2] = L"Installer";
		break;
	default:
		if (!rWho.fMe)      // may be roamed away: never looked at
			return ERROR_FILE_NOT_FOUND;
		hRoot = HKEY_USERS;
		rgsz[0] = rWho.szSid, rgsz[1] = L"Software\\Microsoft\\Installer";
	}
	return OpenJoined(hRoot, rgsz, 6, rKey, sam);
}

LONG OpenUserData3(const CWho3& rWho, const ICHAR* szWhat, const ICHAR* szSquid, const ICHAR* szSub, CKey3& rKey)
{
	const ICHAR* rgsz[5] = { szUserData3, rWho.szSid, szWhat, szSquid, szSub };
	return OpenJoined(HKEY_LOCAL_MACHINE, rgsz, 5, rKey, 0);
}

// managed and other products of a user share his part of UserData: the value tells which it is
static const ICHAR* LocalPackageValue(const CWho3& rWho)
{
	return rWho.dwContext == MSIINSTALLCONTEXT_USERMANAGED ? L"ManagedLocalPackage" : L"LocalPackage";
}

static bool Installed3(const CWho3& rWho, const ICHAR* szSquid)
{
	CKey3 key;
	CText strPackage;
	return OpenUserData3(rWho, L"Products", szSquid, L"InstallProperties", key) == ERROR_SUCCESS &&
		key.Value(LocalPackageValue(rWho), strPackage) == ERROR_SUCCESS && strPackage.Length();
}

// Is the product there for this user and context? What a user has not managed is seen by himself through his own part
// of the registry, by others only once it is installed.
bool ProductState3(const CWho3& rWho, const ICHAR* szSquid, INSTALLSTATE& rState)
{
	bool fInstalled = Installed3(rWho, szSquid);
	rState = fInstalled ? INSTALLSTATE_DEFAULT : INSTALLSTATE_ADVERTISED;
	if (rWho.dwContext == MSIINSTALLCONTEXT_USERUNMANAGED && !rWho.fMe)
		return fInstalled;
	CKey3 key;
	return OpenAdvertised3(rWho, L"Products", szSquid, 0, key) == ERROR_SUCCESS;
}

//____________________________________________________________________________
//
// source lists
//____________________________________________________________________________

enum srcpropEnum { srcpropLastUsedSource, srcpropLastUsedType, srcpropPackageName, srcpropMediaPath, srcpropDiskPrompt, srcpropNone };

static srcpropEnum SourceProperty(const ICHAR* sz)
{
	static const ICHAR* const rgsz[] = { L"LastUsedSource", L"LastUsedType", L"PackageName", L"MediaPackagePath", L"DiskPrompt" };
	for (int i = 0; i < 5; i++)
		if (!lstrcmpW(rgsz[i], sz))
			return (srcpropEnum)i;
	return srcpropNone;
}

static bool SourceType(DWORD dwOptions, ICHAR& rch)
{
	switch (dwOptions & 0xffff)
	{
	case MSISOURCETYPE_NETWORK: rch = chNetSource;   return true;
	case MSISOURCETYPE_URL:     rch = chURLSource;   return true;
	case MSISOURCETYPE_MEDIA:   rch = chMediaSource; return true;
	}
	return false;
}

static bool CodeType(DWORD dwOptions, bool& rfPatch)
{
	rfPatch = (dwOptions & 0xffff0000) == MSICODE_PATCH;
	return rfPatch || (dwOptions & 0xffff0000) == MSICODE_PRODUCT;
}

static const ICHAR* SourceSubKey(ICHAR ch)
{
	return ch == chNetSource ? L"Net" : ch == chURLSource ? L"URL" : L"Media";
}

// a value of a source list without the token for REG_EXPAND_SZ older versions wrote into the string
static LONG SourceValue(const CKey3& rKey, const ICHAR* szName, CText& rText)
{
	LONG lError = rKey.Value(szName, rText);
	if (lError == ERROR_SUCCESS && rText.Length() >= 2 && rText[0] == '#' && rText[1] == '%')
	{
		CText str;
		str.Set((const ICHAR*)rText + 2);
		rText.Set(str);
	}
	return lError;
}

const DWORD cMaxSources3 = 255;

class CSourceList3
{
public:
	CSourceList3() : m_c(0), m_fMayModify(false), m_fElevate(true) {}
	UINT Open(const CWho3& rWho, const ICHAR* szSquid, bool fPatch, bool fWrite);

	UINT EnumSource(ICHAR chType, DWORD iIndex, CText& rSource);
	UINT EnumDisk(DWORD iIndex, DWORD& rdwDisk, CText& rLabel, CText& rPrompt);
	UINT GetInfo(srcpropEnum prop, CText& rValue);

	UINT Add(ICHAR chType, const ICHAR* szSource, DWORD iIndex);     // iIndex 0: at the end
	UINT Clear(ICHAR chType, const ICHAR* szSource);
	UINT ClearAll(ICHAR chType);
	UINT AddDisk(DWORD dwDisk, const ICHAR* szLabel, const ICHAR* szPrompt);
	UINT ClearDisk(DWORD dwDisk);
	UINT SetInfo(srcpropEnum prop, const ICHAR* szValue, ICHAR chType);
	UINT ClearLastUsed();

private:
	UINT Load(ICHAR chType, bool fWrite);
	UINT Store();
	DWORD Find(ICHAR chType, const ICHAR* szSource) const;           // from 1; 0 if it is not in the list
	bool LastUsed(ICHAR& rchType, CText& rPath) const;
	UINT RepointLastUsed(ICHAR chType);

	CKey3 m_key;                       // SourceList
	CKey3 m_keyType;                   // its Net, URL or Media
	CText m_rgstr[cMaxSources3 + 1];   // the sources in order, from 1
	DWORD m_c;
	bool  m_fMayModify;
	bool  m_fElevate;                  // the keys are not the user's own (see Open)
};

// as CMsiSourceList::NonAdminAllowedToModifyByPolicy of srclist.cpp
static bool UserMayModify(bool fElevated)
{
	if (GetIntegerPolicyValue(szDisableBrowseValueName, fTrue) == 1)
		return false;
	if (GetIntegerPolicyValue(szAllowLockdownBrowseValueName, fTrue) == 1)
		return true;
	if (GetIntegerPolicyValue(szAlwaysElevateValueName, fTrue) == 1 && GetIntegerPolicyValue(szAlwaysElevateValueName, fFalse) == 1)
		return false;
	return !fElevated;
}

UINT CSourceList3::Open(const CWho3& rWho, const ICHAR* szSquid, bool fPatch, bool fWrite)
{
	CKey3 keyProduct;
	const ICHAR* szWhat = fPatch ? L"Patches" : L"Products";
	// The source list of a product a user installed for themself is in the user's own hive, where the user
	// can make of any key a link to a key of the machine. Written with the rights of the service, such a link
	// took the text of MsiSourceListSetInfo, or the deletions of ClearAll, wherever it pointed. The user has
	// the rights to their own keys: nothing of this list is done with more.
	m_fElevate = rWho.dwContext != MSIINSTALLCONTEXT_USERUNMANAGED;
	{
		CElevate elevate(fWrite && m_fElevate);
		if (OpenAdvertised3(rWho, szWhat, szSquid, 0, keyProduct) != ERROR_SUCCESS)
			return fPatch ? ERROR_UNKNOWN_PATCH : ERROR_UNKNOWN_PRODUCT;
		if (OpenAdvertised3(rWho, szWhat, szSquid, L"SourceList", m_key, fWrite ? KEY_WRITE : 0) != ERROR_SUCCESS)
		{
			DEBUGMSG("Couldn't open SourceList key, but could open product key. Corrupt SourceList?");
			return ERROR_BAD_CONFIGURATION;
		}
	}
	m_fMayModify = IsAdmin() || UserMayModify(rWho.dwContext != MSIINSTALLCONTEXT_USERUNMANAGED);
	return ERROR_SUCCESS;
}

UINT CSourceList3::Load(ICHAR chType, bool fWrite)
{
	CElevate elevate(fWrite && m_fElevate);
	m_c = 0;
	LONG lError = fWrite ? m_keyType.Create(m_key, SourceSubKey(chType)) : m_keyType.Open(m_key, SourceSubKey(chType));
	if (lError == ERROR_FILE_NOT_FOUND)
		return ERROR_SUCCESS;
	if (lError != ERROR_SUCCESS)
		return ERROR_FUNCTION_FAILED;
	// The Installer numbers a list from 1 without a gap. One that was changed by hand or by another tool may have
	// one: what comes after it is still a source (Windows Installer 2 went by the values that are there), and
	// Store, which writes the list anew, must not take it for the end and delete the rest.
	for (DWORD i = 1; i <= cMaxSources3; i++)
	{
		ICHAR szIndex[12];
		wsprintfW(szIndex, L"%d", i);
		if (SourceValue(m_keyType, szIndex, m_rgstr[m_c + 1]) == ERROR_SUCCESS)
			m_c++;
	}
	return ERROR_SUCCESS;
}

// writes the list numbered from 1
UINT CSourceList3::Store()
{
	CElevate elevate(m_fElevate);
	ICHAR szIndex[12];
	DWORD i;
	for (i = 1; i <= m_c; i++)
	{
		wsprintfW(szIndex, L"%d", i);
		if (m_keyType.SetText(szIndex, m_rgstr[i], REG_EXPAND_SZ) != ERROR_SUCCESS)
			return ERROR_FUNCTION_FAILED;
	}
	// (every number above: the list that was read may have had gaps)
	for (; i <= cMaxSources3; i++)
	{
		wsprintfW(szIndex, L"%d", i);
		RegDeleteValueW(m_keyType, szIndex);
	}
	return ERROR_SUCCESS;
}

// a folder ends in a backslash, an address in a slash
static void WithSeparator(ICHAR chType, const ICHAR* sz, CText& r)
{
	r.Set(sz);
	ICHAR szEnd[2] = { (ICHAR)(chType == chURLSource ? '/' : '\\'), 0 };
	if (chType != chMediaSource && r.Length() && r[r.Length() - 1] != szEnd[0])
		r.Add(szEnd);
}

DWORD CSourceList3::Find(ICHAR chType, const ICHAR* szSource) const
{
	CText strWanted, strExpanded, strSource;
	WithSeparator(chType, szSource, strWanted);
	for (DWORD i = 1; i <= m_c; i++)
	{
		DWORD cch = ExpandEnvironmentStringsW(m_rgstr[i], 0, 0);
		if (!cch || !strExpanded.Room(cch))
			continue;
		ExpandEnvironmentStringsW(m_rgstr[i], strExpanded.Buffer(), cch);
		WithSeparator(chType, strExpanded.Buffer(), strSource);
		if (!lstrcmpiW(strSource, strWanted))
			return i;
	}
	return 0;
}

// LastUsedSource is type;index;path
bool CSourceList3::LastUsed(ICHAR& rchType, CText& rPath) const
{
	CText str;
	if (SourceValue(m_key, L"LastUsedSource", str) != ERROR_SUCCESS || !str.Length())
		return false;
	rchType = str[0];
	const ICHAR* pch = str;
	for (int c = 0; c < 2 && *pch; pch++)
		if (*pch == ';')
			c++;
	rPath.Set(pch);
	return rchType == chNetSource || rchType == chURLSource || rchType == chMediaSource;
}

UINT CSourceList3::ClearLastUsed()
{
	CElevate elevate(m_fElevate);
	LONG lError = RegDeleteValueW(m_key, L"LastUsedSource");
	return lError == ERROR_SUCCESS || lError == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : ERROR_FUNCTION_FAILED;
}

// after a change of a list: the last used source gets the index it has now, or is forgotten
UINT CSourceList3::RepointLastUsed(ICHAR chType)
{
	ICHAR ch;
	CText strPath;
	if (!LastUsed(ch, strPath) || ch != chType)
		return ERROR_SUCCESS;
	UINT ui = ClearLastUsed();
	if (ui == ERROR_SUCCESS)
	{
		ui = SetInfo(srcpropLastUsedSource, strPath, chType);
		if (ui == ERROR_NO_MORE_ITEMS)
			ui = ERROR_SUCCESS;
	}
	return ui;
}

UINT CSourceList3::EnumSource(ICHAR chType, DWORD iIndex, CText& rSource)
{
	UINT ui = Load(chType, false);
	if (ui != ERROR_SUCCESS)
		return ui;
	if (iIndex >= m_c)
		return ERROR_NO_MORE_ITEMS;
	rSource.Set(m_rgstr[iIndex + 1]);
	return ERROR_SUCCESS;
}

static bool DiskNumber(const ICHAR* sz, DWORD& rdw)
{
	rdw = 0;
	if (!*sz)
		return false;
	for (; *sz; sz++)
	{
		if (*sz < '0' || *sz > '9')
			return false;
		rdw = rdw * 10 + (*sz - '0');
	}
	return true;
}

// Media has a value label;prompt named by the number of each disk
UINT CSourceList3::EnumDisk(DWORD iIndex, DWORD& rdwDisk, CText& rLabel, CText& rPrompt)
{
	CKey3 key;
	LONG lError = key.Open(m_key, L"Media");
	if (lError == ERROR_FILE_NOT_FOUND)
		return ERROR_NO_MORE_ITEMS;
	if (lError != ERROR_SUCCESS)
		return ERROR_FUNCTION_FAILED;
	CText strName, str;
	for (DWORD i = 0; (lError = key.EnumValue(i, strName)) == ERROR_SUCCESS; i++)
	{
		if (!DiskNumber(strName, rdwDisk) || iIndex--)
			continue;
		if (SourceValue(key, strName, str) != ERROR_SUCCESS)
			return ERROR_FUNCTION_FAILED;
		const ICHAR* pch = str;
		while (*pch && *pch != ';')
			pch++;
		rLabel.Set(str, (unsigned int)(pch - (const ICHAR*)str));
		rPrompt.Set(*pch ? pch + 1 : pch);
		return ERROR_SUCCESS;
	}
	return ERROR_NO_MORE_ITEMS;
}

UINT CSourceList3::GetInfo(srcpropEnum prop, CText& rValue)
{
	ICHAR ch;
	CText str;
	LONG lError = ERROR_SUCCESS;
	rValue.Free();
	switch (prop)
	{
	case srcpropLastUsedSource:
		LastUsed(ch, rValue);
		return ERROR_SUCCESS;
	case srcpropLastUsedType:
		if (LastUsed(ch, str))
			rValue.Set(&ch, 1);
		return ERROR_SUCCESS;
	case srcpropPackageName:
		lError = m_key.Value(L"PackageName", rValue);
		break;
	case srcpropMediaPath:
	case srcpropDiskPrompt:
		{
			CKey3 key;
			lError = key.Open(m_key, L"Media");
			if (lError == ERROR_SUCCESS)
				lError = SourceValue(key, prop == srcpropMediaPath ? L"MediaPackage" : L"DiskPrompt", rValue);
		}
		break;
	default:
		return ERROR_UNKNOWN_PROPERTY;
	}
	return lError == ERROR_SUCCESS || lError == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : ERROR_FUNCTION_FAILED;
}

UINT CSourceList3::Add(ICHAR chType, const ICHAR* szSource, DWORD iIndex)
{
	UINT ui = Load(chType, true);
	if (ui != ERROR_SUCCESS)
		return ui;
	DWORD i, iOld = Find(chType, szSource);
	if (iOld)
	{
		DEBUGMSG("Specifed source is already in a list.");
		if (!iIndex || iIndex == iOld || (iIndex > m_c && iOld == m_c))
			return ERROR_SUCCESS;
		DEBUGMSG("Adjusting the source order.");
		for (i = iOld; i < m_c; i++)
			m_rgstr[i].Set(m_rgstr[i + 1]);
		m_c--;
	}
	if (!m_fMayModify)
		return ERROR_ACCESS_DENIED;
	if (m_c == cMaxSources3)
		return ERROR_FUNCTION_FAILED;
	if (!iIndex || iIndex > m_c)
		iIndex = m_c + 1;
	for (i = ++m_c; i > iIndex; i--)
		m_rgstr[i].Set(m_rgstr[i - 1]);
	WithSeparator(chType, szSource, m_rgstr[iIndex]);
	if ((ui = Store()) != ERROR_SUCCESS)
		return ui;
	DEBUGMSG2(TEXT("Added new source '%s' with index '%d'"), (const ICHAR*)m_rgstr[iIndex], (const ICHAR*)(INT_PTR)iIndex);
	return RepointLastUsed(chType);
}

UINT CSourceList3::Clear(ICHAR chType, const ICHAR* szSource)
{
	if (!m_fMayModify)
		return ERROR_ACCESS_DENIED;
	UINT ui = Load(chType, true);
	if (ui != ERROR_SUCCESS)
		return ui;
	DWORD i = Find(chType, szSource);
	if (i)
	{
		for (; i < m_c; i++)
			m_rgstr[i].Set(m_rgstr[i + 1]);
		m_c--;
		if ((ui = Store()) != ERROR_SUCCESS)
			return ui;
	}
	else
		DEBUGMSG("Specifed source is not in the list.");
	return RepointLastUsed(chType);
}

UINT CSourceList3::ClearAll(ICHAR chType)
{
	if (!m_fMayModify)
		return ERROR_ACCESS_DENIED;
	{
		CElevate elevate(m_fElevate);
		CText strName;
		if (m_keyType.Create(m_key, SourceSubKey(chType)) != ERROR_SUCCESS)
			return ERROR_FUNCTION_FAILED;
		while (m_keyType.EnumValue(0, strName) == ERROR_SUCCESS)
			if (RegDeleteValueW(m_keyType, strName) != ERROR_SUCCESS)
				return ERROR_FUNCTION_FAILED;
	}
	ICHAR ch;
	CText strPath;
	if (LastUsed(ch, strPath) && ch == chType)
		return ClearLastUsed();
	return ERROR_SUCCESS;
}

UINT CSourceList3::AddDisk(DWORD dwDisk, const ICHAR* szLabel, const ICHAR* szPrompt)
{
	if (!m_fMayModify)
		return ERROR_ACCESS_DENIED;
	CElevate elevate(m_fElevate);
	CKey3 key;
	ICHAR szDisk[12];
	CText str;
	wsprintfW(szDisk, L"%u", dwDisk);
	str.Set(szLabel ? szLabel : L"");
	str.Add(L";");
	str.Add(szPrompt ? szPrompt : L"");
	return key.Create(m_key, L"Media") == ERROR_SUCCESS && key.SetText(szDisk, str) == ERROR_SUCCESS ? ERROR_SUCCESS : ERROR_FUNCTION_FAILED;
}

UINT CSourceList3::ClearDisk(DWORD dwDisk)
{
	if (!m_fMayModify)
		return ERROR_ACCESS_DENIED;
	CElevate elevate(m_fElevate);
	CKey3 key;
	ICHAR szDisk[12];
	wsprintfW(szDisk, L"%u", dwDisk);
	if (key.Create(m_key, L"Media") != ERROR_SUCCESS)
		return ERROR_FUNCTION_FAILED;
	LONG lError = RegDeleteValueW(key, szDisk);
	return lError == ERROR_SUCCESS || lError == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : ERROR_FUNCTION_FAILED;
}

// szValue 0 removes. ERROR_NO_MORE_ITEMS: the last used source is to be one that is not in its list
UINT CSourceList3::SetInfo(srcpropEnum prop, const ICHAR* szValue, ICHAR chType)
{
	if (prop == srcpropLastUsedSource)
	{
		if (!szValue)
			return ClearLastUsed();
		// (no kind of source given: there is no list to find the source in, and no letter for the value)
		if (chType != chNetSource && chType != chURLSource && chType != chMediaSource)
			return ERROR_INVALID_PARAMETER;
		UINT ui = Load(chType, false);
		if (ui != ERROR_SUCCESS)
			return ui;
		DWORD i = Find(chType, szValue);
		if (!i)
			return ERROR_NO_MORE_ITEMS;
		CText str;
		ICHAR rgch[16];
		wsprintfW(rgch, L"%c;%d;", chType, i);
		str.Set(rgch);
		str.Add(szValue);
		CElevate elevate(m_fElevate);
		return m_key.SetText(L"LastUsedSource", str, REG_EXPAND_SZ) == ERROR_SUCCESS ? ERROR_SUCCESS : ERROR_FUNCTION_FAILED;
	}
	if (prop == srcpropLastUsedType || prop == srcpropNone)
		return ERROR_UNKNOWN_PROPERTY;
	if (!m_fMayModify)
		return ERROR_ACCESS_DENIED;
	if (szValue && lstrlenW(szValue) > cchSource3)
		return ERROR_INVALID_PARAMETER;
	CElevate elevate(m_fElevate);
	CKey3 key;
	const ICHAR* szName = L"PackageName";
	HKEY hKey = m_key;
	if (prop != srcpropPackageName)
	{
		if (!szValue)
			return ERROR_SUCCESS;
		if (key.Create(m_key, L"Media") != ERROR_SUCCESS)
			return ERROR_FUNCTION_FAILED;
		hKey = key;
		szName = prop == srcpropMediaPath ? L"MediaPackage" : L"DiskPrompt";
	}
	LONG lError = szValue ? RegSetValueExW(hKey, szName, 0, REG_SZ, (const BYTE*)szValue, (lstrlenW(szValue) + 1) * sizeof(ICHAR))
								 : RegDeleteValueW(hKey, szName);
	return lError == ERROR_SUCCESS || (!szValue && lError == ERROR_FILE_NOT_FOUND) ? ERROR_SUCCESS : ERROR_FUNCTION_FAILED;
}

// The arguments all functions of source lists share. rchType is 0 if the options name no type.
static UINT SourceArgs(const ICHAR* szCode, const ICHAR* szSid, DWORD dwContext, DWORD dwOptions, ICHAR* szSquid, CWho3& rWho, bool& rfPatch, ICHAR& rchType)
{
	if (!PackCode3(szCode, szSquid) || !CodeType(dwOptions, rfPatch))
		return ERROR_INVALID_PARAMETER;
	if (dwContext != MSIINSTALLCONTEXT_MACHINE && dwContext != MSIINSTALLCONTEXT_USERMANAGED && dwContext != MSIINSTALLCONTEXT_USERUNMANAGED)
		return ERROR_INVALID_PARAMETER;
	if (szSid && (dwContext == MSIINSTALLCONTEXT_MACHINE || !*szSid || !lstrcmpiW(szSid, szLocalSystemSID)))
		return ERROR_INVALID_PARAMETER;
	if (!SourceType(dwOptions, rchType))
	{
		if (dwOptions & 0xffff)
			return ERROR_INVALID_PARAMETER;
		rchType = 0;
	}
	UINT ui = Who3(szSid, dwContext, rWho);
	if (dwContext == MSIINSTALLCONTEXT_USERUNMANAGED && !rWho.fMe && (ui == ERROR_SUCCESS || ui == ERROR_ACCESS_DENIED))
		return ERROR_INVALID_PARAMETER;       // his part of the registry may be roamed away
	return ui;
}

static bool TextFits(const ICHAR* sz) { return *sz && lstrlenW(sz) <= cchSource3; }

// the work of the service for a change, with the caller's rights
UINT SourceListChange3(const ICHAR* szCode, const ICHAR* szSid, DWORD dwContext, DWORD dwOptions, int op, DWORD dwDiskOrIndex, const ICHAR* szText, const ICHAR* szPrompt)
{
	ICHAR szSquid[cchGUIDPacked + 1], chType;
	CWho3 who;
	bool fPatch;
	UINT ui = SourceArgs(szCode, szSid, dwContext, dwOptions, szSquid, who, fPatch, chType);
	if (ui != ERROR_SUCCESS)
		return ui;
	// What the functions of msi.dll look at before they call is looked at here again: a program can call the
	// service without them. No kind of source would be taken for a disk, and a text of any length stored.
	if (op != srcopResolve && !chType)
		return ERROR_INVALID_PARAMETER;
	switch (op)
	{
	case srcopAdd:
	case srcopAddAt:
	case srcopClear:
		if (chType == chMediaSource)
		{
			if ((szText && !TextFits(szText)) || (szPrompt && !TextFits(szPrompt)))
				return ERROR_INVALID_PARAMETER;
		}
		else if (!szText || !TextFits(szText))
			return ERROR_INVALID_PARAMETER;
		break;
	}
	CSourceList3 list;
	if ((ui = list.Open(who, szSquid, fPatch, true)) != ERROR_SUCCESS)
		return ui;
	bool fMedia = chType == chMediaSource;
	switch (op)
	{
	case srcopAdd:
	case srcopAddAt:    return fMedia ? list.AddDisk(dwDiskOrIndex, szText, szPrompt) : list.Add(chType, szText, op == srcopAdd ? 0 : dwDiskOrIndex);
	case srcopClear:    return fMedia ? list.ClearDisk(dwDiskOrIndex) : list.Clear(chType, szText);
	case srcopClearAll: return list.ClearAll(chType);
	case srcopResolve:  return list.ClearLastUsed();
	}
	return ERROR_INVALID_PARAMETER;
}

UINT SourceListSetInfo3(const ICHAR* szCode, const ICHAR* szSid, DWORD dwContext, DWORD dwOptions, const ICHAR* szProperty, const ICHAR* szValue)
{
	ICHAR szSquid[cchGUIDPacked + 1], chType;
	CWho3 who;
	bool fPatch;
	UINT ui = SourceArgs(szCode, szSid, dwContext, dwOptions, szSquid, who, fPatch, chType);
	if (ui != ERROR_SUCCESS)
		return ui;
	CSourceList3 list;
	if ((ui = list.Open(who, szSquid, fPatch, true)) != ERROR_SUCCESS)
		return ui;
	return list.SetInfo(SourceProperty(szProperty), szValue, chType);
}

// the service for one call
class CServer3
{
public:
	CServer3() : m_piServer(0)
	{
		HRESULT hRes = OLE32::CoInitialize(0);
		m_fUninit = SUCCEEDED(hRes);
		m_fCom = m_fUninit || hRes == RPC_E_CHANGED_MODE;
	}
	~CServer3()
	{
		if (m_piServer)
			m_piServer->Release();
		if (m_fUninit)
			OLE32::CoUninitialize();
	}
	UINT Connect()
	{
		if (!m_fCom)
			return ERROR_FUNCTION_FAILED;
		m_piServer = ENG::CreateMsiServer();
		if (!m_piServer)
			return ERROR_INSTALL_SERVICE_FAILURE;
		DEBUGMSG("Connected to service.");
		return ERROR_SUCCESS;
	}
	IMsiServer* operator->() { return m_piServer; }
private:
	IMsiServer* m_piServer;
	bool m_fCom, m_fUninit;
};

static UINT AskSourceListChange(const ICHAR* szCode, const ICHAR* szSid, DWORD dwContext, DWORD dwOptions, int op, DWORD dwDiskOrIndex, const ICHAR* szText, const ICHAR* szPrompt)
{
	CForbidTokenChangesDuringCall impForbid;
	ICHAR szSquid[cchGUIDPacked + 1], chType;
	CWho3 who;
	bool fPatch;
	// all that can be refused is refused here
	UINT ui = SourceArgs(szCode, szSid, dwContext, dwOptions, szSquid, who, fPatch, chType);
	if (ui == ERROR_SUCCESS)
	{
		CSourceList3 list;
		ui = list.Open(who, szSquid, fPatch, false);
	}
	if (ui != ERROR_SUCCESS)
		return ui;
	CServer3 server;
	if ((ui = server.Connect()) != ERROR_SUCCESS)
		return ui;
	return server->SourceListChange(szCode, szSid, dwContext, dwOptions, op, dwDiskOrIndex, szText, szPrompt);
}


static UINT AddSourceEx(const ICHAR* szCode, const ICHAR* szSid, DWORD dwContext, DWORD dwOptions, const ICHAR* szSource, DWORD iIndex)
{
	ICHAR ch;
	if (!SourceType(dwOptions, ch) || ch == chMediaSource || !szSource || !TextFits(szSource))
		return ERROR_INVALID_PARAMETER;
	return AskSourceListChange(szCode, szSid, dwContext, dwOptions, iIndex ? srcopAddAt : srcopAdd, iIndex, szSource, 0);
}

static UINT ClearSource(const ICHAR* szCode, const ICHAR* szSid, DWORD dwContext, DWORD dwOptions, const ICHAR* szSource)
{
	ICHAR ch;
	if (!SourceType(dwOptions, ch) || ch == chMediaSource || !szSource || !TextFits(szSource))
		return ERROR_INVALID_PARAMETER;
	return AskSourceListChange(szCode, szSid, dwContext, dwOptions, srcopClear, 0, szSource, 0);
}

static UINT ClearAllEx(const ICHAR* szCode, const ICHAR* szSid, DWORD dwContext, DWORD dwOptions)
{
	ICHAR ch;
	if (!SourceType(dwOptions, ch))
		return ERROR_INVALID_PARAMETER;
	return AskSourceListChange(szCode, szSid, dwContext, dwOptions, srcopClearAll, 0, 0, 0);
}

static UINT ForceResolutionEx(const ICHAR* szCode, const ICHAR* szSid, DWORD dwContext, DWORD dwOptions)
{
	return AskSourceListChange(szCode, szSid, dwContext, dwOptions, srcopResolve, 0, 0, 0);
}

static UINT AddMediaDisk(const ICHAR* szCode, const ICHAR* szSid, DWORD dwContext, DWORD dwOptions, DWORD dwDisk, const ICHAR* szLabel, const ICHAR* szPrompt)
{
	if ((dwOptions & 0xffff) || (szLabel && !TextFits(szLabel)) || (szPrompt && !TextFits(szPrompt)))
		return ERROR_INVALID_PARAMETER;
	return AskSourceListChange(szCode, szSid, dwContext, dwOptions | MSISOURCETYPE_MEDIA, srcopAdd, dwDisk, szLabel, szPrompt);
}

static UINT ClearMediaDisk(const ICHAR* szCode, const ICHAR* szSid, DWORD dwContext, DWORD dwOptions, DWORD dwDisk)
{
	if (dwOptions & 0xffff)
		return ERROR_INVALID_PARAMETER;
	return AskSourceListChange(szCode, szSid, dwContext, dwOptions | MSISOURCETYPE_MEDIA, srcopClear, dwDisk, 0, 0);
}

static UINT OpenList(const ICHAR* szCode, const ICHAR* szSid, DWORD dwContext, DWORD dwOptions, CSourceList3& rList)
{
	ICHAR szSquid[cchGUIDPacked + 1], ch;
	CWho3 who;
	bool fPatch;
	UINT ui = SourceArgs(szCode, szSid, dwContext, dwOptions, szSquid, who, fPatch, ch);
	return ui == ERROR_SUCCESS ? rList.Open(who, szSquid, fPatch, false) : ui;
}

static UINT GetInfoList(const ICHAR* szCode, const ICHAR* szSid, DWORD dwContext, DWORD dwOptions, const ICHAR* szProperty, bool fValue, bool fSize, CText& rValue)
{
	CForbidTokenChangesDuringCall impForbid;
	if (!szProperty || (fValue && !fSize))
		return ERROR_INVALID_PARAMETER;
	CSourceList3 list;
	UINT ui = OpenList(szCode, szSid, dwContext, dwOptions, list);
	return ui == ERROR_SUCCESS ? list.GetInfo(SourceProperty(szProperty), rValue) : ui;
}

static UINT SetInfoList(const ICHAR* szCode, const ICHAR* szSid, DWORD dwContext, DWORD dwOptions, const ICHAR* szProperty, const ICHAR* szValue)
{
	CForbidTokenChangesDuringCall impForbid;
	if (!szProperty)
		return ERROR_INVALID_PARAMETER;
	{
		CSourceList3 list;
		UINT ui = OpenList(szCode, szSid, dwContext, dwOptions, list);
		if (ui != ERROR_SUCCESS)
			return ui;
	}
	srcpropEnum prop = SourceProperty(szProperty);
	ICHAR ch;
	if (prop == srcpropNone)
		return ERROR_UNKNOWN_PROPERTY;
	if (prop == srcpropLastUsedSource ? !SourceType(dwOptions, ch) || ch == chMediaSource : (dwOptions & 0xffff) != 0)
		return ERROR_INVALID_PARAMETER;
	UINT ui;
	{
		CServer3 server;
		if ((ui = server.Connect()) != ERROR_SUCCESS)
			return ui;
		ui = server->SourceListSetInfo(szCode, szSid, dwContext, dwOptions, szProperty, szValue);
	}
	if (ui == ERROR_NO_MORE_ITEMS && prop == srcpropLastUsedSource && szValue)
	{
		// not in the list yet: it is put there first
		if ((ui = AddSourceEx(szCode, szSid, dwContext, dwOptions, szValue, 0)) != ERROR_SUCCESS)
			return ui;
		CServer3 server;
		if ((ui = server.Connect()) == ERROR_SUCCESS)
			ui = server->SourceListSetInfo(szCode, szSid, dwContext, dwOptions, szProperty, szValue);
	}
	return ui;
}

//____________________________________________________________________________
//
// enumerations: an index is 0 or the one after the last of the same call in this thread
//____________________________________________________________________________

enum enumEnum { enumProducts = 1, enumPatches, enumSources, enumDisks };

class CEnumOrder
{
public:
	bool Allowed(enumEnum e, DWORD dwHash, DWORD iIndex);
	void Done(enumEnum e, DWORD dwHash, DWORD iIndex, bool fMore);
private:
	enum { cEntries = 64 };
	struct { DWORD dwThread; enumEnum e; DWORD dwHash; DWORD iNext; } m_rg[cEntries];
	DWORD m_iVictim;
	LONG  m_lLock;
	void Lock() { while (InterlockedExchange(&m_lLock, 1)) Sleep(1); }
	void Unlock() { InterlockedExchange(&m_lLock, 0); }
	int Find(enumEnum e) const
	{
		DWORD dwThread = MsiGetCurrentThreadId();
		for (int i = 0; i < cEntries; i++)
			if (m_rg[i].e == e && m_rg[i].dwThread == dwThread)
				return i;
		return -1;
	}
};
static CEnumOrder g_enumOrder;    // zero at the start

bool CEnumOrder::Allowed(enumEnum e, DWORD dwHash, DWORD iIndex)
{
	if (iIndex == 0)
		return true;
	Lock();
	int i = Find(e);
	bool f = i >= 0 && m_rg[i].dwHash == dwHash && m_rg[i].iNext == iIndex;
	Unlock();
	return f;
}

void CEnumOrder::Done(enumEnum e, DWORD dwHash, DWORD iIndex, bool fMore)
{
	Lock();
	int i = Find(e);
	if (!fMore)
	{
		if (i >= 0)
			m_rg[i].dwThread = 0, m_rg[i].e = (enumEnum)0;
	}
	else
	{
		if (i < 0)
		{
			for (i = 0; i < cEntries && m_rg[i].dwThread; i++)
				;
			if (i == cEntries)
				i = m_iVictim++ % cEntries;
		}
		m_rg[i].dwThread = MsiGetCurrentThreadId();
		m_rg[i].e = e;
		m_rg[i].dwHash = dwHash;
		m_rg[i].iNext = iIndex + 1;
	}
	Unlock();
}

static DWORD HashArgs(const ICHAR* sz1, const ICHAR* sz2, DWORD dw1, DWORD dw2)
{
	DWORD dw = dw1 * 31 + dw2 + 5381;
	const ICHAR* rgsz[2] = { sz1, sz2 };
	for (int i = 0; i < 2; i++)
	{
		for (const ICHAR* pch = rgsz[i]; pch && *pch; pch++)
			dw = dw * 33 + (ICHAR)(INT_PTR)CharUpperW((LPWSTR)(UINT_PTR)*pch);
		dw = dw * 33 + (rgsz[i] ? 1 : 0);
	}
	return dw;
}

// The users an enumeration of a context goes over: one, or all there are for S-1-1-0
static bool NextUser(const ICHAR* szSid, bool fEveryone, const ICHAR* szMe, DWORD dwContext, DWORD iUser, CWho3& rWho)
{
	rWho.dwContext = dwContext;
	rWho.fMe = false;
	if (dwContext == MSIINSTALLCONTEXT_MACHINE || !fEveryone)
	{
		if (iUser)
			return false;
		IStrCopy(rWho.szSid, dwContext == MSIINSTALLCONTEXT_MACHINE ? szLocalSystemSID : szSid);
	}
	else
	{
		// The users are those with a key of their own under the machine's. A user who has products that are
		// advertised to him and nothing installed has none under UserData: his products are in his own part of
		// the registry alone, which is at hand for the caller and for nobody else. So the caller comes after
		// the others if he was not among them: SP3 lists such a product for S-1-1-0 (msitest, "advertised").
		CKey3 key;
		bool fKey = key.Open(HKEY_LOCAL_MACHINE, dwContext == MSIINSTALLCONTEXT_USERMANAGED ? szManaged3 : szUserData3) == ERROR_SUCCESS;
		bool fMeSeen = false;
		for (DWORD i = 0; ; i++)
		{
			if (!fKey || !key.EnumKey(i, rWho.szSid, cchMaxSID))
			{
				if (dwContext != MSIINSTALLCONTEXT_USERUNMANAGED || fMeSeen || !szMe || !*szMe || iUser)
					return false;
				IStrCopy(rWho.szSid, szMe);
				break;
			}
			if (!rWho.szSid[0])
				continue;
			if (!lstrcmpiW(rWho.szSid, szMe))
				fMeSeen = true;
			if (lstrcmpiW(rWho.szSid, szLocalSystemSID) && !iUser--)
				break;
		}
	}
	rWho.fMe = dwContext != MSIINSTALLCONTEXT_MACHINE && !lstrcmpiW(rWho.szSid, szMe);
	return true;
}

// the products of one user and context, or one of them
static bool NextProduct(const CWho3& rWho, const ICHAR* szOnly, DWORD iProduct, ICHAR* szSquid)
{
	INSTALLSTATE is;
	if (szOnly)
	{
		IStrCopy(szSquid, szOnly);
		return iProduct == 0 && ProductState3(rWho, szSquid, is);
	}
	CKey3 key;
	LONG lError = rWho.dwContext == MSIINSTALLCONTEXT_USERUNMANAGED && !rWho.fMe ? OpenUserData3(rWho, L"Products", 0, 0, key)
																										  : OpenAdvertised3(rWho, L"Products", 0, 0, key);
	if (lError != ERROR_SUCCESS)
		return false;
	for (DWORD i = 0; key.EnumKey(i, szSquid, cchGUIDPacked + 1); i++)
		if (szSquid[0] && ProductState3(rWho, szSquid, is) && !iProduct--)
			return true;
	return false;
}

static const DWORD rgdwOrder3[3] = { MSIINSTALLCONTEXT_MACHINE, MSIINSTALLCONTEXT_USERMANAGED, MSIINSTALLCONTEXT_USERUNMANAGED };

// user and context of an enumeration; rfEveryone for S-1-1-0
static UINT EnumArgs(const ICHAR* szSid, DWORD dwContext, ICHAR* szMe, bool& rfEveryone)
{
	rfEveryone = false;
	szMe[0] = 0;
	if (szSid && (!*szSid || !lstrcmpiW(szSid, szLocalSystemSID) || dwContext == MSIINSTALLCONTEXT_MACHINE || lstrlenW(szSid) > cchMaxSID))
		return ERROR_INVALID_PARAMETER;
	if (!(dwContext & MSIINSTALLCONTEXT_ALL) || (dwContext & ~MSIINSTALLCONTEXT_ALL))
		return ERROR_INVALID_PARAMETER;
	if (dwContext != MSIINSTALLCONTEXT_MACHINE)
	{
		DWORD dwError = GetCurrentUserStringSID(szMe);
		if (dwError != ERROR_SUCCESS)
			return dwError;
		rfEveryone = szSid && !lstrcmpiW(szSid, szEveryone3);
		if (szSid && lstrcmpiW(szSid, szMe) && !IsAdmin())
			return ERROR_ACCESS_DENIED;
	}
	return ERROR_SUCCESS;
}

static UINT EnumProductsEx(const ICHAR* szProduct, const ICHAR* szSid, DWORD dwContext, DWORD iIndex, ICHAR* szCode, DWORD* pdwContext, CText& rSid)
{
	ICHAR szOnly[cchGUIDPacked + 1], szSquid[cchGUIDPacked + 1], szMe[cchMaxSID + 1];
	bool fEveryone;
	if (szProduct && !PackCode3(szProduct, szOnly))
		return ERROR_INVALID_PARAMETER;
	UINT ui = EnumArgs(szSid, dwContext, szMe, fEveryone);
	if (ui != ERROR_SUCCESS)
		return ui;
	for (int c = 0; c < 3; c++)
	{
		CWho3 who;
		if (!(dwContext & rgdwOrder3[c]))
			continue;
		for (DWORD iUser = 0; NextUser(szSid ? szSid : szMe, fEveryone, szMe, rgdwOrder3[c], iUser, who); iUser++)
			for (DWORD i = 0; NextProduct(who, szProduct ? szOnly : 0, i, szSquid); i++)
			{
				if (iIndex--)
					continue;
				if (!UnpackCode3(szSquid, szCode))
					return ERROR_BAD_CONFIGURATION;
				*pdwContext = who.dwContext;
				rSid.Set(who.dwContext == MSIINSTALLCONTEXT_MACHINE ? L"" : who.szSid);
				return ERROR_SUCCESS;
			}
	}
	return ERROR_NO_MORE_ITEMS;
}

//____________________________________________________________________________
//
// patches
//____________________________________________________________________________

// the transforms of a patch that is applied; the last installer to touch the product may have been a 2.0
static bool PatchApplied(const CWho3& rWho, const ICHAR* szPatch, const ICHAR* szProduct, CText& rTransforms)
{
	CKey3 key;
	return OpenAdvertised3(rWho, L"Products", szProduct, L"Patches", key) == ERROR_SUCCESS &&
		key.Value(szPatch, rTransforms) == ERROR_SUCCESS;
}

struct PatchProperty3 { const ICHAR* szName; const ICHAR* szDefault; };
static const PatchProperty3 rgPatchProperty[] =
{
	{ L"Installed", L"" }, { L"MSI3", L"" }, { L"Uninstallable", L"" }, { L"State", L"1" }, { L"PatchType", L"" },
	{ L"LUAEnabled", L"" }, { L"DisplayName", L"" }, { L"MoreInfoURL", L"" }, { 0, 0 },
};

UINT PatchInfo3(const CWho3& rWho, const ICHAR* szPatch, const ICHAR* szProduct, const ICHAR* szProperty, CText& rValue)
{
	CText strTransforms;
	CKey3 key;
	bool fApplied = PatchApplied(rWho, szPatch, szProduct, strTransforms);
	CText strPatch;
	strPatch.Set(L"Patches\\");
	strPatch.Add(szPatch);
	bool fKnown = OpenUserData3(rWho, L"Products", szProduct, strPatch, key) == ERROR_SUCCESS;
	if (!fApplied && !fKnown)
		return ERROR_UNKNOWN_PATCH;

	if (!lstrcmpW(szProperty, L"Transforms"))
	{
		if (rWho.dwContext == MSIINSTALLCONTEXT_USERUNMANAGED && !rWho.fMe)
			return ERROR_INVALID_PARAMETER;
		if (!fApplied)
			return ERROR_UNKNOWN_PATCH;
		rValue.Set(strTransforms);
		return ERROR_SUCCESS;
	}
	if (!lstrcmpW(szProperty, L"LocalPackage"))
	{
		CKey3 keyPatch;
		if (OpenUserData3(rWho, L"Patches", szPatch, 0, keyPatch) != ERROR_SUCCESS)
			return ERROR_UNKNOWN_PATCH;
		LONG lError = keyPatch.Value(L"LocalPackage", rValue);
		return lError == ERROR_SUCCESS || lError == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : ERROR_BAD_CONFIGURATION;
	}
	if (!lstrcmpW(szProperty, L"InstallDate"))
		szProperty = L"Installed";
	else if (!lstrcmpW(szProperty, L"Installed"))
		return ERROR_UNKNOWN_PROPERTY;
	for (const PatchProperty3* p = rgPatchProperty; p->szName; p++)
		if (!lstrcmpW(szProperty, p->szName))
		{
			if (!fKnown)
				rValue.Set(p->szDefault);
			else
			{
				LONG lError = key.Value(p->szName, rValue);
				if (lError != ERROR_SUCCESS && lError != ERROR_FILE_NOT_FOUND)
					return ERROR_BAD_CONFIGURATION;
			}
			return ERROR_SUCCESS;
		}
	return ERROR_UNKNOWN_PROPERTY;
}

static DWORD PatchState(const CWho3& rWho, const ICHAR* szPatch, const ICHAR* szProduct)
{
	CText str;
	if (PatchInfo3(rWho, szPatch, szProduct, L"State", str) != ERROR_SUCCESS || str.Length() != 1)
		return 0;
	return str[0] - '0';
}

// a patch in the user's own part of the registry whose package is not on this machine came with a roaming profile
static bool PatchRoamed(const CWho3& rWho, const ICHAR* szPatch, const ICHAR* szProduct)
{
	if (rWho.dwContext != MSIINSTALLCONTEXT_USERUNMANAGED || !rWho.fMe)
		return false;
	CText str;
	return PatchInfo3(rWho, szPatch, szProduct, L"LocalPackage", str) == ERROR_UNKNOWN_PATCH;
}

// The patches of one product. Applied ones alone come in the order they were applied; else first those with
// transforms, then the others the installer remembers.
UINT EnumPatches3(const CWho3& rWho, const ICHAR* szProduct, DWORD dwFilter, DWORD iIndex, ICHAR* szPatch, DWORD& rdwState)
{
	CKey3 keyApplied, keyKnown;
	bool fApplied = OpenAdvertised3(rWho, L"Products", szProduct, L"Patches", keyApplied) == ERROR_SUCCESS;
	bool fKnown = OpenUserData3(rWho, L"Products", szProduct, L"Patches", keyKnown) == ERROR_SUCCESS;
	if (dwFilter == MSIPATCHSTATE_APPLIED)
	{
		CText strList;
		DWORD dwType;
		if (fApplied ? keyApplied.Value(L"Patches", strList, &dwType) != ERROR_SUCCESS
						 : !fKnown || keyKnown.Value(L"AllPatches", strList, &dwType) != ERROR_SUCCESS)
			return ERROR_NO_MORE_ITEMS;
		if (dwType != REG_MULTI_SZ)
			return dwType == REG_SZ && !strList.Length() ? ERROR_NO_MORE_ITEMS : ERROR_BAD_CONFIGURATION;
		for (const ICHAR* pch = strList; *pch; pch += lstrlenW(pch) + 1)
		{
			if (lstrlenW(pch) != cchGUIDPacked)
				return ERROR_BAD_CONFIGURATION;
			if (PatchRoamed(rWho, pch, szProduct) || PatchState(rWho, pch, szProduct) != MSIPATCHSTATE_APPLIED || iIndex--)
				continue;
			IStrCopy(szPatch, pch);
			rdwState = MSIPATCHSTATE_APPLIED;
			return ERROR_SUCCESS;
		}
		return ERROR_NO_MORE_ITEMS;
	}
	if (fApplied && (dwFilter & MSIPATCHSTATE_APPLIED))
	{
		// as the registry has them: in the order in which they were registered, not that of the list
		CText strName;
		for (DWORD i = 0; keyApplied.EnumValue(i, strName) == ERROR_SUCCESS; i++)
		{
			if (strName.Length() != cchGUIDPacked || PatchRoamed(rWho, strName, szProduct))
				continue;
			rdwState = PatchState(rWho, strName, szProduct);
			if (rdwState != MSIPATCHSTATE_APPLIED || iIndex--)
				continue;
			IStrCopy(szPatch, strName);
			return ERROR_SUCCESS;
		}
		dwFilter &= ~MSIPATCHSTATE_APPLIED;
	}
	if (fKnown && dwFilter)
		for (DWORD i = 0; keyKnown.EnumKey(i, szPatch, cchGUIDPacked + 1); i++)
		{
			rdwState = szPatch[0] ? PatchState(rWho, szPatch, szProduct) : 0;
			if ((rdwState & dwFilter) && !iIndex--)
				return ERROR_SUCCESS;
		}
	return ERROR_NO_MORE_ITEMS;
}

// patches of which only the source list is known (MsiSourceListAddSourceEx for a patch that is still to come)
static bool RegisteredPatch(const CWho3& rWho, DWORD& riIndex, ICHAR* szPatch)
{
	CKey3 key, keyPackage;
	if (OpenAdvertised3(rWho, L"Patches", 0, 0, key) != ERROR_SUCCESS)
		return false;
	for (DWORD i = 0; key.EnumKey(i, szPatch, cchGUIDPacked + 1); i++)
		if (szPatch[0] && OpenUserData3(rWho, L"Patches", szPatch, 0, keyPackage) == ERROR_FILE_NOT_FOUND && !riIndex--)
			return true;
	return false;
}

static UINT EnumPatchesEx(const ICHAR* szProduct, const ICHAR* szSid, DWORD dwContext, DWORD dwFilter, DWORD iIndex, ICHAR* szPatch, ICHAR* szTarget, DWORD* pdwContext, CText& rSid)
{
	ICHAR szOnly[cchGUIDPacked + 1], szSquid[cchGUIDPacked + 1], szPatchSquid[cchGUIDPacked + 1], szMe[cchMaxSID + 1];
	bool fEveryone;
	if (szProduct && !PackCode3(szProduct, szOnly))
		return ERROR_INVALID_PARAMETER;
	if (!(dwFilter & MSIPATCHSTATE_ALL) || (dwFilter & ~MSIPATCHSTATE_ALL))
		return ERROR_INVALID_PARAMETER;
	UINT ui = EnumArgs(szSid, dwContext, szMe, fEveryone);
	if (ui != ERROR_SUCCESS)
		return ui;
	if (szSid && !fEveryone && lstrcmpiW(szSid, szMe) && dwContext == MSIINSTALLCONTEXT_USERUNMANAGED && dwFilter == MSIPATCHSTATE_REGISTERED)
		return ERROR_INVALID_PARAMETER;
	for (int c = 0; c < 3; c++)
	{
		CWho3 who;
		if (!(dwContext & rgdwOrder3[c]))
			continue;
		for (DWORD iUser = 0; NextUser(szSid ? szSid : szMe, fEveryone, szMe, rgdwOrder3[c], iUser, who); iUser++)
		{
			DWORD dwState = 0;
			bool fHit = false;
			szTarget[0] = 0;
			for (DWORD i = 0; !fHit && NextProduct(who, szProduct ? szOnly : 0, i, szSquid); i++)
			{
				for (DWORD iPatch = 0; !fHit && (ui = EnumPatches3(who, szSquid, dwFilter, iPatch, szPatchSquid, dwState)) == ERROR_SUCCESS; iPatch++)
					if (!iIndex--)
						fHit = true;
				if (fHit ? !UnpackCode3(szSquid, szTarget) : ui != ERROR_NO_MORE_ITEMS)
					return ERROR_BAD_CONFIGURATION;
			}
			if (!fHit && !szProduct && (dwFilter & MSIPATCHSTATE_REGISTERED))
				fHit = RegisteredPatch(who, iIndex, szPatchSquid);
			if (!fHit)
				continue;
			if (!UnpackCode3(szPatchSquid, szPatch))
				return ERROR_BAD_CONFIGURATION;
			*pdwContext = who.dwContext;
			rSid.Set(who.dwContext == MSIINSTALLCONTEXT_MACHINE ? L"" : who.szSid);
			return ERROR_SUCCESS;
		}
	}
	return ERROR_NO_MORE_ITEMS;
}

//____________________________________________________________________________
//
// one product of one user
//____________________________________________________________________________

enum placeEnum { placeAdvertised, placeInstalled, placeSourceList };
struct ProductProperty3 { const ICHAR* szName; const ICHAR* szValue; placeEnum place; bool fSquid; };
static const ProductProperty3 rgProductProperty[] =
{
	{ L"Transforms",           L"Transforms",       placeAdvertised, false }, { L"Language",         L"Language",         placeAdvertised, false },
	{ L"ProductName",          L"ProductName",      placeAdvertised, false }, { L"PackageCode",      L"PackageCode",      placeAdvertised, true  },
	{ L"Version",              L"Version",          placeAdvertised, false }, { L"AssignmentType",   L"Assignment",       placeAdvertised, false },
	{ L"AdvertiseFlags",       L"AdvertiseFlags",   placeAdvertised, false }, { L"Assigned",         L"Assigned",         placeAdvertised, false },
	{ L"ProductIcon",          L"ProductIcon",      placeAdvertised, false }, { L"Clients",          L"Clients",          placeAdvertised, false },
	{ L"InstanceType",         L"InstanceType",     placeAdvertised, false }, { L"AuthorizedLUAApp", L"AuthorizedLUAApp", placeAdvertised, false },
	{ L"InstalledProductName", L"DisplayName",      placeInstalled,  false }, { L"VersionString",    L"DisplayVersion",   placeInstalled,  false },
	{ L"HelpLink",             L"HelpLink",         placeInstalled,  false }, { L"HelpTelephone",    L"HelpTelephone",    placeInstalled,  false },
	{ L"InstallLocation",      L"InstallLocation",  placeInstalled,  false }, { L"InstallSource",    L"InstallSource",    placeInstalled,  false },
	{ L"InstallDate",          L"InstallDate",      placeInstalled,  false }, { L"Publisher",        L"Publisher",        placeInstalled,  false },
	{ L"LocalPackage",         L"LocalPackage",     placeInstalled,  false }, { L"URLInfoAbout",     L"URLInfoAbout",     placeInstalled,  false },
	{ L"URLUpdateInfo",        L"URLUpdateInfo",    placeInstalled,  false }, { L"VersionMinor",     L"VersionMinor",     placeInstalled,  false },
	{ L"VersionMajor",         L"VersionMajor",     placeInstalled,  false }, { L"RegOwner",         L"RegOwner",         placeInstalled,  false },
	{ L"RegCompany",           L"RegCompany",       placeInstalled,  false }, { L"ProductID",        L"ProductID",        placeInstalled,  false },
	{ L"WindowsInstaller",     L"WindowsInstaller", placeInstalled,  false }, { L"ManagedLocalPackage", L"ManagedLocalPackage", placeInstalled, false },
	{ L"PackageName",          L"PackageName",      placeSourceList, false }, { L"LastUsedSource",   L"LastUsedSource",   placeSourceList, false },
	{ L"LastUsedType",         L"LastUsedSource",   placeSourceList, false }, { L"MediaPackagePath", L"MediaPackage",     placeSourceList, false },
	{ L"DiskPrompt",           L"DiskPrompt",       placeSourceList, false }, { 0, 0, placeAdvertised, false },
};

UINT ProductInfo3(const CWho3& rWho, const ICHAR* szSquid, const ICHAR* szProperty, CText& rValue)
{
	const ProductProperty3* p = rgProductProperty;
	while (p->szName && lstrcmpW(p->szName, szProperty))
		p++;
	if (!p->szName)
		return ERROR_UNKNOWN_PROPERTY;
	CKey3 key;
	LONG lError;
	const ICHAR* szValue = p->szValue;
	if (p->place == placeInstalled)
	{
		if (!Installed3(rWho, szSquid))
			return ERROR_UNKNOWN_PROPERTY;
		lError = OpenUserData3(rWho, L"Products", szSquid, L"InstallProperties", key);
		if (!lstrcmpW(szValue, L"LocalPackage"))
			szValue = LocalPackageValue(rWho);
	}
	else
	{
		if (rWho.dwContext == MSIINSTALLCONTEXT_USERUNMANAGED && !rWho.fMe)
			return ERROR_UNKNOWN_PROPERTY;
		lError = OpenAdvertised3(rWho, L"Products", szSquid, p->place == placeSourceList ? L"SourceList" : 0, key);
	}
	if (lError != ERROR_SUCCESS)
		return lError == ERROR_FILE_NOT_FOUND ? ERROR_UNKNOWN_PRODUCT : lError;
	lError = key.Value(szValue, rValue);
	if (lError == ERROR_FILE_NOT_FOUND)
	{
		if (!lstrcmpW(szValue, L"AuthorizedLUAApp"))   // not one that users may patch: only 3.0 writes this down
			rValue.Set(L"0");
		else
			rValue.Free();
		return ERROR_SUCCESS;
	}
	if (lError == ERROR_SUCCESS && p->fSquid)
	{
		ICHAR szGuid[cchGUID + 1];
		if (!UnpackCode3(rValue, szGuid))
			return ERROR_BAD_CONFIGURATION;
		rValue.Set(szGuid);
	}
	return lError;
}

// code, user and context of the functions about one installation
static UINT ProductArgs(const ICHAR* szProduct, const ICHAR* szSid, DWORD dwContext, ICHAR* szSquid)
{
	if (!PackCode3(szProduct, szSquid))
		return ERROR_INVALID_PARAMETER;
	if (szSid && (dwContext == MSIINSTALLCONTEXT_MACHINE || !*szSid || !lstrcmpiW(szSid, szLocalSystemSID) || !lstrcmpiW(szSid, szEveryone3)))
		return ERROR_INVALID_PARAMETER;
	return dwContext == MSIINSTALLCONTEXT_MACHINE || dwContext == MSIINSTALLCONTEXT_USERMANAGED || dwContext == MSIINSTALLCONTEXT_USERUNMANAGED
		? ERROR_SUCCESS : ERROR_INVALID_PARAMETER;
}

static UINT GetProductInfoEx(const ICHAR* szProduct, const ICHAR* szSid, DWORD dwContext, const ICHAR* szProperty, bool fValue, bool fSize, CText& rValue)
{
	ICHAR szSquid[cchGUIDPacked + 1];
	CWho3 who;
	INSTALLSTATE is;
	UINT ui = ProductArgs(szProduct, szSid, dwContext, szSquid);
	if (ui != ERROR_SUCCESS || !szProperty || !*szProperty || (fValue && !fSize))
		return ERROR_INVALID_PARAMETER;
	if ((ui = Who3(szSid, dwContext, who)) != ERROR_SUCCESS)
		return ui;
	if (!ProductState3(who, szSquid, is))
		return ERROR_UNKNOWN_PRODUCT;
	if (!lstrcmpW(szProperty, L"State"))
	{
		rValue.Set(is == INSTALLSTATE_DEFAULT ? L"5" : L"1");
		return ERROR_SUCCESS;
	}
	return ProductInfo3(who, szSquid, szProperty, rValue);
}

static INSTALLSTATE ComponentState(const CWho3& rWho, const ICHAR* szProduct, const ICHAR* szComponent)
{
	CKey3 key;
	CText str;
	if (OpenUserData3(rWho, L"Components", szComponent, 0, key) != ERROR_SUCCESS || key.Value(szProduct, str) != ERROR_SUCCESS)
		return INSTALLSTATE_UNKNOWN;
	if (!str.Length())
		return INSTALLSTATE_NOTUSED;
	// ##path is run from the source, ##:key a registry value, from the source if ## is 50 and more
	if (str.Length() > 2 && str[0] >= '0' && str[0] <= '9' && str[1] >= '0' && str[1] <= '9' &&
		 ((str[2] != ':' && str[2] != '*') || str[0] >= '5'))
		return INSTALLSTATE_SOURCE;
	return INSTALLSTATE_LOCAL;
}

static UINT QueryComponentState(const ICHAR* szProduct, const ICHAR* szSid, DWORD dwContext, const ICHAR* szComponent, INSTALLSTATE* pState)
{
	ICHAR szSquid[cchGUIDPacked + 1], szComponentSquid[cchGUIDPacked + 1];
	CWho3 who;
	INSTALLSTATE is;
	UINT ui = ProductArgs(szProduct, szSid, dwContext, szSquid);
	if (ui != ERROR_SUCCESS || !PackCode3(szComponent, szComponentSquid))
		return ERROR_INVALID_PARAMETER;
	if ((ui = Who3(szSid, dwContext, who)) != ERROR_SUCCESS)
		return ui;
	if (!ProductState3(who, szSquid, is))
		return ERROR_UNKNOWN_PRODUCT;
	is = is == INSTALLSTATE_ADVERTISED ? INSTALLSTATE_UNKNOWN : ComponentState(who, szSquid, szComponentSquid);
	if (pState)
		*pState = is;
	return is == INSTALLSTATE_UNKNOWN ? ERROR_UNKNOWN_COMPONENT : ERROR_SUCCESS;
}

// as QueryFeatureStatePacked of msinst.cpp without a look at the files
static INSTALLSTATE FeatureState(const CWho3& rWho, const ICHAR* szProduct, const ICHAR* szFeature, int cDepth)
{
	const ICHAR chAbsent = 6, chParent = 2;
	CKey3 key;
	CText str;
	if (cDepth > 64)
		return INSTALLSTATE_BADCONFIG;
	if (OpenAdvertised3(rWho, L"Features", szProduct, 0, key) != ERROR_SUCCESS || key.Value(szFeature, str) != ERROR_SUCCESS)
		return INSTALLSTATE_UNKNOWN;
	if (str.Length() && str[0] == chAbsent)
		return INSTALLSTATE_ABSENT;
	if (OpenUserData3(rWho, L"Products", szProduct, L"Features", key) != ERROR_SUCCESS || key.Value(szFeature, str) != ERROR_SUCCESS)
		return INSTALLSTATE_ADVERTISED;
	INSTALLSTATE is = INSTALLSTATE_LOCAL;
	for (const ICHAR* pch = str; *pch; )
	{
		if (*pch == chParent)
		{
			INSTALLSTATE isParent = FeatureState(rWho, szProduct, pch + 1, cDepth + 1);
			return isParent == INSTALLSTATE_LOCAL ? is : isParent;
		}
		ICHAR szComponent[cchGUIDPacked + 1];
		if (lstrlenW(pch) < cchComponentIdCompressed)
			return INSTALLSTATE_BADCONFIG;
		if (!UnpackGUID(pch, szComponent, ipgPartial))
			return INSTALLSTATE_BROKEN;
		switch (ComponentState(rWho, szProduct, szComponent))
		{
		case INSTALLSTATE_SOURCE:  is = INSTALLSTATE_SOURCE; break;
		case INSTALLSTATE_UNKNOWN: return INSTALLSTATE_ADVERTISED;
		}
		pch += cchComponentIdCompressed;
	}
	return is;
}

static UINT QueryFeatureStateEx(const ICHAR* szProduct, const ICHAR* szSid, DWORD dwContext, const ICHAR* szFeature, INSTALLSTATE* pState)
{
	ICHAR szSquid[cchGUIDPacked + 1];
	CWho3 who;
	INSTALLSTATE is;
	UINT ui = ProductArgs(szProduct, szSid, dwContext, szSquid);
	if (ui != ERROR_SUCCESS || !szFeature || !*szFeature)
		return ERROR_INVALID_PARAMETER;
	if ((ui = Who3(szSid, dwContext, who)) != ERROR_SUCCESS)
		return ui;
	if (!ProductState3(who, szSquid, is))
		return ERROR_UNKNOWN_PRODUCT;
	is = FeatureState(who, szSquid, szFeature, 0);
	if (pState)
		*pState = is;
	return is == INSTALLSTATE_UNKNOWN ? ERROR_UNKNOWN_FEATURE : ERROR_SUCCESS;
}

static UINT GetPatchInfoEx(const ICHAR* szPatch, const ICHAR* szProduct, const ICHAR* szSid, DWORD dwContext, const ICHAR* szProperty, bool fValue, bool fSize, CText& rValue)
{
	ICHAR szSquid[cchGUIDPacked + 1], szPatchSquid[cchGUIDPacked + 1];
	CWho3 who;
	INSTALLSTATE is;
	UINT ui = ProductArgs(szProduct, szSid, dwContext, szSquid);
	if (ui != ERROR_SUCCESS || !PackCode3(szPatch, szPatchSquid) || !szProperty || !*szProperty || (fValue && !fSize))
		return ERROR_INVALID_PARAMETER;
	if ((ui = Who3(szSid, dwContext, who)) != ERROR_SUCCESS)
		return ui;
	if (!ProductState3(who, szSquid, is))
		return ERROR_UNKNOWN_PRODUCT;
	return PatchInfo3(who, szPatchSquid, szSquid, szProperty, rValue);
}

//____________________________________________________________________________
//
// the exported functions, for both kinds of strings
//____________________________________________________________________________

static UINT EnumDone(enumEnum e, DWORD dwHash, DWORD iIndex, UINT ui)
{
	if (ui == ERROR_SUCCESS || ui == ERROR_NO_MORE_ITEMS)
		g_enumOrder.Done(e, dwHash, iIndex, ui == ERROR_SUCCESS);
	return ui;
}

template <class STR> static UINT EnumProductsT(const ICHAR* szProduct, const ICHAR* szSid, DWORD dwContext, DWORD iIndex, STR szCode, DWORD* pdwContext, STR szSidBuf, DWORD* pcchSid)
{
	CForbidTokenChangesDuringCall impForbid;
	ICHAR rgchCode[cchGUID + 1];
	DWORD dwFound, dwHash = HashArgs(szProduct, szSid, dwContext, 0);
	CText strSid;
	if (szSidBuf && !pcchSid)
		return ERROR_INVALID_PARAMETER;
	if (!g_enumOrder.Allowed(enumProducts, dwHash, iIndex))
		return ERROR_INVALID_PARAMETER;
	UINT ui = EnumProductsEx(szProduct, szSid, dwContext, iIndex, rgchCode, &dwFound, strSid);
	if (ui == ERROR_SUCCESS)
	{
		CopyCode(rgchCode, szCode);
		if (pdwContext)
			*pdwContext = dwFound;
		ui = Copy3(strSid, szSidBuf, pcchSid);
	}
	return EnumDone(enumProducts, dwHash, iIndex, ui);
}

extern "C" UINT __stdcall MsiEnumProductsExW(LPCWSTR szProduct, LPCWSTR szSid, DWORD dwContext, DWORD iIndex, LPWSTR szCode, DWORD* pdwContext, LPWSTR szSidBuf, DWORD* pcchSid)
{
	return EnumProductsT(szProduct, szSid, dwContext, iIndex, szCode, pdwContext, szSidBuf, pcchSid);
}
extern "C" UINT __stdcall MsiEnumProductsExA(LPCSTR szProduct, LPCSTR szSid, DWORD dwContext, DWORD iIndex, LPSTR szCode, DWORD* pdwContext, LPSTR szSidBuf, DWORD* pcchSid)
{
	return EnumProductsT(CWideArg(szProduct), CWideArg(szSid), dwContext, iIndex, szCode, pdwContext, szSidBuf, pcchSid);
}

template <class STR> static UINT EnumPatchesT(const ICHAR* szProduct, const ICHAR* szSid, DWORD dwContext, DWORD dwFilter, DWORD iIndex, STR szPatch, STR szTarget, DWORD* pdwContext, STR szSidBuf, DWORD* pcchSid)
{
	CForbidTokenChangesDuringCall impForbid;
	ICHAR rgchPatch[cchGUID + 1], rgchTarget[cchGUID + 1];
	DWORD dwFound, dwHash = HashArgs(szProduct, szSid, dwContext, dwFilter);
	CText strSid;
	if ((szSidBuf && !pcchSid) || !g_enumOrder.Allowed(enumPatches, dwHash, iIndex))
		return ERROR_INVALID_PARAMETER;
	UINT ui = EnumPatchesEx(szProduct, szSid, dwContext, dwFilter, iIndex, rgchPatch, rgchTarget, &dwFound, strSid);
	if (ui == ERROR_SUCCESS)
	{
		CopyCode(rgchPatch, szPatch);
		CopyCode(rgchTarget, szTarget);
		if (pdwContext)
			*pdwContext = dwFound;
		ui = Copy3(strSid, szSidBuf, pcchSid);
	}
	return EnumDone(enumPatches, dwHash, iIndex, ui);
}

extern "C" UINT __stdcall MsiEnumPatchesExW(LPCWSTR szProduct, LPCWSTR szSid, DWORD dwContext, DWORD dwFilter, DWORD iIndex, LPWSTR szPatch, LPWSTR szTarget, DWORD* pdwContext, LPWSTR szSidBuf, DWORD* pcchSid)
{
	return EnumPatchesT(szProduct, szSid, dwContext, dwFilter, iIndex, szPatch, szTarget, pdwContext, szSidBuf, pcchSid);
}
extern "C" UINT __stdcall MsiEnumPatchesExA(LPCSTR szProduct, LPCSTR szSid, DWORD dwContext, DWORD dwFilter, DWORD iIndex, LPSTR szPatch, LPSTR szTarget, DWORD* pdwContext, LPSTR szSidBuf, DWORD* pcchSid)
{
	return EnumPatchesT(CWideArg(szProduct), CWideArg(szSid), dwContext, dwFilter, iIndex, szPatch, szTarget, pdwContext, szSidBuf, pcchSid);
}

extern "C" UINT __stdcall MsiGetProductInfoExW(LPCWSTR szProduct, LPCWSTR szSid, DWORD dwContext, LPCWSTR szProperty, LPWSTR szValue, DWORD* pcchValue)
{
	CForbidTokenChangesDuringCall impForbid;
	CText str;
	UINT ui = GetProductInfoEx(szProduct, szSid, dwContext, szProperty, szValue != 0, pcchValue != 0, str);
	return ui == ERROR_SUCCESS ? Copy3(str, szValue, pcchValue) : ui;
}
extern "C" UINT __stdcall MsiGetProductInfoExA(LPCSTR szProduct, LPCSTR szSid, DWORD dwContext, LPCSTR szProperty, LPSTR szValue, DWORD* pcchValue)
{
	CForbidTokenChangesDuringCall impForbid;
	CText str;
	UINT ui = GetProductInfoEx(CWideArg(szProduct), CWideArg(szSid), dwContext, CWideArg(szProperty), szValue != 0, pcchValue != 0, str);
	return ui == ERROR_SUCCESS ? Copy3(str, szValue, pcchValue) : ui;
}

extern "C" UINT __stdcall MsiGetPatchInfoExW(LPCWSTR szPatch, LPCWSTR szProduct, LPCWSTR szSid, DWORD dwContext, LPCWSTR szProperty, LPWSTR szValue, DWORD* pcchValue)
{
	CForbidTokenChangesDuringCall impForbid;
	CText str;
	UINT ui = GetPatchInfoEx(szPatch, szProduct, szSid, dwContext, szProperty, szValue != 0, pcchValue != 0, str);
	return ui == ERROR_SUCCESS ? Copy3(str, szValue, pcchValue) : ui;
}
extern "C" UINT __stdcall MsiGetPatchInfoExA(LPCSTR szPatch, LPCSTR szProduct, LPCSTR szSid, DWORD dwContext, LPCSTR szProperty, LPSTR szValue, DWORD* pcchValue)
{
	CForbidTokenChangesDuringCall impForbid;
	CText str;
	UINT ui = GetPatchInfoEx(CWideArg(szPatch), CWideArg(szProduct), CWideArg(szSid), dwContext, CWideArg(szProperty), szValue != 0, pcchValue != 0, str);
	return ui == ERROR_SUCCESS ? Copy3(str, szValue, pcchValue) : ui;
}

extern "C" UINT __stdcall MsiQueryFeatureStateExW(LPCWSTR szProduct, LPCWSTR szSid, DWORD dwContext, LPCWSTR szFeature, INSTALLSTATE* pState)
{
	CForbidTokenChangesDuringCall impForbid;
	return QueryFeatureStateEx(szProduct, szSid, dwContext, szFeature, pState);
}
extern "C" UINT __stdcall MsiQueryFeatureStateExA(LPCSTR szProduct, LPCSTR szSid, DWORD dwContext, LPCSTR szFeature, INSTALLSTATE* pState)
{
	CForbidTokenChangesDuringCall impForbid;
	return QueryFeatureStateEx(CWideArg(szProduct), CWideArg(szSid), dwContext, CWideArg(szFeature), pState);
}

extern "C" UINT __stdcall MsiQueryComponentStateW(LPCWSTR szProduct, LPCWSTR szSid, DWORD dwContext, LPCWSTR szComponent, INSTALLSTATE* pState)
{
	CForbidTokenChangesDuringCall impForbid;
	return QueryComponentState(szProduct, szSid, dwContext, szComponent, pState);
}
extern "C" UINT __stdcall MsiQueryComponentStateA(LPCSTR szProduct, LPCSTR szSid, DWORD dwContext, LPCSTR szComponent, INSTALLSTATE* pState)
{
	CForbidTokenChangesDuringCall impForbid;
	return QueryComponentState(CWideArg(szProduct), CWideArg(szSid), dwContext, CWideArg(szComponent), pState);
}

template <class STR> static UINT EnumSourcesT(const ICHAR* szCode, const ICHAR* szSid, DWORD dwContext, DWORD dwOptions, DWORD iIndex, STR szSource, DWORD* pcch)
{
	CForbidTokenChangesDuringCall impForbid;
	ICHAR ch;
	DWORD dwHash = HashArgs(szCode, szSid, dwContext, dwOptions);
	if (!SourceType(dwOptions, ch) || ch == chMediaSource || (szSource && !pcch))
		return ERROR_INVALID_PARAMETER;
	CSourceList3 list;
	CText str;
	UINT ui = OpenList(szCode, szSid, dwContext, dwOptions, list);
	if (ui != ERROR_SUCCESS)
		return ui;
	if (!g_enumOrder.Allowed(enumSources, dwHash, iIndex))
		return ERROR_INVALID_PARAMETER;
	ui = list.EnumSource(ch, iIndex, str);
	if (ui == ERROR_SUCCESS)
		ui = Copy3(str, szSource, pcch);
	return EnumDone(enumSources, dwHash, iIndex, ui);
}

extern "C" UINT __stdcall MsiSourceListEnumSourcesW(LPCWSTR szCode, LPCWSTR szSid, DWORD dwContext, DWORD dwOptions, DWORD iIndex, LPWSTR szSource, DWORD* pcch)
{
	return EnumSourcesT(szCode, szSid, dwContext, dwOptions, iIndex, szSource, pcch);
}
extern "C" UINT __stdcall MsiSourceListEnumSourcesA(LPCSTR szCode, LPCSTR szSid, DWORD dwContext, DWORD dwOptions, DWORD iIndex, LPSTR szSource, DWORD* pcch)
{
	return EnumSourcesT(CWideArg(szCode), CWideArg(szSid), dwContext, dwOptions, iIndex, szSource, pcch);
}

template <class STR> static UINT EnumDisksT(const ICHAR* szCode, const ICHAR* szSid, DWORD dwContext, DWORD dwOptions, DWORD iIndex, DWORD* pdwDisk, STR szLabel, DWORD* pcchLabel, STR szPrompt, DWORD* pcchPrompt)
{
	CForbidTokenChangesDuringCall impForbid;
	DWORD dwHash = HashArgs(szCode, szSid, dwContext, dwOptions), dwDisk;
	if ((dwOptions & 0xffff) || (szLabel && !pcchLabel) || (szPrompt && !pcchPrompt))
		return ERROR_INVALID_PARAMETER;
	CSourceList3 list;
	CText strLabel, strPrompt;
	UINT ui = OpenList(szCode, szSid, dwContext, dwOptions, list);
	if (ui != ERROR_SUCCESS)
		return ui;
	if (!g_enumOrder.Allowed(enumDisks, dwHash, iIndex))
		return ERROR_INVALID_PARAMETER;
	ui = list.EnumDisk(iIndex, dwDisk, strLabel, strPrompt);
	if (ui == ERROR_SUCCESS)
	{
		if (pdwDisk)
			*pdwDisk = dwDisk;
		ui = Copy3(strLabel, szLabel, pcchLabel);
		UINT uiPrompt = Copy3(strPrompt, szPrompt, pcchPrompt);
		if (ui == ERROR_SUCCESS)
			ui = uiPrompt;
	}
	return EnumDone(enumDisks, dwHash, iIndex, ui);
}

extern "C" UINT __stdcall MsiSourceListEnumMediaDisksW(LPCWSTR szCode, LPCWSTR szSid, DWORD dwContext, DWORD dwOptions, DWORD iIndex, DWORD* pdwDisk, LPWSTR szLabel, DWORD* pcchLabel, LPWSTR szPrompt, DWORD* pcchPrompt)
{
	return EnumDisksT(szCode, szSid, dwContext, dwOptions, iIndex, pdwDisk, szLabel, pcchLabel, szPrompt, pcchPrompt);
}
extern "C" UINT __stdcall MsiSourceListEnumMediaDisksA(LPCSTR szCode, LPCSTR szSid, DWORD dwContext, DWORD dwOptions, DWORD iIndex, DWORD* pdwDisk, LPSTR szLabel, DWORD* pcchLabel, LPSTR szPrompt, DWORD* pcchPrompt)
{
	return EnumDisksT(CWideArg(szCode), CWideArg(szSid), dwContext, dwOptions, iIndex, pdwDisk, szLabel, pcchLabel, szPrompt, pcchPrompt);
}

extern "C" UINT __stdcall MsiSourceListGetInfoW(LPCWSTR szCode, LPCWSTR szSid, DWORD dwContext, DWORD dwOptions, LPCWSTR szProperty, LPWSTR szValue, DWORD* pcchValue)
{
	CText str;
	UINT ui = GetInfoList(szCode, szSid, dwContext, dwOptions, szProperty, szValue != 0, pcchValue != 0, str);
	return ui == ERROR_SUCCESS ? Copy3(str, szValue, pcchValue) : ui;
}
extern "C" UINT __stdcall MsiSourceListGetInfoA(LPCSTR szCode, LPCSTR szSid, DWORD dwContext, DWORD dwOptions, LPCSTR szProperty, LPSTR szValue, DWORD* pcchValue)
{
	CText str;
	UINT ui = GetInfoList(CWideArg(szCode), CWideArg(szSid), dwContext, dwOptions, CWideArg(szProperty), szValue != 0, pcchValue != 0, str);
	return ui == ERROR_SUCCESS ? Copy3(str, szValue, pcchValue) : ui;
}

extern "C" UINT __stdcall MsiSourceListSetInfoW(LPCWSTR szCode, LPCWSTR szSid, DWORD dwContext, DWORD dwOptions, LPCWSTR szProperty, LPCWSTR szValue)
{
	return SetInfoList(szCode, szSid, dwContext, dwOptions, szProperty, szValue);
}
extern "C" UINT __stdcall MsiSourceListSetInfoA(LPCSTR szCode, LPCSTR szSid, DWORD dwContext, DWORD dwOptions, LPCSTR szProperty, LPCSTR szValue)
{
	return SetInfoList(CWideArg(szCode), CWideArg(szSid), dwContext, dwOptions, CWideArg(szProperty), CWideArg(szValue));
}

extern "C" UINT __stdcall MsiSourceListAddSourceExW(LPCWSTR szCode, LPCWSTR szSid, DWORD dwContext, DWORD dwOptions, LPCWSTR szSource, DWORD iIndex)
{
	return AddSourceEx(szCode, szSid, dwContext, dwOptions, szSource, iIndex);
}
extern "C" UINT __stdcall MsiSourceListAddSourceExA(LPCSTR szCode, LPCSTR szSid, DWORD dwContext, DWORD dwOptions, LPCSTR szSource, DWORD iIndex)
{
	return AddSourceEx(CWideArg(szCode), CWideArg(szSid), dwContext, dwOptions, CWideArg(szSource), iIndex);
}

extern "C" UINT __stdcall MsiSourceListClearSourceW(LPCWSTR szCode, LPCWSTR szSid, DWORD dwContext, DWORD dwOptions, LPCWSTR szSource)
{
	return ClearSource(szCode, szSid, dwContext, dwOptions, szSource);
}
extern "C" UINT __stdcall MsiSourceListClearSourceA(LPCSTR szCode, LPCSTR szSid, DWORD dwContext, DWORD dwOptions, LPCSTR szSource)
{
	return ClearSource(CWideArg(szCode), CWideArg(szSid), dwContext, dwOptions, CWideArg(szSource));
}

extern "C" UINT __stdcall MsiSourceListClearAllExW(LPCWSTR szCode, LPCWSTR szSid, DWORD dwContext, DWORD dwOptions)
{
	return ClearAllEx(szCode, szSid, dwContext, dwOptions);
}
extern "C" UINT __stdcall MsiSourceListClearAllExA(LPCSTR szCode, LPCSTR szSid, DWORD dwContext, DWORD dwOptions)
{
	return ClearAllEx(CWideArg(szCode), CWideArg(szSid), dwContext, dwOptions);
}

extern "C" UINT __stdcall MsiSourceListForceResolutionExW(LPCWSTR szCode, LPCWSTR szSid, DWORD dwContext, DWORD dwOptions)
{
	return ForceResolutionEx(szCode, szSid, dwContext, dwOptions);
}
extern "C" UINT __stdcall MsiSourceListForceResolutionExA(LPCSTR szCode, LPCSTR szSid, DWORD dwContext, DWORD dwOptions)
{
	return ForceResolutionEx(CWideArg(szCode), CWideArg(szSid), dwContext, dwOptions);
}

extern "C" UINT __stdcall MsiSourceListAddMediaDiskW(LPCWSTR szCode, LPCWSTR szSid, DWORD dwContext, DWORD dwOptions, DWORD dwDisk, LPCWSTR szLabel, LPCWSTR szPrompt)
{
	return AddMediaDisk(szCode, szSid, dwContext, dwOptions, dwDisk, szLabel, szPrompt);
}
extern "C" UINT __stdcall MsiSourceListAddMediaDiskA(LPCSTR szCode, LPCSTR szSid, DWORD dwContext, DWORD dwOptions, DWORD dwDisk, LPCSTR szLabel, LPCSTR szPrompt)
{
	return AddMediaDisk(CWideArg(szCode), CWideArg(szSid), dwContext, dwOptions, dwDisk, CWideArg(szLabel), CWideArg(szPrompt));
}

extern "C" UINT __stdcall MsiSourceListClearMediaDiskW(LPCWSTR szCode, LPCWSTR szSid, DWORD dwContext, DWORD dwOptions, DWORD dwDisk)
{
	return ClearMediaDisk(szCode, szSid, dwContext, dwOptions, dwDisk);
}
extern "C" UINT __stdcall MsiSourceListClearMediaDiskA(LPCSTR szCode, LPCSTR szSid, DWORD dwContext, DWORD dwOptions, DWORD dwDisk)
{
	return ClearMediaDisk(CWideArg(szCode), CWideArg(szSid), dwContext, dwOptions, dwDisk);
}

//____________________________________________________________________________
//
// messages
//____________________________________________________________________________

// As MsiMessageBox, for a dialog template of msi.dll too if idDialog is not 0: that one keeps its layout.
extern "C" int __stdcall MsiMessageBoxExW(HWND hWnd, LPCWSTR szText, LPCWSTR szCaption, UINT uiType, UINT uiCodepage, WORD wLangId, DWORD idDialog)
{
	int id1 = IDOK, id2 = -1, id3 = -1, iBtnEsc = 1, iBtnDef = 0, idIcon = 0;
	switch (uiType & MB_TYPEMASK)
	{
	case MB_ABORTRETRYIGNORE: iBtnEsc = 0; id1 = IDABORT; id2 = IDRETRY;  id3 = IDIGNORE; break;
	case MB_OKCANCEL:         iBtnEsc = 2;                id2 = IDCANCEL;                 break;
	case MB_RETRYCANCEL:      iBtnEsc = 2; id1 = IDRETRY; id2 = IDCANCEL;                 break;
	case MB_YESNO:            iBtnEsc = 0; id1 = IDYES;   id2 = IDNO;                     break;
	case MB_YESNOCANCEL:      iBtnEsc = 3; id1 = IDYES;   id2 = IDNO;     id3 = IDCANCEL; break;
	}
	switch (uiType & MB_DEFMASK)
	{
	case MB_DEFBUTTON1: iBtnDef = 1; break;
	case MB_DEFBUTTON2: iBtnDef = 2; break;
	case MB_DEFBUTTON3: iBtnDef = 3; break;
	}
	switch (uiType & MB_ICONMASK)
	{
	case MB_ICONSTOP:        idIcon = IDI_SYS_STOP;        break;
	case MB_ICONQUESTION:    idIcon = IDI_SYS_QUESTION;    break;
	case MB_ICONEXCLAMATION: idIcon = IDI_SYS_EXCLAMATION; break;
	case MB_ICONINFORMATION: idIcon = IDI_SYS_INFORMATION; break;
	case 0x50:               idIcon = IDI_SYS_WINDOWS;     break;
	}
	CMsiMessageBox msgbox(szText, szCaption, iBtnDef, iBtnEsc, id1, id2, id3, uiCodepage, wLangId);
	if (idDialog)
		msgbox.KeepLayout();
	else if (MinimumPlatformWindows2000() && (uiCodepage == 1255 || uiCodepage == 1256))
		idDialog = (uiType & MB_ICONMASK) ? IDD_MSGBOXMIRRORED : IDD_MSGBOXNOICONMIRRORED;
	else
		idDialog = (uiType & MB_ICONMASK) ? IDD_MSGBOX : IDD_MSGBOXNOICON;
	return msgbox.Execute(hWnd, idDialog, idIcon);
}
extern "C" int __stdcall MsiMessageBoxExA(HWND hWnd, LPCSTR szText, LPCSTR szCaption, UINT uiType, UINT uiCodepage, WORD wLangId, DWORD idDialog)
{
	return MsiMessageBoxExW(hWnd, CWideArg(szText), CWideArg(szCaption), uiType, uiCodepage, wLangId, idDialog);
}

extern "C" UINT __stdcall MsiSetExternalUIRecord(INSTALLUI_HANDLER_RECORD3 pfnHandler, DWORD dwMessageFilter, void* pvContext, INSTALLUI_HANDLER_RECORD3* ppfnPrevious)
{
	if (g_scServerContext == scCustomActionServer)
	{
		DEBUGMSG("MsiSetExternalUIRecord ERROR: cannot be called from custom actions.");
		return ERROR_CALL_NOT_IMPLEMENTED;
	}
	INSTALLUI_HANDLERW pfnOld = g_message.SetExternalHandler(0, 0, dwMessageFilter, pvContext, pfnHandler, true);
	if (ppfnPrevious)
		*ppfnPrevious = (INSTALLUI_HANDLER_RECORD3)pfnOld;
	return ERROR_SUCCESS;
}
