// msi3p.cpp - functions of Windows Installer 3 about patches: what a patch applies to, the order of several, removal
//
// Written from the behaviour of msi.dll 3.1.4001.5512 (Service Pack 3). A patch (.msp) names in its summary the products
// it applies to and its transforms, which come in pairs: "name" changes the product, "#name" adds the patch's files.
// Patches made for 3.0 also say in the table MsiPatchSequence to which families they belong and where in each they stand.

#include "precomp.h"
#include "_msiutil.h"
#include "_msinst.h"
#include "_engine.h"
#include "tables.h"
#include <msxml.h>
#include "msi3.h"

extern int GetPackageFullPath(LPCWSTR szProductCode, CAPITempBufferRef<WCHAR>& rgchPackagePath, plEnum& plPackageLocation, Bool fShowSourceUI);

const ICHAR szPatchSchema3[]    = L"http://www.microsoft.com/msi/patch_applicability.xsd";
const ICHAR szSchemaVersion3[]  = L"1.0.0.0";
const int   iNewestPatchType3   = 5;     // Word Count of a patch: the installer it needs; 5 is 3.1

//____________________________________________________________________________
//
// what is known about a patch, from its file or from its XML
//____________________________________________________________________________

struct CCode3
{
	CCode3* pNext;
	CText   str;
};

// one pair of transforms
struct CTransform3
{
	CTransform3* pNext;
	DWORD dwValidate;          // itv*: what must agree
	int   iMinVersion;         // the installer its packages need
	CText strProduct, strNewProduct;
	CText strVersion, strNewVersion;
	CText strUpgrade, strNewUpgrade;
	CText strLanguage, strNewLanguages;
};

// a row of MsiPatchSequence
struct CFamily3
{
	CFamily3* pNext;
	CText strFamily, strProduct, strSequence;
	DWORD dwAttributes;        // 1: supersedes the patches before it
	bool  fAttributes;
	DWORD dwHigh, dwLow;       // the sequence as numbers
};

class CPatch3
{
public:
	CPatch3() : m_iType(0), m_fTargetsRTM(false), m_fSequence(false), m_fBadTransform(false) {}
	UINT Load(IMsiServices& riServices, const ICHAR* szPath, bool fForXml);
	UINT Parse(const ICHAR* szXml, bool fBlob);
	UINT Write(CText& rXml) const;

	CText               m_strCode;
	int                 m_iType;          // the installer it needs
	bool                m_fTargetsRTM;
	bool                m_fSequence;      // made for 3.0: has a table MsiPatchSequence
	bool                m_fBadTransform;  // from XML: a target that says nothing usable, found out when it is looked at
	CList3<CTransform3> m_transforms;
	CList3<CCode3>      m_targets;
	CList3<CCode3>      m_obsoletes;
	CList3<CFamily3>    m_families;
private:
	UINT LoadTransform(IMsiServices& riServices, IMsiStorage& riPatch, const ICHAR* szName);
	UINT LoadTables(IMsiServices& riServices, IMsiStorage& riPatch);
};

static bool IsCode(const ICHAR* sz)
{
	ICHAR szSquid[cchGUIDPacked + 1];
	return PackCode3(sz, szSquid);
}

static bool SameText(const ICHAR* sz1, const ICHAR* sz2) { return lstrcmpiW(sz1, sz2) == 0; }

// up to four numbers of 16 bits between dots
static bool Version(const ICHAR* sz, DWORD& rdwHigh, DWORD& rdwLow)
{
	DWORD rgdw[4] = { 0, 0, 0, 0 };
	int i = 0;
	bool fDigit = false;
	rdwHigh = rdwLow = 0;
	for (; *sz; sz++)
	{
		if (*sz == '.')
		{
			if (!fDigit || ++i > 3)
				return false;
			fDigit = false;
			continue;
		}
		if (*sz < '0' || *sz > '9')
			return false;
		rgdw[i] = rgdw[i] * 10 + (*sz - '0');
		if (rgdw[i] > 0xffff)
			return false;
		fDigit = true;
	}
	if (!fDigit)
		return false;
	rdwHigh = rgdw[0] << 16 | rgdw[1];
	rdwLow = rgdw[2] << 16 | rgdw[3];
	return true;
}

static int Compare(DWORD dwHigh1, DWORD dwLow1, DWORD dwHigh2, DWORD dwLow2)
{
	if (dwHigh1 != dwHigh2)
		return dwHigh1 < dwHigh2 ? -1 : 1;
	return dwLow1 == dwLow2 ? 0 : dwLow1 < dwLow2 ? -1 : 1;
}

// versions of products; the fourth number does not count
static int CompareVersions(const ICHAR* sz1, const ICHAR* sz2)
{
	DWORD dwHigh1, dwLow1, dwHigh2, dwLow2;
	Version(sz1, dwHigh1, dwLow1);
	Version(sz2, dwHigh2, dwLow2);
	return Compare(dwHigh1, dwLow1 & 0xffff0000, dwHigh2, dwLow2 & 0xffff0000);
}

// The services of the installer. Its operator new has memory only while they are loaded: one of these comes before
// everything in a function that uses new, a list too, so that it goes last.
class CServices3
{
public:
	CServices3() : m_pi(ENG::LoadServices()) {}
	~CServices3() { if (m_pi) ENG::FreeServices(); }
	operator IMsiServices*() const { return m_pi; }
	IMsiServices& operator*() const { return *m_pi; }
private:
	IMsiServices* m_pi;
};

// the text up to a character, which is skipped too
static bool Cut(const ICHAR*& rpch, ICHAR ch, CText& r)
{
	const ICHAR* pch = rpch;
	while (*rpch && *rpch != ch)
		rpch++;
	bool f = r.Set(pch, (unsigned int)(rpch - pch));
	if (*rpch)
		rpch++;
	return f;
}

static void Codes(const ICHAR* sz, ICHAR ch, CList3<CCode3>& rList)
{
	while (*sz)
	{
		CText str;
		Cut(sz, ch, str);
		if (!str.Length())
			continue;
		CCode3* p = rList.Add();
		if (p)
			p->str.Set(str);
	}
}

// the upgrade code a transform sets, if it does: seen in the view of its changes
static UINT NewUpgradeCode(IMsiServices& riServices, IMsiStorage& riTransform, CText& rCode)
{
	PMsiDatabase pDatabase(0);
	PMsiRecord pError(riServices.CreateDatabase(0, idoCreate, *&pDatabase));
	const int iIgnore = iteAddExistingRow | iteDelNonExistingRow | iteAddExistingTable | iteDelNonExistingTable | iteUpdNonExistingRow | iteChangeCodePage;
	if (pError || (pError = pDatabase->SetTransform(riTransform, iIgnore | iteViewTransform)) != 0)
		return ERROR_FUNCTION_FAILED;
	PMsiView pView(0);
	if ((pError = pDatabase->OpenView(L"SELECT `Data` FROM `_TransformView` WHERE `Table`='Property' AND `Column`='Value' AND `Row`='UpgradeCode'", ivcFetch, *&pView)) != 0 ||
		(pError = pView->Execute(0)) != 0)
		return ERROR_FUNCTION_FAILED;
	PMsiRecord pRow(pView->Fetch());
	if (pRow)
		rCode.Set(MsiString(pRow->GetMsiString(1)));
	return ERROR_SUCCESS;
}

UINT CPatch3::LoadTransform(IMsiServices& riServices, IMsiStorage& riPatch, const ICHAR* szName)
{
	PMsiStorage pStorage(0);
	PMsiSummaryInfo pSummary(0);
	PMsiRecord pError(riPatch.OpenStorage(szName, ismReadOnly, *&pStorage));
	if (pError)
	{
		DEBUGMSG1(TEXT("PATCH SEQUENCER ERROR: could not open %s transform!"), szName);
		return ERROR_PATCH_PACKAGE_INVALID;
	}
	if ((pError = pStorage->CreateSummaryInfo(0, *&pSummary)) != 0)
		return ERROR_PATCH_PACKAGE_INVALID;
	CTransform3* p = m_transforms.Add();
	if (!p)
		return ERROR_OUTOFMEMORY;

	int iValidate = 0;
	pSummary->GetIntegerProperty(PID_CHARCOUNT, iValidate);
	p->dwValidate = (DWORD)iValidate >> 16;
	p->iMinVersion = 0;
	pSummary->GetIntegerProperty(PID_PAGECOUNT, p->iMinVersion);
	// {old product}old version;{new product}new version;upgrade code
	MsiString strRevision(pSummary->GetStringProperty(PID_REVNUMBER));
	const ICHAR* pch = strRevision;
	CText strOld, strNew;
	Cut(pch, ';', strOld);
	Cut(pch, ';', strNew);
	Cut(pch, ';', p->strUpgrade);
	if (strOld.Length() <= cchGUID || strNew.Length() <= cchGUID)
		return ERROR_PATCH_PACKAGE_INVALID;
	p->strProduct.Set(strOld, cchGUID);
	p->strVersion.Set((const ICHAR*)strOld + cchGUID);
	p->strNewProduct.Set(strNew, cchGUID);
	p->strNewVersion.Set((const ICHAR*)strNew + cchGUID);
	DWORD dw;
	if (!IsCode(p->strProduct) || !IsCode(p->strNewProduct) || !Version(p->strVersion, dw, dw) || !Version(p->strNewVersion, dw, dw))
		return ERROR_PATCH_PACKAGE_INVALID;
	// platform;languages, of the old package and of the new one
	MsiString strOldTemplate(pSummary->GetStringProperty(PID_TEMPLATE)), strNewTemplate(pSummary->GetStringProperty(PID_LASTAUTHOR));
	CText strPlatform;
	Cut(pch = strOldTemplate, ';', strPlatform);
	p->strLanguage.Set(pch);
	Cut(pch = strNewTemplate, ';', strPlatform);
	p->strNewLanguages.Set(pch);
	return NewUpgradeCode(riServices, *pStorage, p->strNewUpgrade);
}

static bool HasTable(IMsiDatabase& riDatabase, const ICHAR* szTable) { return riDatabase.GetTableState(szTable, itsTableExists) != fFalse; }

// the tables of a patch: a patch opens as a database by its name only
static IMsiRecord* OpenPatchTables(IMsiServices& riServices, IMsiStorage& riPatch, IMsiDatabase*& rpiDatabase)
{
	MsiString strPath;
	IMsiRecord* piError = riPatch.GetName(*&strPath);
	return piError ? piError : riServices.CreateDatabase(strPath, idoEnum(idoReadOnly | idoPatchFile), rpiDatabase);
}

UINT CPatch3::LoadTables(IMsiServices& riServices, IMsiStorage& riPatch)
{
	PMsiDatabase pDatabase(0);
	PMsiRecord pError(OpenPatchTables(riServices, riPatch, *&pDatabase));
	if (pError)
	{
		DEBUGMSG1(TEXT("The tables of the patch do not open: %s"), (const ICHAR*)MsiString(pError->FormatText(fFalse)));
		return ERROR_PATCH_PACKAGE_OPEN_FAILED;
	}
	PMsiView pView(0);
	PMsiRecord pRow(0);
	if (HasTable(*pDatabase, L"MsiPatchMetadata"))
	{
		if ((pError = pDatabase->OpenView(L"SELECT `Value` FROM `MsiPatchMetadata` WHERE `Company` IS NULL AND `Property`='MinorUpdateTargetRTM'", ivcFetch, *&pView)) != 0 ||
			(pError = pView->Execute(0)) != 0)
			return ERROR_PATCH_PACKAGE_INVALID;
		if ((pRow = pView->Fetch()) != 0)
			m_fTargetsRTM = (int)MsiString(pRow->GetMsiString(1)) == 1;
	}
	if (!HasTable(*pDatabase, L"MsiPatchSequence"))
		return ERROR_SUCCESS;
	m_fSequence = true;
	if ((pError = pDatabase->OpenView(L"SELECT `PatchFamily`,`ProductCode`,`Sequence`,`Attributes` FROM `MsiPatchSequence`", ivcFetch, *&pView)) != 0 ||
		(pError = pView->Execute(0)) != 0)
		return ERROR_PATCH_PACKAGE_INVALID;
	while ((pRow = pView->Fetch()) != 0)
	{
		CFamily3* p = m_families.Add();
		if (!p)
			return ERROR_OUTOFMEMORY;
		p->strFamily.Set(MsiString(pRow->GetMsiString(1)));
		p->strProduct.Set(MsiString(pRow->GetMsiString(2)));
		p->strSequence.Set(MsiString(pRow->GetMsiString(3)));
		int iAttributes = pRow->GetInteger(4);
		p->fAttributes = iAttributes != iMsiNullInteger;
		p->dwAttributes = p->fAttributes ? iAttributes : 0;
		if (!p->strFamily.Length() || !Version(p->strSequence, p->dwHigh, p->dwLow))
			return ERROR_PATCH_PACKAGE_INVALID;
	}
	return ERROR_SUCCESS;
}

UINT CPatch3::Load(IMsiServices& riServices, const ICHAR* szPath, bool fForXml)
{
	PMsiStorage pStorage(0);
	PMsiSummaryInfo pSummary(0);
	UINT ui = OpenAndValidateMsiStorage(szPath, stPatch, riServices, *&pStorage, false, 0, 0);
	if (ui != ERROR_SUCCESS)
	{
		DEBUGMSG1(TEXT("Failed to Open and Validate the patch package %s."), szPath);
		return fForXml ? ui : ERROR_PATCH_PACKAGE_OPEN_FAILED;
	}
	PMsiRecord pError(pStorage->CreateSummaryInfo(0, *&pSummary));
	if (pError)
		return fForXml ? ERROR_PATCH_PACKAGE_INVALID : ERROR_PATCH_PACKAGE_OPEN_FAILED;

	pSummary->GetIntegerProperty(PID_WORDCOUNT, m_iType);
	// the patch's own code, then those of the patches it replaces
	MsiString strRevision(pSummary->GetStringProperty(PID_REVNUMBER));
	const ICHAR* pch = strRevision;
	for (int c = lstrlenW(pch) / cchGUID; c > 0; c--, pch += cchGUID)
	{
		CText* pstr = &m_strCode;
		if (pch != (const ICHAR*)strRevision)
		{
			CCode3* p = m_obsoletes.Add();
			if (!p)
				return ERROR_OUTOFMEMORY;
			pstr = &p->str;
		}
		pstr->Set(pch, cchGUID);
	}
	if (!IsCode(m_strCode))
		return ERROR_PATCH_PACKAGE_INVALID;
	Codes(MsiString(pSummary->GetStringProperty(PID_TEMPLATE)), ';', m_targets);

	CList3<CCode3> names;
	Codes(MsiString(pSummary->GetStringProperty(PID_LASTAUTHOR)), ';', names);
	if (!names.Count())
		return fForXml ? ERROR_PATCH_PACKAGE_INVALID : ERROR_INSTALL_FAILURE_3;
	if (names.Count() & 1)
	{
		DEBUGMSG(TEXT("Patch did not contain pairs of transforms."));
		return ERROR_PATCH_PACKAGE_INVALID;
	}
	int i = 0;
	for (CCode3* p = names.First(); p; p = p->pNext, i++)
	{
		if (i & 1)
			continue;
		const ICHAR* szName = p->str;
		if (*szName == ':')
			szName++;
		if ((ui = LoadTransform(riServices, *pStorage, szName)) != ERROR_SUCCESS)
			return ui;
	}
	return LoadTables(riServices, *pStorage);
}

//____________________________________________________________________________
//
// a patch's data as XML
//____________________________________________________________________________

// what a transform compares versions by, and how much of them
struct CName3 { DWORD dw; const ICHAR* sz; };
static const CName3 rgComparison3[] =
{
	{ itvLess, L"LessThan" }, { itvLessOrEqual, L"LessThanOrEqual" }, { itvEqual, L"Equal" },
	{ itvGreaterOrEqual, L"GreaterThanOrEqual" }, { itvGreater, L"GreaterThan" }, { 0, L"None" }, { 0, 0 },
};
static const CName3 rgFilter3[] =
{
	{ itvMajVer, L"Major" }, { itvMinVer, L"MajorMinor" }, { itvUpdVer, L"MajorMinorUpdate" }, { 0, L"None" }, { 0, 0 },
};

static const ICHAR* NameOf(const CName3* p, DWORD dw)
{
	while (p->dw && !(p->dw & dw))
		p++;
	return p->sz;
}

static bool ValueOf(const CName3* p, const ICHAR* sz, DWORD& rdw)
{
	for (; p->sz; p++)
		if (SameText(p->sz, sz))
		{
			rdw |= p->dw;
			return true;
		}
	return false;
}

static void Escape(CText& r, const ICHAR* sz)
{
	for (; *sz; sz++)
		switch (*sz)
		{
		case '&': r.Add(L"&amp;"); break;
		case '<': r.Add(L"&lt;"); break;
		case '>': r.Add(L"&gt;"); break;
		case '"': r.Add(L"&quot;"); break;
		default:  r.Add(sz, 1);
		}
}

static void Attribute(CText& r, const ICHAR* szName, const ICHAR* szValue)
{
	r.Add(L" ");
	r.Add(szName);
	r.Add(L"=\"");
	Escape(r, szValue);
	r.Add(L"\"");
}

static void Element(CText& r, const ICHAR* szName, const ICHAR* szValue, const ICHAR* szAttributes = L"")
{
	r.Add(L"<");
	r.Add(szName);
	r.Add(szAttributes);
	if (!*szValue)
	{
		r.Add(L"/>");
		return;
	}
	r.Add(L">");
	Escape(r, szValue);
	r.Add(L"</");
	r.Add(szName);
	r.Add(L">");
}

static void Validated(CText& r, const ICHAR* szName, const ICHAR* szValue, bool fValidate)
{
	CText strAttributes;
	Attribute(strAttributes, L"Validate", fValidate ? L"true" : L"false");
	Element(r, szName, szValue, strAttributes);
}

UINT CPatch3::Write(CText& r) const
{
	ICHAR szNumber[16];
	if (m_iType > iNewestPatchType3)
	{
		DEBUGMSG1(TEXT("This version of Windows Installer is too low to extract XML information from a patch that has MinMsiVersion %d."), (const ICHAR*)(INT_PTR)m_iType);
		return ERROR_INSTALL_FAILURE_3;
	}
	wsprintfW(szNumber, L"%d", m_iType);
	r.Set(L"<MsiPatch");
	Attribute(r, L"xmlns", szPatchSchema3);
	Attribute(r, L"SchemaVersion", szSchemaVersion3);
	Attribute(r, L"PatchGUID", m_strCode);
	Attribute(r, L"MinMsiVersion", szNumber);
	if (m_fTargetsRTM)
		Attribute(r, L"TargetsRTM", L"true");
	r.Add(L">");
	for (CTransform3* p = m_transforms.First(); p; p = p->pNext)
	{
		r.Add(L"<TargetProduct");
		wsprintfW(szNumber, L"%d", p->iMinVersion);     // of the packages, not the one of the patch
		Attribute(r, L"MinMsiVersion", szNumber);
		r.Add(L">");
		Validated(r, L"TargetProductCode", p->strProduct, (p->dwValidate & itvProduct) != 0);
		if (!SameText(p->strProduct, p->strNewProduct))
			Element(r, L"UpdatedProductCode", p->strNewProduct);
		CText strAttributes;
		bool fVersion = (p->dwValidate & (itvMajVer | itvMinVer | itvUpdVer)) != 0;
		Attribute(strAttributes, L"Validate", fVersion ? L"true" : L"false");
		Attribute(strAttributes, L"ComparisonType", fVersion ? NameOf(rgComparison3, p->dwValidate) : L"None");
		Attribute(strAttributes, L"ComparisonFilter", fVersion ? NameOf(rgFilter3, p->dwValidate) : L"None");
		Element(r, L"TargetVersion", p->strVersion, strAttributes);
		if (!SameText(p->strVersion, p->strNewVersion))
			Element(r, L"UpdatedVersion", p->strNewVersion);
		if (p->strLanguage.Length())
			Validated(r, L"TargetLanguage", p->strLanguage, (p->dwValidate & itvLanguage) != 0);
		else if (p->dwValidate & itvLanguage)
			return ERROR_PATCH_PACKAGE_INVALID;
		// a list of xsd: the languages between blanks
		CText strLanguages;
		for (const ICHAR* pch = p->strNewLanguages; *pch; pch++)
			strLanguages.Add(*pch == ',' ? L" " : pch, 1);
		Element(r, L"UpdatedLanguages", strLanguages);
		Validated(r, L"UpgradeCode", p->strUpgrade, (p->dwValidate & itvUpgradeCode) != 0);
		if (p->strNewUpgrade.Length() && !SameText(p->strUpgrade, p->strNewUpgrade))
			Element(r, L"UpdatedUpgradeCode", p->strNewUpgrade);
		r.Add(L"</TargetProduct>");
	}
	for (CCode3* pTarget = m_targets.First(); pTarget; pTarget = pTarget->pNext)
		Element(r, L"TargetProductCode", pTarget->str);
	for (CCode3* pObsolete = m_obsoletes.First(); pObsolete; pObsolete = pObsolete->pNext)
		Element(r, L"ObsoletedPatch", pObsolete->str);
	for (CFamily3* pFamily = m_families.First(); pFamily; pFamily = pFamily->pNext)
	{
		r.Add(L"<SequenceData>");
		Element(r, L"PatchFamily", pFamily->strFamily);
		if (pFamily->strProduct.Length())
			Element(r, L"ProductCode", pFamily->strProduct);
		Element(r, L"Sequence", pFamily->strSequence);
		if (pFamily->fAttributes)
		{
			wsprintfW(szNumber, L"%d", pFamily->dwAttributes);
			Element(r, L"Attributes", szNumber);
		}
		r.Add(L"</SequenceData>");
	}
	return r.Add(L"</MsiPatch>\r\n") ? ERROR_SUCCESS : ERROR_OUTOFMEMORY;
}

static const IID IID_IXMLDOMDocument_3   = { 0x2933BF81, 0x7B36, 0x11d2, { 0xB2, 0x0E, 0x00, 0xC0, 0x4F, 0x98, 0x3E, 0x60 } };
static const CLSID CLSID_DOMDocument30_3 = { 0xf5078f32, 0xc551, 0x11d3, { 0x89, 0xb9, 0x00, 0x00, 0xf8, 0x1f, 0xe2, 0x21 } };

// a node of the document; lets go of it at the end
class CNode3
{
public:
	CNode3() : m_p(0) {}
	~CNode3() { Close(); }
	void Close() { if (m_p) m_p->Release(); m_p = 0; }
	IXMLDOMNode** operator&() { Close(); return &m_p; }
	IXMLDOMNode* operator->() const { return m_p; }
	operator IXMLDOMNode*() const { return m_p; }
	void Take(CNode3& r) { Close(); m_p = r.m_p; r.m_p = 0; }
private:
	CNode3(const CNode3&);
	CNode3& operator=(const CNode3&);
	IXMLDOMNode* m_p;
};

static bool NamedNode(IXMLDOMNode* pNode, const ICHAR* szName)
{
	BSTR bstr = 0;
	if (pNode->get_nodeName(&bstr) != S_OK || !bstr)
		return false;
	bool f = !lstrcmpW(bstr, szName);
	OLEAUT32::SysFreeString(bstr);
	return f;
}

// the first element of a name in a node, or the next one after rNode
static bool Child(IXMLDOMNode* pParent, const ICHAR* szName, CNode3& rNode)
{
	CNode3 next;
	if (rNode)
		rNode->get_nextSibling(&next);
	else
		pParent->get_firstChild(&next);
	while (next && !NamedNode(next, szName))
	{
		CNode3 after;
		next->get_nextSibling(&after);
		next.Take(after);
	}
	rNode.Take(next);
	return rNode != 0;
}

static bool NodeText(IXMLDOMNode* pNode, CText& r)
{
	BSTR bstr = 0;
	if (pNode->get_text(&bstr) != S_OK)
		return false;
	bool f = r.Set(bstr ? bstr : L"");
	OLEAUT32::SysFreeString(bstr);
	return f;
}

static bool ChildText(IXMLDOMNode* pParent, const ICHAR* szName, CText& r, CNode3& rNode)
{
	rNode.Close();
	return Child(pParent, szName, rNode) && NodeText(rNode, r);
}

static bool AttributeText(IXMLDOMNode* pNode, const ICHAR* szName, CText& r)
{
	IXMLDOMNamedNodeMap* pMap = 0;
	if (pNode->get_attributes(&pMap) != S_OK || !pMap)
		return false;
	BSTR bstr = OLEAUT32::SysAllocString(szName);
	CNode3 node;
	bool f = pMap->getNamedItem(bstr, &node) == S_OK && node && NodeText(node, r);
	OLEAUT32::SysFreeString(bstr);
	pMap->Release();
	return f;
}

static bool IsTrue(IXMLDOMNode* pNode, const ICHAR* szName)
{
	CText str;
	return AttributeText(pNode, szName, str) && SameText(str, L"true");
}

static bool ParseTransform(IXMLDOMNode* pNode, CTransform3& r)
{
	CText str;
	CNode3 node;
	r.dwValidate = 0;
	if (!ChildText(pNode, L"TargetProductCode", r.strProduct, node))
		return false;
	if (IsTrue(node, L"Validate"))
		r.dwValidate |= itvProduct;
	if (!ChildText(pNode, L"UpdatedProductCode", r.strNewProduct, node))
		r.strNewProduct.Set(r.strProduct);
	if (!ChildText(pNode, L"TargetVersion", r.strVersion, node))
		return false;
	DWORD dwCompare = 0;
	if (!AttributeText(node, L"ComparisonType", str) || !ValueOf(rgComparison3, str, dwCompare))
		return false;
	bool fType = dwCompare != 0;
	if (!AttributeText(node, L"ComparisonFilter", str) || !ValueOf(rgFilter3, str, dwCompare))
		return false;
	if (IsTrue(node, L"Validate"))
	{
		if (!fType || !(dwCompare & (itvMajVer | itvMinVer | itvUpdVer)))
			return false;
		r.dwValidate |= dwCompare;
	}
	if (!ChildText(pNode, L"UpdatedVersion", r.strNewVersion, node))
		r.strNewVersion.Set(r.strVersion);
	if (!ChildText(pNode, L"TargetLanguage", r.strLanguage, node))
		return false;
	if (IsTrue(node, L"Validate"))
		r.dwValidate |= itvLanguage;
	if (!ChildText(pNode, L"UpdatedLanguages", r.strNewLanguages, node) || !ChildText(pNode, L"UpgradeCode", r.strUpgrade, node))
		return false;
	if (IsTrue(node, L"Validate"))
		r.dwValidate |= itvUpgradeCode;
	if (!ChildText(pNode, L"UpdatedUpgradeCode", r.strNewUpgrade, node))
		r.strNewUpgrade.Set(r.strUpgrade);
	DWORD dw;
	return IsCode(r.strProduct) && Version(r.strVersion, dw, dw) && Version(r.strNewVersion, dw, dw);
}

UINT CPatch3::Parse(const ICHAR* szXml, bool fBlob)
{
	if (!szXml || !*szXml)
		return ERROR_INVALID_PARAMETER;
	IXMLDOMDocument* pDocument = 0;
	HRESULT hRes = OLE32::CoCreateInstance(CLSID_DOMDocument30_3, 0, CLSCTX_INPROC_SERVER, IID_IXMLDOMDocument_3, (void**)&pDocument);
	if (FAILED(hRes))
	{
		DEBUGMSG1(TEXT("Failed to parse XML because MSXML 3.0 or higher required for XML parsing. Error: (%d)"), (const ICHAR*)(INT_PTR)hRes);
		return ERROR_INSTALL_FAILURE_3;
	}
	VARIANT_BOOL fLoaded = VARIANT_FALSE;
	BSTR bstr = OLEAUT32::SysAllocString(szXml);
	pDocument->put_async(VARIANT_FALSE);
	if (fBlob)
		hRes = pDocument->loadXML(bstr, &fLoaded);
	else
	{
		VARIANT var;
		memset(&var, 0, sizeof(var));
		var.vt = VT_BSTR;
		var.bstrVal = bstr;
		hRes = pDocument->load(var, &fLoaded);
	}
	OLEAUT32::SysFreeString(bstr);
	UINT ui = ERROR_INVALID_PATCH_XML;
	CNode3 root, node;
	CText str;
	DWORD dwHigh, dwLow;
	if (FAILED(hRes) || !fLoaded)
		DEBUGMSG1(TEXT("Failed to parse XML. Error: (%d)"), (const ICHAR*)(INT_PTR)hRes);
	else if (Child(pDocument, L"MsiPatch", root) &&
				(!AttributeText(root, L"SchemaVersion", str) || (Version(str, dwHigh, dwLow) && dwHigh == 0x10000 && !dwLow)) &&
				AttributeText(root, L"MinMsiVersion", str) && *(const ICHAR*)str >= '0' && *(const ICHAR*)str <= '9')
	{
		m_iType = 0;
		for (const ICHAR* pch = str; *pch >= '0' && *pch <= '9'; pch++)
			m_iType = m_iType * 10 + *pch - '0';
		m_fTargetsRTM = IsTrue(root, L"TargetsRTM");
		bool fGood = AttributeText(root, L"PatchGUID", m_strCode) && IsCode(m_strCode);
		while (fGood && Child(root, L"TargetProduct", node))
		{
			CTransform3* p = m_transforms.Add();
			fGood = p != 0;
			if (p && !ParseTransform(node, *p))
				m_fBadTransform = true;
		}
		node.Close();
		while (fGood && Child(root, L"TargetProductCode", node))
		{
			CCode3* p = m_targets.Add();
			fGood = p && NodeText(node, p->str);
		}
		node.Close();
		while (fGood && Child(root, L"ObsoletedPatch", node))
		{
			CCode3* p = m_obsoletes.Add();
			fGood = p && NodeText(node, p->str);
		}
		node.Close();
		while (fGood && Child(root, L"SequenceData", node))
		{
			CNode3 part;
			CFamily3* p = m_families.Add();
			m_fSequence = true;
			fGood = p && ChildText(node, L"PatchFamily", p->strFamily, part) && ChildText(node, L"Sequence", p->strSequence, part) &&
					  p->strFamily.Length() && Version(p->strSequence, p->dwHigh, p->dwLow);
			if (!fGood)
				break;
			ChildText(node, L"ProductCode", p->strProduct, part);
			p->dwAttributes = 0;
			p->fAttributes = ChildText(node, L"Attributes", str, part);
			for (const ICHAR* pchNumber = str; p->fAttributes && *pchNumber >= '0' && *pchNumber <= '9'; pchNumber++)
				p->dwAttributes = p->dwAttributes * 10 + *pchNumber - '0';
		}
		if (fGood && m_transforms.Count() && m_targets.Count())
			ui = ERROR_SUCCESS;
	}
	root.Close();
	node.Close();
	pDocument->Release();
	return ui;
}

//____________________________________________________________________________
//
// the order of patches
//
// First the patches of 2.0, in the order given (those already there first): each may make earlier ones obsolete. Then a
// major upgrade, which gives the product another code. Then the minor upgrades, by the version they lead to. A small
// update belongs to the newest version it applies to and comes right after the minor upgrade that leads there; among
// those of one version the families decide.
//____________________________________________________________________________

enum patchtypeEnum { patchMajor = 1, patchMinor = 2, patchSmall = 4 };
enum patchstateEnum { patchNone, patchActive, patchObsolete, patchSuperseded, patchFailed };

// the product at one point of the order
struct CProduct3
{
	CText strCode, strVersion, strUpgrade, strLanguage;
	void Set(const CProduct3& r)
	{
		strCode.Set(r.strCode);
		strVersion.Set(r.strVersion);
		strUpgrade.Set(r.strUpgrade);
		strLanguage.Set(r.strLanguage);
	}
};

struct CEntry3
{
	CEntry3*       pNext;
	CPatch3        patch;
	CPlan3*        pPlan;         // when the engine asks
	int            iArg;          // -1: only installed
	DWORD          dwOldState;    // MSIPATCHSTATE_* if installed
	int            iType;
	patchstateEnum state;
	UINT           uiError;
	int            iLevel;        // which version of the product: 0 before all minor upgrades
	int            iOrder;        // at the end, from 0
	bool           fMaySupersede; // a minor upgrade that a later one makes needless
	bool Old() const { return !patch.m_fSequence; }
};

class CSequencer3
{
public:
	CSequencer3(IMsiServices& riServices) : m_riServices(riServices), m_cLevels(0), m_uiStat(ERROR_SUCCESS), m_fStop(false) {}
	UINT Open(const ICHAR* szPackage);
	UINT Open(IMsiDatabase& riDatabase);
	UINT AddInstalled(const CWho3& rWho, const ICHAR* szSquid);
	void AddArgument(int iArg, const MSIPATCHSEQUENCEINFOW& rInfo, UINT& ruiError);
	UINT Run();
	void Results(MSIPATCHSEQUENCEINFOW* rgInfo) const;
	bool AddPlanned(CPlan3& r);
	bool Planned(bool& rfAnyNew) const;
private:
	enum { cMaxLevels = 256 };
	void Failed(UINT ui) { if (m_uiStat != ERROR_INSTALL_FAILURE_3) m_uiStat = ui == ERROR_INSTALL_FAILURE_3 ? ui : ERROR_PATCH_NO_SEQUENCE; }
	void Fail(CEntry3& r, UINT ui);
	bool Applies(const CEntry3& r, const CProduct3& rFrom, CProduct3* pTo) const;
	void SetType(CEntry3& r);
	void Replay(const CEntry3* pUpto);
	void Check();
	void OldPatches();
	void MajorUpgrade();
	bool MinorChain(bool fCheckOnly, const CEntry3* pWithout);
	void MinorUpgrades();
	void SmallUpdates();
	void OrderLevel(int iLevel, int& riOrder);
	void Supersede(int cOrdered);
	CEntry3* AtOrder(int iOrder) const;
	bool FamilyCounts(const CFamily3& rFamily, const CEntry3& rEntry) const;

	IMsiServices&   m_riServices;
	CList3<CEntry3> m_entries;
	CProduct3       m_product;               // as the package has it
	CProduct3       m_base;                  // after the old patches and the major upgrade
	CProduct3       m_current;
	int             m_cLevels;
	UINT            m_uiStat;
	bool            m_fStop;                 // an error that ends it all: nobody gets a number
	CProduct3       m_rgLevels[cMaxLevels];
};

static UINT Property3(IMsiDatabase& riDatabase, const ICHAR* szName, CText& rValue)
{
	ICHAR szQuery[128];
	wsprintfW(szQuery, L"SELECT `Value` FROM `Property` WHERE `Property`='%s'", szName);
	PMsiView pView(0);
	PMsiRecord pError(riDatabase.OpenView(szQuery, ivcFetch, *&pView));
	if (pError || (pError = pView->Execute(0)) != 0)
		return ERROR_INSTALL_PACKAGE_INVALID;
	PMsiRecord pRow(pView->Fetch());
	if (pRow)
		rValue.Set(MsiString(pRow->GetMsiString(1)));
	return ERROR_SUCCESS;
}

UINT CSequencer3::Open(const ICHAR* szPackage)
{
	PMsiStorage pStorage(0);
	UINT ui = OpenAndValidateMsiStorage(szPackage, stDatabase, m_riServices, *&pStorage, false, 0, 0);
	if (ui != ERROR_SUCCESS)
		return ui == ERROR_FILE_NOT_FOUND || ui == ERROR_PATH_NOT_FOUND ? ERROR_OPEN_FAILED : ui;
	PMsiDatabase pDatabase(0);
	PMsiRecord pError(m_riServices.CreateDatabaseFromStorage(*pStorage, fTrue, *&pDatabase));
	if (pError)
		return ERROR_INSTALL_PACKAGE_OPEN_FAILED;
	return Open(*pDatabase);
}

UINT CSequencer3::Open(IMsiDatabase& riDatabase)
{
	UINT ui;
	if ((ui = Property3(riDatabase, L"ProductCode", m_product.strCode)) != ERROR_SUCCESS ||
		(ui = Property3(riDatabase, L"ProductVersion", m_product.strVersion)) != ERROR_SUCCESS ||
		(ui = Property3(riDatabase, L"UpgradeCode", m_product.strUpgrade)) != ERROR_SUCCESS ||
		(ui = Property3(riDatabase, L"ProductLanguage", m_product.strLanguage)) != ERROR_SUCCESS)
		return ui;
	DWORD dw;
	if (!IsCode(m_product.strCode) || (m_product.strUpgrade.Length() && !IsCode(m_product.strUpgrade)) || !Version(m_product.strVersion, dw, dw))
		return ERROR_INVALID_PARAMETER;
	return ERROR_SUCCESS;
}

UINT CSequencer3::AddInstalled(const CWho3& rWho, const ICHAR* szSquid)
{
	// applied ones in their order, then those that others have superseded
	static const DWORD rgdwFilter[2] = { MSIPATCHSTATE_APPLIED, MSIPATCHSTATE_SUPERSEDED | MSIPATCHSTATE_OBSOLETED };
	for (int iPass = 0; iPass < 2; iPass++)
	{
		ICHAR szPatch[cchGUIDPacked + 1];
		DWORD dwState;
		for (DWORD i = 0; EnumPatches3(rWho, szSquid, rgdwFilter[iPass], i, szPatch, dwState) == ERROR_SUCCESS; i++)
		{
			CText strPackage;
			UINT ui = PatchInfo3(rWho, szPatch, szSquid, L"LocalPackage", strPackage);
			// One that is only kept and whose package is not known any more can never be applied again: it does
			// not stand in the way of every other patch of the product. (Until 2026-12-30 the removal of another
			// product took the package of a patch this one kept, execute.cpp, PatchHasClients.)
			if (ui != ERROR_SUCCESS && iPass == 1)
				continue;
			if (ui != ERROR_SUCCESS)
				return ui;
			CEntry3* p = m_entries.Add();
			if (!p)
				return ERROR_OUTOFMEMORY;
			p->iArg = -1;
			p->dwOldState = dwState;
			p->state = patchNone;
			p->uiError = p->patch.Load(m_riServices, strPackage, false);
			if (p->uiError != ERROR_SUCCESS)
				return p->uiError;
		}
	}
	return ERROR_SUCCESS;
}

void CSequencer3::AddArgument(int iArg, const MSIPATCHSEQUENCEINFOW& rInfo, UINT& ruiError)
{
	CEntry3* pNew = m_entries.Add();
	if (!pNew)
	{
		ruiError = ERROR_OUTOFMEMORY;
		return;
	}
	pNew->iArg = iArg;
	pNew->dwOldState = 0;
	pNew->state = patchNone;
	if (rInfo.ePatchDataType > MSIPATCH_DATATYPE_XMLBLOB || !rInfo.szPatchData || !*rInfo.szPatchData)
		pNew->uiError = ERROR_INVALID_PARAMETER;
	else if (rInfo.ePatchDataType == MSIPATCH_DATATYPE_PATCHFILE)
		pNew->uiError = pNew->patch.Load(m_riServices, rInfo.szPatchData, false) == ERROR_SUCCESS ? ERROR_SUCCESS : ERROR_INSTALL_PACKAGE_INVALID;
	else
		pNew->uiError = pNew->patch.Parse(rInfo.szPatchData, rInfo.ePatchDataType == MSIPATCH_DATATYPE_XMLBLOB);
	for (CEntry3* p = m_entries.First(); p != pNew && !pNew->uiError; p = p->pNext)
	{
		if (p->state == patchFailed || !SameText(p->patch.m_strCode, pNew->patch.m_strCode))
			continue;
		if (p->iArg >= 0)
		{
			DEBUGMSG1(TEXT("%s input patch was passed in several times! Only the first instance will be sequenced."), (const ICHAR*)pNew->patch.m_strCode);
			pNew->uiError = ERROR_INVALID_PARAMETER;
			pNew->state = patchFailed;
			return;              // no failure of the whole
		}
		// already installed: that one stands for both
		p->iArg = iArg;
		pNew->iArg = -1;
		pNew->state = patchFailed;
		return;
	}
	ruiError = pNew->uiError;
	if (pNew->uiError)
	{
		pNew->state = patchFailed;
		Failed(pNew->uiError);
		m_fStop = true;
	}
}

void CSequencer3::Fail(CEntry3& r, UINT ui)
{
	DEBUGMSG2(TEXT("PATCH SEQUENCER: patch %s cannot be sequenced. Error: %d"), (const ICHAR*)r.patch.m_strCode, (const ICHAR*)(INT_PTR)ui);
	r.state = patchFailed;
	r.uiError = ui;
}

static int Number(const ICHAR* sz)
{
	int i = 0;
	while (*sz >= '0' && *sz <= '9')
		i = i * 10 + *sz++ - '0';
	return i;
}

// may a transform be applied to the product as it is now?
static bool Fits(const CTransform3& r, const CProduct3& rProduct)
{
	if ((r.dwValidate & itvLanguage) && Number(r.strLanguage) != Number(rProduct.strLanguage))
		return false;
	if ((r.dwValidate & itvProduct) && !SameText(r.strProduct, rProduct.strCode))
		return false;
	if ((r.dwValidate & itvUpgradeCode) && r.strUpgrade.Length() && !SameText(r.strUpgrade, rProduct.strUpgrade))
		return false;
	if (!(r.dwValidate & (itvMajVer | itvMinVer | itvUpdVer)))
		return true;
	DWORD dwHigh1, dwLow1, dwHigh2, dwLow2;
	Version(rProduct.strVersion, dwHigh1, dwLow1);
	Version(r.strVersion, dwHigh2, dwLow2);
	DWORD dwHighMask = r.dwValidate & itvMajVer ? 0xffff0000 : 0xffffffff;
	DWORD dwLowMask = r.dwValidate & (itvMajVer | itvMinVer) ? 0 : 0xffff0000;
	int i = Compare(dwHigh1 & dwHighMask, dwLow1 & dwLowMask, dwHigh2 & dwHighMask, dwLow2 & dwLowMask);
	if (r.dwValidate & itvLess)
		return i < 0;
	if (r.dwValidate & itvLessOrEqual)
		return i <= 0;
	if (r.dwValidate & itvEqual)
		return i == 0;
	if (r.dwValidate & itvGreaterOrEqual)
		return i >= 0;
	if (r.dwValidate & itvGreater)
		return i > 0;
	return true;
}

bool CSequencer3::Applies(const CEntry3& r, const CProduct3& rFrom, CProduct3* pTo) const
{
	CProduct3 now;
	now.Set(rFrom);
	bool fFits = false;
	for (CTransform3* p = r.patch.m_transforms.First(); p; p = p->pNext)
	{
		if (!Fits(*p, now))
			continue;
		fFits = true;
		if (r.iType & patchMajor)
			now.strCode.Set(p->strNewProduct);
		if (!(r.iType & patchSmall))
			now.strVersion.Set(p->strNewVersion);
		if (Number(p->strNewLanguages))
			now.strLanguage.Set(p->strNewLanguages);
		if (p->strNewUpgrade.Length() && !SameText(p->strNewUpgrade, now.strUpgrade))
		{
			DEBUGMSG1(TEXT("PATCH SEQUENCER WARNING: %s patch changes the upgrade code."), (const ICHAR*)r.patch.m_strCode);
			now.strUpgrade.Set(p->strNewUpgrade);
		}
		if (!(r.iType & patchMajor))
			break;
	}
	if (fFits && pTo)
		pTo->Set(now);
	DEBUGMSG2(TEXT("PATCH SEQUENCER: patch %s is %sapplicable."), (const ICHAR*)r.patch.m_strCode, fFits ? L"" : L"not ");
	return fFits;
}

// major upgrade, minor upgrade or small update: seen in the pair for this product
void CSequencer3::SetType(CEntry3& r)
{
	if (r.patch.m_fBadTransform)
		return;
	const CTransform3* p = r.patch.m_transforms.First();
	while (p && !SameText(p->strProduct, m_product.strCode))
		p = p->pNext;
	if (!p)
		p = r.patch.m_transforms.First();
	r.iType = !SameText(p->strProduct, p->strNewProduct) ? patchMajor : CompareVersions(p->strVersion, p->strNewVersion) ? patchMinor : patchSmall;
	if (r.patch.m_fTargetsRTM && (r.iType != patchMinor || !r.patch.m_fSequence))
	{
		DEBUGMSG1(TEXT("PATCH SEQUENCER WARNING: %s patch targets the original version but is no minor upgrade with sequencing information."), (const ICHAR*)r.patch.m_strCode);
		r.patch.m_fTargetsRTM = false;
	}
}

// the product after the active old patches before one
void CSequencer3::Replay(const CEntry3* pUpto)
{
	m_current.Set(m_product);
	for (CEntry3* p = m_entries.First(); p != pUpto; p = p->pNext)
		if (p->Old() && p->state == patchActive)
			Applies(*p, m_current, &m_current);
}

// what is wrong with a new patch before any order is looked for; the wrong kind of a major upgrade ends it all
void CSequencer3::Check()
{
	bool fNewer = false;
	int cMajor = 0;
	CEntry3* p;
	for (p = m_entries.First(); p; p = p->pNext)
		if (p->dwOldState && p->state != patchFailed && !p->Old())
			fNewer = true;
	for (p = m_entries.First(); p; p = p->pNext)
	{
		if (p->dwOldState || p->state == patchFailed)
			continue;
		if (p->patch.m_fBadTransform)
		{
			Fail(*p, ERROR_INVALID_DATA);
			Failed(ERROR_INVALID_DATA);
			m_fStop = true;
			continue;
		}
		const CTransform3* pTransform = p->patch.m_transforms.First();
		while (pTransform && !SameText(pTransform->strProduct, m_product.strCode))
			pTransform = pTransform->pNext;
		if (!pTransform)
		{
			Fail(*p, ERROR_PATCH_TARGET_NOT_FOUND);
			continue;
		}
		if (p->iType != patchMajor)
			continue;
		if (!p->Old())
		{
			DEBUGMSG1(TEXT("PATCH SEQUENCER ERROR: major upgrade patch %s is an unsupported patch type."), (const ICHAR*)p->patch.m_strCode);
		}
		else if (fNewer)
		{
			DEBUGMSG1(TEXT("PATCH SEQUENCER ERROR: major upgrade patch %s cannot be applied because 3.0 patches have already been applied."), (const ICHAR*)p->patch.m_strCode);
		}
		else if (++cMajor > 1)
		{
			DEBUGMSG1(TEXT("PATCH SEQUENCER ERROR: more than one new major upgrade patch: %s"), (const ICHAR*)p->patch.m_strCode);
		}
		else
			continue;
		Fail(*p, ERROR_INVALID_PARAMETER);
		Failed(ERROR_INVALID_PARAMETER);
		m_fStop = true;
	}
}

void CSequencer3::OldPatches()
{
	CEntry3* p;
	for (p = m_entries.First(); p; p = p->pNext)
	{
		if (!p->Old() || p->state == patchFailed)
			continue;
		// those it replaces go first; they come back if it does not apply without them
		for (CCode3* pCode = p->patch.m_obsoletes.First(); pCode; pCode = pCode->pNext)
			for (CEntry3* pOther = m_entries.First(); pOther != p; pOther = pOther->pNext)
				if (pOther->Old() && pOther->state == patchActive && SameText(pOther->patch.m_strCode, pCode->str))
					pOther->state = patchObsolete, pOther->iLevel = -1;
		Replay(p);
		bool fApplies = Applies(*p, m_current, &m_current);
		p->state = patchActive;
		p->iLevel = 0;
		for (CEntry3* pOther = m_entries.First(); pOther != p; pOther = pOther->pNext)
			if (pOther->Old() && pOther->state == patchObsolete && pOther->iLevel == -1)
				if (fApplies)
					pOther->iLevel = 0;
				else
					pOther->state = patchActive;
		if (!fApplies)
			Fail(*p, ERROR_PATCH_TARGET_NOT_FOUND);
	}
	Replay(0);
}

void CSequencer3::MajorUpgrade()
{
	for (CEntry3* p = m_entries.First(); p; p = p->pNext)
	{
		if (p->Old() || p->state != patchNone || p->iType != patchMajor)
			continue;
		if (Applies(*p, m_current, &m_current))
			p->state = patchActive;
		else
			Fail(*p, ERROR_PATCH_TARGET_NOT_FOUND);
	}
	m_base.Set(m_current);
}

static const ICHAR* ResultVersion(const CEntry3& r) { return r.patch.m_transforms.First()->strNewVersion; }

// Walks the minor upgrades in the order of the versions they lead to. To check only: does all still apply without one?
bool CSequencer3::MinorChain(bool fCheckOnly, const CEntry3* pWithout)
{
	CProduct3 now;
	now.Set(m_base);
	if (!fCheckOnly)
		m_rgLevels[0].Set(m_base), m_cLevels = 1;
	const CEntry3* pLast = 0;
	for (;;)
	{
		// the next one: lowest version above the last, of equal ones the first in the list
		CEntry3* pNext = 0;
		bool fPassed = pLast == 0;
		for (CEntry3* p = m_entries.First(); p; p = p->pNext)
		{
			bool fThis = p == pLast;
			if (!p->Old() && p->iType == patchMinor && !fThis && p->state != patchFailed && p->state != patchObsolete)
			{
				int i = pLast ? CompareVersions(ResultVersion(*p), ResultVersion(*pLast)) : 1;
				if ((i > 0 || (i == 0 && fPassed)) && (!pNext || CompareVersions(ResultVersion(*p), ResultVersion(*pNext)) < 0))
					pNext = p;
			}
			fPassed = fPassed || fThis;
		}
		if (!pNext)
			return true;
		pLast = pNext;
		if (pNext == pWithout || (fCheckOnly && pNext->state != patchActive))
			continue;
		bool fApplies = Applies(*pNext, pNext->patch.m_fTargetsRTM ? m_base : now, &now);
		if (fCheckOnly)
		{
			if (!fApplies)
				return false;
			continue;
		}
		if (!fApplies || m_cLevels == cMaxLevels)
		{
			Fail(*pNext, ERROR_PATCH_TARGET_NOT_FOUND);
			continue;
		}
		pNext->state = patchActive;
		pNext->iLevel = m_cLevels;
		m_rgLevels[m_cLevels++].Set(now);
	}
}

void CSequencer3::MinorUpgrades() { MinorChain(false, 0); }

bool CSequencer3::FamilyCounts(const CFamily3& rFamily, const CEntry3& rEntry) const
{
	return !rFamily.strProduct.Length() || SameText(rFamily.strProduct, m_rgLevels[rEntry.iLevel].strCode);
}

void CSequencer3::SmallUpdates()
{
	for (CEntry3* p = m_entries.First(); p; p = p->pNext)
	{
		if (p->Old() || p->state != patchNone || p->iType != patchSmall)
			continue;
		int iLevel = m_cLevels;
		while (--iLevel >= 0 && !Applies(*p, m_rgLevels[iLevel], 0))
			;
		if (iLevel < 0)
		{
			Fail(*p, ERROR_PATCH_TARGET_NOT_FOUND);
			continue;
		}
		p->iLevel = iLevel;
		bool fFamily = false;
		for (CFamily3* pFamily = p->patch.m_families.First(); pFamily; pFamily = pFamily->pNext)
			fFamily = fFamily || FamilyCounts(*pFamily, *p);
		if (fFamily)
			p->state = patchActive;
		else
		{
			DEBUGMSG1(TEXT("PATCH SEQUENCER ERROR: %s patch has no sequencing information for this product."), (const ICHAR*)p->patch.m_strCode);
			Fail(*p, ERROR_PATCH_PACKAGE_INVALID);
			Failed(ERROR_PATCH_PACKAGE_INVALID);
		}
	}
}

// The small updates of one version, in steps: each takes all that have nobody left before them in any family.
void CSequencer3::OrderLevel(int iLevel, int& riOrder)
{
	const int iTaken = -2;
	for (;;)
	{
		int cLeft = 0, cTaken = 0;
		CEntry3* p;
		for (p = m_entries.First(); p; p = p->pNext)
		{
			if (p->Old() || p->iType != patchSmall || p->state != patchActive || p->iLevel != iLevel || p->iOrder != -1)
				continue;
			cLeft++;
			bool fFree = true;
			for (CFamily3* pFamily = p->patch.m_families.First(); pFamily && fFree; pFamily = pFamily->pNext)
			{
				if (!FamilyCounts(*pFamily, *p))
					continue;
				for (CEntry3* pOther = m_entries.First(); pOther && fFree; pOther = pOther->pNext)
				{
					if (pOther == p || pOther->Old() || pOther->iType != patchSmall || pOther->state != patchActive ||
						 pOther->iLevel != iLevel || pOther->iOrder >= 0)
						continue;
					for (CFamily3* pBefore = pOther->patch.m_families.First(); pBefore; pBefore = pBefore->pNext)
						if (FamilyCounts(*pBefore, *pOther) && !lstrcmpW(pBefore->strFamily, pFamily->strFamily) &&
							 Compare(pBefore->dwHigh, pBefore->dwLow, pFamily->dwHigh, pFamily->dwLow) < 0)
							fFree = false;
				}
			}
			if (fFree)
				p->iOrder = iTaken, cTaken++;
		}
		if (!cLeft)
			return;
		if (!cTaken)
		{
			// each waits for another
			for (p = m_entries.First(); p; p = p->pNext)
				if (!p->Old() && p->iType == patchSmall && p->state == patchActive && p->iLevel == iLevel && p->iOrder == -1)
					Fail(*p, ERROR_PATCH_NO_SEQUENCE);
			Failed(ERROR_PATCH_NO_SEQUENCE);
			return;
		}
		while (cTaken--)
		{
			CEntry3* pFirst = 0;
			for (p = m_entries.First(); p; p = p->pNext)
				if (p->iOrder == iTaken && (!pFirst || lstrcmpiW(p->patch.m_strCode, pFirst->patch.m_strCode) < 0))
					pFirst = p;
			pFirst->iOrder = riOrder++;
		}
	}
}

CEntry3* CSequencer3::AtOrder(int iOrder) const
{
	CEntry3* p = m_entries.First();
	while (p && p->iOrder != iOrder)
		p = p->pNext;
	return p;
}

// the highest sequence so far of a family among patches that supersede, for each kind of patch
struct CTop3
{
	CTop3*       pNext;
	const ICHAR* szFamily;
	int          iType;
	DWORD        dwHigh, dwLow;
	DWORD        dwOldState;
};

static CTop3* Top(const CList3<CTop3>& rList, const ICHAR* szFamily, int iType)
{
	CTop3* p = rList.First();
	while (p && (p->iType != iType || lstrcmpW(p->szFamily, szFamily)))
		p = p->pNext;
	return p;
}

// From the last to the first: a patch is needless if in each of its families a later one supersedes and stands higher.
void CSequencer3::Supersede(int cOrdered)
{
	CList3<CTop3> tops;
	int iOrder;
	for (iOrder = cOrdered - 1; iOrder >= 0; iOrder--)
	{
		CEntry3* p = AtOrder(iOrder);
		if (!p || p->Old() || p->iType == patchMajor)
			continue;
		int cRows = 0, cBelow = 0;
		CFamily3* pFamily;
		for (pFamily = p->patch.m_families.First(); pFamily; pFamily = pFamily->pNext)
		{
			if (!FamilyCounts(*pFamily, *p))
				continue;
			cRows++;
			CTop3* pTop = Top(tops, pFamily->strFamily, p->iType);
			if (!pTop && p->iType == patchSmall)
				pTop = Top(tops, pFamily->strFamily, patchMinor);
			if (pTop && Compare(pFamily->dwHigh, pFamily->dwLow, pTop->dwHigh, pTop->dwLow) < 0 &&
				 !(p->iType == patchMinor && p->dwOldState == MSIPATCHSTATE_APPLIED && pTop->dwOldState == MSIPATCHSTATE_SUPERSEDED))
				cBelow++;
		}
		if (cRows && cRows == cBelow)
		{
			if (p->iType == patchSmall)
				p->state = patchSuperseded;
			else
				p->fMaySupersede = true;
			continue;
		}
		for (pFamily = p->patch.m_families.First(); pFamily; pFamily = pFamily->pNext)
		{
			if (!FamilyCounts(*pFamily, *p) || !(pFamily->dwAttributes & 1))
				continue;
			CTop3* pTop = Top(tops, pFamily->strFamily, p->iType);
			if (pTop && Compare(pTop->dwHigh, pTop->dwLow, pFamily->dwHigh, pFamily->dwLow) >= 0)
				continue;
			if (!pTop && (pTop = tops.Add()) == 0)
				continue;
			pTop->szFamily = pFamily->strFamily;
			pTop->iType = p->iType;
			pTop->dwHigh = pFamily->dwHigh;
			pTop->dwLow = pFamily->dwLow;
			pTop->dwOldState = p->dwOldState;
		}
	}
	// a minor upgrade goes only if the later ones do not need its version
	for (iOrder = 0; iOrder < cOrdered; iOrder++)
	{
		CEntry3* p = AtOrder(iOrder);
		if (p && p->fMaySupersede && MinorChain(true, p))
			p->state = patchSuperseded;
	}
	// one made for the original version takes the place of all before it, back to the last major upgrade
	for (iOrder = cOrdered - 1; iOrder >= 0; iOrder--)
	{
		CEntry3* p = AtOrder(iOrder);
		if (!p || p->state != patchActive || !p->patch.m_fTargetsRTM)
			continue;
		while (--iOrder >= 0)
		{
			CEntry3* pBefore = AtOrder(iOrder);
			if (!pBefore)
				continue;
			if (pBefore->iType == patchMajor)
				break;
			if (pBefore->state == patchActive)
				pBefore->state = pBefore->Old() ? patchObsolete : patchSuperseded;
		}
		break;
	}
}

UINT CSequencer3::Run()
{
	CEntry3* p;
	for (p = m_entries.First(); p; p = p->pNext)
	{
		p->iLevel = 0;
		p->iOrder = -1;
		p->fMaySupersede = false;
		p->iType = 0;
		if (p->state != patchFailed)
			SetType(*p);
	}
	if (!m_fStop)
		Check();
	if (m_fStop)
	{
		for (p = m_entries.First(); p; p = p->pNext)
			p->state = patchFailed;
		return m_uiStat;
	}
	OldPatches();
	MajorUpgrade();
	MinorUpgrades();
	SmallUpdates();

	int iOrder = 0;
	for (p = m_entries.First(); p; p = p->pNext)
		if (p->Old() && p->state == patchActive)
			p->iOrder = iOrder++;
	for (p = m_entries.First(); p; p = p->pNext)
		if (!p->Old() && p->iType == patchMajor && p->state == patchActive)
			p->iOrder = iOrder++;
	for (int iLevel = 0; iLevel < m_cLevels; iLevel++)
	{
		for (p = m_entries.First(); p; p = p->pNext)
			if (iLevel && !p->Old() && p->iType == patchMinor && p->state == patchActive && p->iLevel == iLevel)
				p->iOrder = iOrder++;
		OrderLevel(iLevel, iOrder);
	}
	Supersede(iOrder);
	return m_uiStat;
}

void CSequencer3::Results(MSIPATCHSEQUENCEINFOW* rgInfo) const
{
	// the numbers of those asked about, without gaps
	for (CEntry3* p = m_entries.First(); p; p = p->pNext)
	{
		if (p->iArg < 0)
			continue;
		rgInfo[p->iArg].uStatus = p->uiError;
		rgInfo[p->iArg].dwOrder = (DWORD)-1;
		if (p->state != patchActive)
			continue;
		DWORD dwOrder = 0;
		for (CEntry3* pOther = m_entries.First(); pOther; pOther = pOther->pNext)
			if (pOther->iArg >= 0 && pOther->state == patchActive && pOther->iOrder < p->iOrder)
				dwOrder++;
		rgInfo[p->iArg].dwOrder = dwOrder;
	}
}

static bool MyProduct(const ICHAR* szSquid, CWho3& rWho, INSTALLSTATE& rState);

bool CSequencer3::AddPlanned(CPlan3& r)
{
	CEntry3* p = m_entries.Add();
	if (!p)
		return false;
	p->pPlan = &r;
	p->iArg = r.iNew;
	p->dwOldState = r.dwOldState;
	p->state = patchNone;
	p->uiError = p->patch.Load(m_riServices, r.strPackage, false);
	return p->uiError == ERROR_SUCCESS;
}

bool CSequencer3::Planned(bool& rfAnyNew) const
{
	rfAnyNew = false;
	if (m_fStop)
		return false;
	for (CEntry3* p = m_entries.First(); p; p = p->pNext)
	{
		CPlan3& r = *p->pPlan;
		r.dwState = p->state == patchActive ? MSIPATCHSTATE_APPLIED : p->state == patchSuperseded ? MSIPATCHSTATE_SUPERSEDED :
						p->state == patchObsolete ? MSIPATCHSTATE_OBSOLETED : 0;
		r.iOrder = p->iOrder;
		if (p->iArg >= 0 && r.dwState)
			rfAnyNew = true;
	}
	return true;
}

void ListPatches3(const ICHAR* szProduct, CList3<CPlan3>& rPlan)
{
	static const DWORD rgdwFilter[2] = { MSIPATCHSTATE_APPLIED, MSIPATCHSTATE_SUPERSEDED | MSIPATCHSTATE_OBSOLETED };
	ICHAR szSquid[cchGUIDPacked + 1], szPatch[cchGUIDPacked + 1], szCode[cchGUID + 1];
	CWho3 who;
	INSTALLSTATE is;
	if (!szProduct || !PackCode3(szProduct, szSquid) || !MyProduct(szSquid, who, is))
		return;
	int iOrder = 0;
	for (int iPass = 0; iPass < 2; iPass++)
	{
		DWORD dwState;
		for (DWORD i = 0; EnumPatches3(who, szSquid, rgdwFilter[iPass], i, szPatch, dwState) == ERROR_SUCCESS; i++)
		{
			CPlan3* p = UnpackCode3(szPatch, szCode) ? rPlan.Add() : 0;
			if (!p)
				return;
			p->strCode.Set(szCode);
			PatchInfo3(who, szPatch, szSquid, L"LocalPackage", p->strPackage);
			if (!iPass)
				PatchInfo3(who, szPatch, szSquid, L"Transforms", p->strTransforms);
			p->dwOldState = p->dwState = iPass ? dwState : MSIPATCHSTATE_APPLIED;
			p->iOrder = iOrder++;
		}
	}
}

bool PlanPatches3(IMsiServices& riServices, IMsiDatabase& riPackage, const ICHAR* szRemove, CList3<CPlan3>& rPlan)
{
	CSequencer3* pSequencer = new CSequencer3(riServices);
	if (!pSequencer)
		return false;
	MsiString strRemove(szRemove);
	bool fDone = pSequencer->Open(riPackage) == ERROR_SUCCESS, fNew = false, fAnyNew = false;
	CPlan3* p;
	for (p = rPlan.First(); p && fDone; p = p->pNext)
	{
		if (p->iNew < 0 && strRemove.Compare(iscWithinI, p->strCode))
			continue;
		if (p->iNew >= 0)
		{
			// one that is there already is not new
			CPlan3* pOld = rPlan.First();
			while (pOld != p && !SameText(pOld->strCode, p->strCode))
				pOld = pOld->pNext;
			if (pOld != p)
				continue;
			fNew = true;
		}
		fDone = pSequencer->AddPlanned(*p);
	}
	if (fDone)
	{
		pSequencer->Run();
		for (p = rPlan.First(); p; p = p->pNext)
			p->dwState = 0;
		fDone = pSequencer->Planned(fAnyNew) && (fAnyNew || !fNew);
	}
	delete pSequencer;
	return fDone;
}

void OrderPatches3(CList3<CPlan3>& rPlan)
{
	// numbers without gaps: applied ones, those replaced by others, those that go
	int cAll = rPlan.Count(), iNext = 0;
	CPlan3* p;
	int* rgiOrder = new int[cAll + 1];
	if (!rgiOrder)
		return;
	for (p = rPlan.First(); p; p = p->pNext, iNext++)
		rgiOrder[iNext] = -1;
	int iOrder = 0;
	for (int iPass = 0; iPass < 3; iPass++)
		for (;;)
		{
			CPlan3* pBest = 0;
			int i = 0, iBest = 0;
			for (p = rPlan.First(); p; p = p->pNext, i++)
				if (rgiOrder[i] < 0 && (p->dwState == MSIPATCHSTATE_APPLIED ? 0 : p->dwState ? 1 : 2) == iPass && (!pBest || p->iOrder < pBest->iOrder))
					pBest = p, iBest = i;
			if (!pBest)
				break;
			rgiOrder[iBest] = iOrder++;
		}
	iNext = 0;
	for (p = rPlan.First(); p; p = p->pNext)
		p->iOrder = rgiOrder[iNext++];
	delete[] rgiOrder;
}

// with szSquid the patches of that installation count too
static UINT Sequence(const ICHAR* szPackage, const CWho3* pWho, const ICHAR* szSquid, DWORD cInfo, MSIPATCHSEQUENCEINFOW* rgInfo)
{
	CServices3 piServices;
	if (!piServices)
		return ERROR_INSTALL_FAILURE_3;
	HRESULT hRes = OLE32::CoInitialize(0);
	UINT ui = ERROR_OUTOFMEMORY;
	CSequencer3* p = new CSequencer3(*piServices);
	if (p)
	{
		ui = p->Open(szPackage);
		if (ui == ERROR_SUCCESS && pWho)
			ui = p->AddInstalled(*pWho, szSquid);
		if (ui == ERROR_SUCCESS)
		{
			for (DWORD i = 0; i < cInfo; i++)
				p->AddArgument(i, rgInfo[i], rgInfo[i].uStatus);
			ui = p->Run();
			p->Results(rgInfo);
		}
		delete p;
	}
	if (SUCCEEDED(hRes))
		OLE32::CoUninitialize();
	return ui;
}

static void ClearInfo(DWORD cInfo, MSIPATCHSEQUENCEINFOW* rgInfo)
{
	for (DWORD i = 0; i < cInfo; i++)
		rgInfo[i].dwOrder = (DWORD)-1, rgInfo[i].uStatus = ERROR_SUCCESS;
}

static bool InCustomAction3(const ICHAR* szFunction)
{
	if (g_scServerContext != scCustomActionServer)
		return false;
	DEBUGMSG1(TEXT("%s ERROR: cannot be called from custom actions."), szFunction);
	return true;
}

static UINT DetermineApplicablePatches(const ICHAR* szPackage, DWORD cInfo, MSIPATCHSEQUENCEINFOW* rgInfo)
{
	if (InCustomAction3(L"MsiDetermineApplicablePatches"))
		return ERROR_CALL_NOT_IMPLEMENTED;
	if (!cInfo || !rgInfo || (int)cInfo < 0)
		return ERROR_INVALID_PARAMETER;
	ClearInfo(cInfo, rgInfo);
	if (!szPackage || !*szPackage)
		return ERROR_INVALID_PARAMETER;
	return Sequence(szPackage, 0, 0, cInfo, rgInfo);
}

static UINT DeterminePatchSequence(const ICHAR* szProduct, const ICHAR* szSid, DWORD dwContext, DWORD cInfo, MSIPATCHSEQUENCEINFOW* rgInfo)
{
	if (InCustomAction3(L"MsiDeterminePatchSequence"))
		return ERROR_CALL_NOT_IMPLEMENTED;
	if (!cInfo || !rgInfo || (int)cInfo < 0)
		return ERROR_INVALID_PARAMETER;
	ClearInfo(cInfo, rgInfo);
	ICHAR szSquid[cchGUIDPacked + 1];
	if (!szProduct || !*szProduct || !PackCode3(szProduct, szSquid))
		return ERROR_INVALID_PARAMETER;
	if (szSid && (!*szSid || dwContext == MSIINSTALLCONTEXT_MACHINE || SameText(szSid, L"S-1-1-0") || SameText(szSid, szLocalSystemSID)))
		return ERROR_INVALID_PARAMETER;
	if (dwContext != MSIINSTALLCONTEXT_USERMANAGED && dwContext != MSIINSTALLCONTEXT_USERUNMANAGED && dwContext != MSIINSTALLCONTEXT_MACHINE)
		return ERROR_INVALID_PARAMETER;
	CWho3 who;
	UINT ui = Who3(szSid, dwContext, who);
	if (ui != ERROR_SUCCESS)
		return ui;
	INSTALLSTATE is;
	CText strPackage;
	if (!ProductState3(who, szSquid, is) || ProductInfo3(who, szSquid, L"LocalPackage", strPackage) != ERROR_SUCCESS || !strPackage.Length())
		return ERROR_UNKNOWN_PRODUCT;
	return Sequence(strPackage, &who, szSquid, cInfo, rgInfo);
}

static UINT ExtractPatchXMLData(const ICHAR* szPatch, DWORD dwReserved, CText& rXml)
{
	if (!szPatch || !*szPatch || dwReserved)
		return ERROR_INVALID_PARAMETER;
	CServices3 piServices;
	if (!piServices)
		return ERROR_INSTALL_FAILURE_3;
	CPatch3* p = new CPatch3;
	UINT ui = p ? p->Load(*piServices, szPatch, true) : ERROR_OUTOFMEMORY;
	if (ui == ERROR_SUCCESS)
		ui = p->Write(rXml);
	delete p;
	return ui;
}

//____________________________________________________________________________
//
// several patches at once, and removal
//____________________________________________________________________________

// the installation of a product the calling user has, in the order the installer looks for one
static bool MyProduct(const ICHAR* szSquid, CWho3& rWho, INSTALLSTATE& rState)
{
	static const DWORD rgdwContext[3] = { MSIINSTALLCONTEXT_USERMANAGED, MSIINSTALLCONTEXT_USERUNMANAGED, MSIINSTALLCONTEXT_MACHINE };
	for (int i = 0; i < 3; i++)
		if (Who3(0, rgdwContext[i], rWho) == ERROR_SUCCESS && ProductState3(rWho, szSquid, rState))
			return true;
	return false;
}

// an installed product, or one that is only advertised
static UINT RunOnProduct(const ICHAR* szProduct, INSTALLSTATE is, const ICHAR* szCommand)
{
	if (is == INSTALLSTATE_DEFAULT)
		return RunEngine(ireProductCode, szProduct, 0, szCommand, GetStandardUILevel(), iioMustAccessInstallerKey);
	CAPITempBuffer<ICHAR, cchExpectedMaxPath + 1> rgchPackage;
	rgchPackage[0] = 0;
	plEnum pl = plSource;
	UINT ui = GetPackageFullPath(szProduct, rgchPackage, pl, fTrue);
	return ui != ERROR_SUCCESS ? ui : RunEngine(irePackagePath, rgchPackage, IACTIONNAME_ADVERTISE, szCommand, GetStandardUILevel(), (iioEnum)0);
}

static UINT ApplyMultiplePatches(const ICHAR* szPatches, const ICHAR* szProduct, const ICHAR* szProperties)
{
	ICHAR szSquid[cchGUIDPacked + 1];
	if (!szPatches || !*szPatches || (szProduct && !PackCode3(szProduct, szSquid)))
		return ERROR_INVALID_PARAMETER;
	CWho3 whoAsked;
	INSTALLSTATE isAsked;
	if (szProduct && !MyProduct(szSquid, whoAsked, isAsked))
		return ERROR_UNKNOWN_PRODUCT;
	CServices3 piServices;
	if (!piServices)
		return ERROR_INSTALL_FAILURE_3;
	CList3<CCode3> paths, products;
	Codes(szPatches, ';', paths);
	int cPatches = paths.Count();
	if (!cPatches)
		return ERROR_INVALID_PARAMETER;

	MSIPATCHSEQUENCEINFOW* rgInfo = new MSIPATCHSEQUENCEINFOW[cPatches];
	CPatch3* rgPatches = new CPatch3[cPatches];
	UINT ui = rgInfo && rgPatches ? ERROR_SUCCESS : ERROR_OUTOFMEMORY;
	int i = 0;
	CCode3* p;
	for (p = paths.First(); p && ui == ERROR_SUCCESS; p = p->pNext, i++)
	{
		ui = rgPatches[i].Load(*piServices, p->str, false);
		for (CCode3* pTarget = rgPatches[i].m_targets.First(); pTarget && ui == ERROR_SUCCESS; pTarget = pTarget->pNext)
		{
			if (szProduct && !SameText(szProduct, pTarget->str))
				continue;
			CCode3* pKnown = products.First();
			while (pKnown && !SameText(pKnown->str, pTarget->str))
				pKnown = pKnown->pNext;
			if (!pKnown && (pKnown = products.Add()) != 0)
				pKnown->str.Set(pTarget->str);
		}
	}
	bool fFound = false, fRestart = false;
	for (CCode3* pProduct = products.First(); pProduct && ui == ERROR_SUCCESS; pProduct = pProduct->pNext)
	{
		CWho3 who;
		INSTALLSTATE is;
		if (!PackCode3(pProduct->str, szSquid) || !MyProduct(szSquid, who, is))
			continue;
		DWORD cInfo = 0;
		for (i = 0, p = paths.First(); p; p = p->pNext, i++)
			for (CCode3* pTarget = rgPatches[i].m_targets.First(); pTarget; pTarget = pTarget->pNext)
				if (SameText(pTarget->str, pProduct->str))
				{
					rgInfo[cInfo].szPatchData = p->str;
					rgInfo[cInfo++].ePatchDataType = MSIPATCH_DATATYPE_PATCHFILE;
					break;
				}
		ClearInfo(cInfo, rgInfo);
		CText strPackage;
		if (ProductInfo3(who, szSquid, L"LocalPackage", strPackage) == ERROR_SUCCESS && strPackage.Length())
		{
			ui = Sequence(strPackage, &who, szSquid, cInfo, rgInfo);
			if (ui != ERROR_SUCCESS)
				break;
		}
		else
			for (DWORD j = 0; j < cInfo; j++)     // only advertised: no package to compare with, the order given
				rgInfo[j].dwOrder = j;
		// all of them at once, or none
		CText strCommand;
		strCommand.Set(szProperties ? szProperties : L"");
		strCommand.Add(L" " IPROPNAME_PATCH L"=\"");
		bool fAny = false;
		for (DWORD j = 0; j < cInfo; j++)       // the engine finds the order itself
		{
			CAPITempBuffer<ICHAR, cchExpectedMaxPath + 1> rgchPath;
			// Not one that cannot be applied to this product. One that has no place only because another has
			// taken it (no error) is given to the engine with the rest: it is kept with the product as that,
			// with its package, and is applied when the other goes, as by Service Pack 3 (msitest, t1 and t2).
			if (rgInfo[j].dwOrder == (DWORD)-1 && rgInfo[j].uStatus != ERROR_SUCCESS)
				continue;
			if (!ExpandPath(rgInfo[j].szPatchData, rgchPath))
			{
				ui = ERROR_INVALID_PARAMETER;   // (and nothing is in rgchPath)
				break;
			}
			if (fAny)
				strCommand.Add(L";");
			strCommand.Add(rgchPath);
			fAny = true;
		}
		strCommand.Add(L"\"");
		if (!fAny || ui != ERROR_SUCCESS)
			continue;
		fFound = true;
		ui = RunOnProduct(pProduct->str, is, strCommand);
		if (ui == ERROR_SUCCESS_REBOOT_REQUIRED)
			ui = ERROR_SUCCESS, fRestart = true;
	}
	delete[] rgPatches;
	delete[] rgInfo;
	if (ui != ERROR_SUCCESS)
		return ui;
	return !fFound ? ERROR_PATCH_TARGET_NOT_FOUND : fRestart ? ERROR_SUCCESS_REBOOT_REQUIRED : ERROR_SUCCESS;
}

static UINT RemovePatches(const ICHAR* szPatches, const ICHAR* szProduct, DWORD dwUninstallType, const ICHAR* szProperties)
{
	const DWORD dwSinglePatch = 2;       // INSTALLTYPE_SINGLE_INSTANCE is the only way there is
	ICHAR szSquid[cchGUIDPacked + 1];
	if (!szPatches || !*szPatches || !szProduct || !PackCode3(szProduct, szSquid) || dwUninstallType != dwSinglePatch)
		return ERROR_INVALID_PARAMETER;
	CServices3 piServices;
	if (!piServices)
		return ERROR_INSTALL_FAILURE_3;
	CList3<CCode3> patches;
	Codes(szPatches, ';', patches);
	if (!patches.Count())
		return ERROR_INVALID_PARAMETER;
	CText strCommand;
	strCommand.Set(szProperties ? szProperties : L"");
	strCommand.Add(L" " IPROPNAME_MSIPATCHREMOVE L"=\"");
	UINT ui = ERROR_SUCCESS;
	for (CCode3* p = patches.First(); p && ui == ERROR_SUCCESS; p = p->pNext)
	{
		// a patch is named by its code or by its package
		if (!IsCode(p->str))
		{
			CPatch3 patch;
			if ((ui = patch.Load(*piServices, p->str, false)) == ERROR_SUCCESS)
				p->str.Set(patch.m_strCode);
		}
		if (p != patches.First())
			strCommand.Add(L";");
		strCommand.Add(p->str);
	}
	strCommand.Add(L"\"");
	CWho3 who;
	INSTALLSTATE is;
	if (ui != ERROR_SUCCESS)
		;
	else if (!MyProduct(szSquid, who, is))
		ui = ERROR_UNKNOWN_PRODUCT;
	else
		ui = RunOnProduct(szProduct, is, strCommand);
	return ui;
}

// What the package of a patch says about itself and removing it (table MsiPatchMetadata), for the registration.
void PatchMetadata3(IMsiServices& riServices, const ICHAR* szPath, CPatchMetadata3& r)
{
	r.fRemovable = r.fNewer = false;
	r.iType = 0;
	PMsiStorage pStorage(0);
	if (OpenAndValidateMsiStorage(szPath, stPatch, riServices, *&pStorage, false, 0, 0) != ERROR_SUCCESS)
		return;
	PMsiDatabase pDatabase(0);
	PMsiRecord pError(OpenPatchTables(riServices, *pStorage, *&pDatabase));
	if (pError)
		return;
	r.fNewer = HasTable(*pDatabase, L"MsiPatchSequence");
	if (HasTable(*pDatabase, L"MsiPatchMetadata"))
	{
		PMsiView pView(0);
		if ((pError = pDatabase->OpenView(L"SELECT `Property`,`Value` FROM `MsiPatchMetadata` WHERE `Company` IS NULL", ivcFetch, *&pView)) != 0 ||
			(pError = pView->Execute(0)) != 0)
			return;
		PMsiRecord pRow(0);
		while ((pRow = pView->Fetch()) != 0)
		{
			MsiString strName(pRow->GetMsiString(1)), strValue(pRow->GetMsiString(2));
			if (strName.Compare(iscExact, L"AllowRemoval"))
				r.fRemovable = (int)strValue == 1;
			else if (strName.Compare(iscExact, L"DisplayName"))
				r.strDisplayName.Set(strValue);
			else if (strName.Compare(iscExact, L"MoreInfoURL"))
				r.strMoreInfoURL.Set(strValue);
		}
	}
	CPatch3 patch;
	if (patch.Load(riServices, szPath, false) == ERROR_SUCCESS)
	{
		const CTransform3* p = patch.m_transforms.First();
		// PatchType in the registry: 0 small update, 1 minor upgrade, 2 major upgrade
		r.iType = !SameText(p->strProduct, p->strNewProduct) ? 2 : CompareVersions(p->strVersion, p->strNewVersion) ? 1 : 0;
	}
}

//____________________________________________________________________________
//
// the removal of patches, for the engine
//____________________________________________________________________________

bool AppliedPatch3(const ICHAR* szProduct, const ICHAR* szPatch, bool& rfRemovable)
{
	rfRemovable = false;
	ICHAR szProductSquid[cchGUIDPacked + 1], szPatchSquid[cchGUIDPacked + 1], szFound[cchGUIDPacked + 1];
	CWho3 who;
	INSTALLSTATE is;
	if (!szProduct || !PackCode3(szProduct, szProductSquid) || !PackCode3(szPatch, szPatchSquid) || !MyProduct(szProductSquid, who, is))
		return false;
	DWORD dwState;
	for (DWORD i = 0; EnumPatches3(who, szProductSquid, MSIPATCHSTATE_ALL, i, szFound, dwState) == ERROR_SUCCESS; i++)
	{
		if (!SameText(szFound, szPatchSquid))
			continue;
		CText strPath;
		strPath.Set(L"Patches\\");
		strPath.Add(szPatchSquid);
		CKey3 key;
		CText strNewer, strRemovable;
		if (OpenUserData3(who, L"Products", szProductSquid, strPath, key) == ERROR_SUCCESS)
		{
			key.Value(L"MSI3", strNewer);
			key.Value(L"Uninstallable", strRemovable);
		}
		rfRemovable = Number(strNewer) > 0 && Number(strRemovable) > 0;
		return true;
	}
	return false;
}

// Is there a row with this in a column of a table?
static bool HasRow(IMsiServices& riServices, IMsiDatabase& riDatabase, const ICHAR* szTable, const ICHAR* szColumn, const ICHAR* szValue)
{
	if (!HasTable(riDatabase, szTable))
		return false;
	CText strQuery;
	strQuery.Set(L"SELECT `");
	strQuery.Add(szColumn);
	strQuery.Add(L"` FROM `");
	strQuery.Add(szTable);
	strQuery.Add(L"` WHERE `");
	strQuery.Add(szColumn);
	strQuery.Add(L"`=?");
	PMsiRecord pParams(&riServices.CreateRecord(1));
	pParams->SetString(1, szValue);
	PMsiView pView(0);
	PMsiRecord pError(riDatabase.OpenView(strQuery, ivcFetch, *&pView));
	if (pError || (pError = pView->Execute(pParams)) != 0)
		return false;
	PMsiRecord pRow(pView->Fetch());
	return pRow != 0;
}

static bool Execute(IMsiDatabase& riDatabase, const ICHAR* szQuery)
{
	PMsiView pView(0);
	PMsiRecord pError(riDatabase.OpenView(szQuery, ivcModify, *&pView));
	if (!pError)
		pError = pView->Execute(0);
	return pError == 0;
}

// The table of one database made in the other, where that has none, and kept in memory with its temporary rows.
static bool MakeTable(IMsiDatabase& riFrom, IMsiDatabase& riTo, const ICHAR* szTable)
{
	CText strQuery;
	if (!HasTable(riTo, szTable))
	{
		strQuery.Set(L"SELECT * FROM `");
		strQuery.Add(szTable);
		strQuery.Add(L"`");
		PMsiView pView(0);
		PMsiRecord pError(riFrom.OpenView(strQuery, ivcFetch, *&pView));
		if (pError || (pError = pView->Execute(0)) != 0)
			return false;
		PMsiRecord pNames(pView->GetColumnNames()), pTypes(pView->GetColumnTypes()), pKeys(riFrom.GetPrimaryKeys(szTable));
		if (!pNames || !pTypes || !pKeys)
			return false;
		strQuery.Set(L"CREATE TABLE `");
		strQuery.Add(szTable);
		strQuery.Add(L"` (");
		for (int i = 1; i <= pNames->GetFieldCount(); i++)
		{
			MsiString strName(pNames->GetMsiString(i)), strType(pTypes->GetMsiString(i));
			const ICHAR* szType = strType;
			int cch = Number(szType + 1);
			ICHAR szSize[16];
			strQuery.Add(i > 1 ? L", `" : L"`");
			strQuery.Add(strName);
			strQuery.Add(L"`");
			switch (szType[0] | 0x20)
			{
			case 'i': strQuery.Add(cch == 2 ? L" SHORT" : L" LONG"); break;
			case 'v': strQuery.Add(L" OBJECT"); break;
			default:
				if (cch)
				{
					wsprintfW(szSize, L" CHAR(%d)", cch);
					strQuery.Add(szSize);
				}
				else
					strQuery.Add(L" LONGCHAR");
			}
			if (szType[0] >= 'a')
				strQuery.Add(L" NOT NULL");
			if ((szType[0] | 0x20) == 'l')
				strQuery.Add(L" LOCALIZABLE");
		}
		strQuery.Add(L" PRIMARY KEY ");
		for (int k = 1; k <= pKeys->GetFieldCount(); k++)
		{
			strQuery.Add(k > 1 ? L", `" : L"`");
			strQuery.Add(MsiString(pKeys->GetMsiString(k)));
			strQuery.Add(L"`");
		}
		strQuery.Add(L")");
		if (!Execute(riTo, strQuery))
			return false;
	}
	strQuery.Set(L"ALTER TABLE `");
	strQuery.Add(szTable);
	strQuery.Add(L"` HOLD");
	return Execute(riTo, strQuery);
}

// The rows of a table that have a value in a column, copied as temporary ones; those with a key that is there stay out.
// A change of a component's row: for its removal. A file's place on the disks does not count for that.
enum copyEnum { copyAsIs, copyFile, copyComponent, copyEmptyComponent };
static void CopyRows(IMsiServices& riServices, IMsiDatabase& riFrom, IMsiDatabase& riTo, const ICHAR* szTable, const ICHAR* szColumn, const ICHAR* szValue, copyEnum how)
{
	if (!MakeTable(riFrom, riTo, szTable))
		return;
	// the columns that both have
	CText strColumns;
	int cColumns = 0, iSequence = 0, iAttributes = 0, iCondition = 0, iKeyPath = 0;
	PMsiRecord pParams(&riServices.CreateRecord(1));
	pParams->SetString(1, szTable);
	PMsiView pView(0);
	PMsiRecord pError(riFrom.OpenView(L"SELECT `Name` FROM `_Columns` WHERE `Table`=?", ivcFetch, *&pView));
	if (pError || (pError = pView->Execute(pParams)) != 0)
		return;
	PMsiRecord pRow(0);
	while ((pRow = pView->Fetch()) != 0)
	{
		MsiString strName(pRow->GetMsiString(1));
		CText strTest;
		strTest.Set(L"SELECT `");
		strTest.Add(strName);
		strTest.Add(L"` FROM `");
		strTest.Add(szTable);
		strTest.Add(L"`");
		PMsiView pTest(0);
		if ((pError = riTo.OpenView(strTest, ivcFetch, *&pTest)) != 0)
			continue;
		strColumns.Add(cColumns++ ? L",`" : L"`");
		strColumns.Add(strName);
		strColumns.Add(L"`");
		if (SameText(strName, L"Sequence"))   iSequence = cColumns;
		if (SameText(strName, L"Attributes")) iAttributes = cColumns;
		if (SameText(strName, L"Condition"))  iCondition = cColumns;
		if (SameText(strName, L"KeyPath"))    iKeyPath = cColumns;
	}
	if (!cColumns)
		return;
	CText strFrom, strTo;
	strTo.Set(L"SELECT ");
	strTo.Add(strColumns);
	strTo.Add(L" FROM `");
	strTo.Add(szTable);
	strTo.Add(L"`");
	strFrom.Set(strTo);
	strFrom.Add(L" WHERE `");
	strFrom.Add(szColumn);
	strFrom.Add(L"`=?");
	pParams->SetString(1, szValue);
	PMsiView pFrom(0), pTo(0);
	if ((pError = riFrom.OpenView(strFrom, ivcFetch, *&pFrom)) != 0 || (pError = pFrom->Execute(pParams)) != 0 ||
		(pError = riTo.OpenView(strTo, ivcEnum(ivcFetch | ivcModify), *&pTo)) != 0 || (pError = pTo->Execute(0)) != 0)
		return;
	while ((pRow = pFrom->Fetch()) != 0)
	{
		if (how == copyFile && iSequence)
			pRow->SetInteger(iSequence, 1);
		if (how == copyComponent || how == copyEmptyComponent)
		{
			int iBits = iAttributes ? pRow->GetInteger(iAttributes) : 0;
			if (iBits == iMsiNullInteger)
				iBits = 0;
			if (how == copyEmptyComponent)
			{
				iBits &= ~(icaRegistryKeyPath | icaODBCDataSource);
				if (iKeyPath)
					pRow->SetNull(iKeyPath);
			}
			if (iAttributes)
				pRow->SetInteger(iAttributes, iBits | icaTransitive);
			if (iCondition)
				pRow->SetString(iCondition, CONDITION_DROPPED3);
		}
		pError = pTo->Modify(*pRow, irmInsertTemporary);   // refused for a key that is there
	}
}

// a component that another product has too stays on the machine
static bool SharedComponent(const ICHAR* szComponentId, const ICHAR* szProduct)
{
	ICHAR szClient[cchGUID + 1];
	for (DWORD i = 0; szComponentId && *szComponentId && MsiEnumClientsW(szComponentId, i, szClient) == ERROR_SUCCESS; i++)
		if (!SameText(szClient, szProduct))
			return true;
	return false;
}

void KeepAdded3(IMsiServices& riServices, IMsiDatabase& riPackage, IMsiDatabase& riPatched, IMsiDatabase& riNow, const ICHAR* szProduct)
{
	PMsiView pView(0);
	PMsiRecord pError(riPatched.OpenView(L"SELECT `Component`,`ComponentId`,`Directory_` FROM `Component`", ivcFetch, *&pView));
	if (pError || (pError = pView->Execute(0)) != 0)
		return;
	PMsiRecord pRow(0);
	while ((pRow = pView->Fetch()) != 0)
	{
		MsiString strComponent(pRow->GetMsiString(1)), strId(pRow->GetMsiString(2)), strDirectory(pRow->GetMsiString(3));
		if (HasRow(riServices, riPackage, L"Component", L"Component", strComponent) || HasRow(riServices, riNow, L"Component", L"Component", strComponent) ||
			(strId.TextSize() && HasRow(riServices, riNow, L"Component", L"ComponentId", strId)))
			continue;
		bool fShared = SharedComponent(strId, szProduct);
		DEBUGMSG1(TEXT("Component %s came with a patch that is removed"), (const ICHAR*)strComponent);
		CopyRows(riServices, riPatched, riNow, L"Component", L"Component", strComponent, fShared ? copyEmptyComponent : copyComponent);

		// its directory, with those above
		for (int c = 0; c < 64 && strDirectory.TextSize() && !HasRow(riServices, riNow, L"Directory", L"Directory", strDirectory); c++)
		{
			CopyRows(riServices, riPatched, riNow, L"Directory", L"Directory", strDirectory, copyAsIs);
			PMsiRecord pParams(&riServices.CreateRecord(1));
			pParams->SetMsiString(1, *strDirectory);
			PMsiView pParent(0);
			if ((pError = riPatched.OpenView(L"SELECT `Directory_Parent` FROM `Directory` WHERE `Directory`=?", ivcFetch, *&pParent)) != 0 ||
				(pError = pParent->Execute(pParams)) != 0)
				break;
			PMsiRecord pUp(pParent->Fetch());
			if (!pUp)
				break;
			strDirectory = pUp->GetMsiString(1);
		}

		// its features; for one that the patch brought too, an installed one that stays
		PMsiRecord pParams(&riServices.CreateRecord(1));
		pParams->SetMsiString(1, *strComponent);
		PMsiView pFeatures(0);
		if ((pError = riPatched.OpenView(L"SELECT `Feature_` FROM `FeatureComponents` WHERE `Component_`=?", ivcFetch, *&pFeatures)) != 0 ||
			(pError = pFeatures->Execute(pParams)) != 0 || !MakeTable(riPatched, riNow, L"FeatureComponents"))
			continue;
		PMsiView pInsert(0);
		if ((pError = riNow.OpenView(L"SELECT `Feature_`,`Component_` FROM `FeatureComponents`", ivcEnum(ivcFetch | ivcModify), *&pInsert)) != 0 ||
			(pError = pInsert->Execute(0)) != 0)
			continue;
		PMsiRecord pFeature(0);
		while ((pFeature = pFeatures->Fetch()) != 0)
		{
			MsiString strFeature(pFeature->GetMsiString(1));
			if (!HasRow(riServices, riNow, L"Feature", L"Feature", strFeature))
			{
				strFeature = g_MsiStringNull;
				PMsiView pAll(0);
				if ((pError = riNow.OpenView(L"SELECT `Feature` FROM `Feature`", ivcFetch, *&pAll)) != 0 || (pError = pAll->Execute(0)) != 0)
					break;
				PMsiRecord pOne(0);
				while (!strFeature.TextSize() && (pOne = pAll->Fetch()) != 0)
				{
					MsiString strOne(pOne->GetMsiString(1));
					INSTALLSTATE is = MsiQueryFeatureStateW(szProduct, strOne);
					if (is == INSTALLSTATE_LOCAL || is == INSTALLSTATE_SOURCE)
						strFeature = strOne;
				}
				if (!strFeature.TextSize())
					break;
			}
			PMsiRecord pNew(&riServices.CreateRecord(2));
			pNew->SetMsiString(1, *strFeature);
			pNew->SetMsiString(2, *strComponent);
			pError = pInsert->Modify(*pNew, irmInsertTemporary);
		}

		// and everything that belongs to it
		if (fShared)
			continue;
		PMsiView pTables(0);
		if ((pError = riPatched.OpenView(L"SELECT `Table` FROM `_Columns` WHERE `Name`='Component_'", ivcFetch, *&pTables)) != 0 ||
			(pError = pTables->Execute(0)) != 0)
			continue;
		PMsiRecord pTable(0);
		while ((pTable = pTables->Fetch()) != 0)
		{
			MsiString strTable(pTable->GetMsiString(1));
			if (!SameText(strTable, L"FeatureComponents"))
				CopyRows(riServices, riPatched, riNow, strTable, L"Component_", strComponent, SameText(strTable, L"File") ? copyFile : copyAsIs);
		}
	}
}

static bool HasColumn(IMsiServices& riServices, IMsiDatabase& riDatabase, const ICHAR* szTable, const ICHAR* szColumn)
{
	PMsiRecord pParams(&riServices.CreateRecord(2));
	pParams->SetString(1, szTable);
	pParams->SetString(2, szColumn);
	PMsiView pView(0);
	PMsiRecord pError(riDatabase.OpenView(L"SELECT `Name` FROM `_Columns` WHERE `Table`=? AND `Name`=?", ivcFetch, *&pView));
	if (pError || (pError = pView->Execute(pParams)) != 0)
		return false;
	PMsiRecord pRow(pView->Fetch());
	return pRow != 0;
}

// a column of the row with this key; the parts of a key have tabs between them, as in _TransformView
static bool OfRow(IMsiServices& riServices, IMsiDatabase& riDatabase, const ICHAR* szTable, const ICHAR* szColumn, const ICHAR* szKey, CText& rValue)
{
	PMsiRecord pKeys(riDatabase.GetPrimaryKeys(szTable));
	if (!pKeys)
		return false;
	int cKeys = pKeys->GetFieldCount();
	CText strQuery, strWhere;
	strQuery.Set(L"SELECT `");
	strQuery.Add(szColumn);
	strQuery.Add(L"`");
	for (int i = 1; i <= cKeys; i++)
	{
		MsiString strKey(pKeys->GetMsiString(i));
		strQuery.Add(L",`");
		strQuery.Add(strKey);
		strQuery.Add(L"`");
		strWhere.Add(i > 1 ? L" AND `" : L" WHERE `");
		strWhere.Add(strKey);
		strWhere.Add(L"`=?");
	}
	strQuery.Add(L" FROM `");
	strQuery.Add(szTable);
	strQuery.Add(L"`");
	strQuery.Add(strWhere);
	PMsiView pView(0);
	PMsiRecord pError(riDatabase.OpenView(strQuery, ivcFetch, *&pView));
	if (pError)
		return false;
	PMsiRecord pTypes(pView->GetColumnTypes()), pParams(&riServices.CreateRecord(cKeys));
	for (int k = 1; k <= cKeys; k++)
	{
		CText strPart;
		Cut(szKey, '\t', strPart);
		MsiString strType;
		if (pTypes)
			strType = pTypes->GetMsiString(k + 1);
		if ((*(const ICHAR*)strType | 0x20) == 'i')
			pParams->SetInteger(k, (int)MsiString((const ICHAR*)strPart));
		else
			pParams->SetString(k, strPart);
	}
	if ((pError = pView->Execute(pParams)) != 0)
		return false;
	PMsiRecord pRow(pView->Fetch());
	return pRow && rValue.Set(MsiString(pRow->GetMsiString(1))) && rValue.Length();
}

static bool Listed(const CList3<CCode3>& rList, const ICHAR* sz)
{
	CCode3* p = rList.First();
	while (p && lstrcmpW(p->str, sz))
		p = p->pNext;
	return p != 0;
}

static void ListOnce(CList3<CCode3>& rList, const ICHAR* sz)
{
	CCode3* p = Listed(rList, sz) ? 0 : rList.Add();
	if (p)
		p->str.Set(sz);
}

// Every row that a transform adds or changes belongs to a component, by itself or by its file, or says nothing about features.
void PatchedFeatures3(IMsiServices& riServices, IMsiDatabase& riPatched, IMsiStorage& riPatch, const ICHAR* szTransforms, const ICHAR* szProduct,
							 CText& rReinstall, CText& rAdd)
{
	CText strCode;
	// a major upgrade makes another product: nothing of it is installed
	if (Property3(riPatched, L"ProductCode", strCode) != ERROR_SUCCESS || !SameText(strCode, szProduct))
		return;
	CList3<CCode3> components, added, reinstall, add;
	while (*szTransforms)
	{
		CText strTransform;
		Cut(szTransforms, ';', strTransform);
		const ICHAR* szName = strTransform;
		if (*szName == ':')
			szName++;
		if (!*szName)
			continue;
		PMsiStorage pStorage(0);
		PMsiRecord pError(riPatch.OpenStorage(szName, ismReadOnly, *&pStorage));
		const int iIgnore = iteAddExistingRow | iteDelNonExistingRow | iteAddExistingTable | iteDelNonExistingTable | iteUpdNonExistingRow | iteChangeCodePage;
		if (pError || (pError = riPatched.SetTransform(*pStorage, iIgnore | iteViewTransform)) != 0)
		{
			DEBUGMSG1(TEXT("What transform %s changes cannot be seen"), szName);
			continue;
		}
		{
			PMsiView pView(0);
			if ((pError = riPatched.OpenView(L"SELECT `Table`,`Column`,`Row` FROM `_TransformView`", ivcFetch, *&pView)) == 0 && (pError = pView->Execute(0)) == 0)
			{
				CText strLastTable, strLastRow;
				bool fComponent = false, fFile = false;
				PMsiRecord pRow(0);
				while ((pRow = pView->Fetch()) != 0)
				{
					MsiString strTable(pRow->GetMsiString(1)), strColumn(pRow->GetMsiString(2)), strRow(pRow->GetMsiString(3));
					if (!strRow.TextSize())
						continue;
					bool fIsComponent = strTable.Compare(iscExact, L"Component") != fFalse;
					if (fIsComponent && strColumn.Compare(iscExact, L"INSERT"))
						ListOnce(added, strRow);
					bool fSameTable = !lstrcmpW(strLastTable, strTable);
					if (fSameTable && !lstrcmpW(strLastRow, strRow))
						continue;
					strLastRow.Set(strRow);
					if (!fSameTable)
					{
						strLastTable.Set(strTable);
						fComponent = HasColumn(riServices, riPatched, strTable, L"Component_");
						fFile = !fComponent && HasColumn(riServices, riPatched, strTable, L"File_");
					}
					CText strFile, strComponent;
					if (fIsComponent)
						strComponent.Set(strRow);
					else if (fComponent)
						OfRow(riServices, riPatched, strTable, L"Component_", strRow, strComponent);
					else if (fFile && OfRow(riServices, riPatched, strTable, L"File_", strRow, strFile))
						OfRow(riServices, riPatched, L"File", L"Component_", strFile, strComponent);
					if (strComponent.Length())
						ListOnce(components, strComponent);
				}
			}
		}
		Execute(riPatched, L"ALTER TABLE `_TransformView` FREE");
	}
	for (CCode3* p = components.First(); p; p = p->pNext)
	{
		PMsiRecord pParams(&riServices.CreateRecord(1));
		pParams->SetString(1, p->str);
		PMsiView pView(0);
		PMsiRecord pError(riPatched.OpenView(L"SELECT `Feature_` FROM `FeatureComponents` WHERE `Component_`=?", ivcFetch, *&pView));
		if (pError || (pError = pView->Execute(pParams)) != 0)
			return;
		PMsiRecord pRow(0);
		while ((pRow = pView->Fetch()) != 0)
		{
			MsiString strFeature(pRow->GetMsiString(1));
			INSTALLSTATE is = MsiQueryFeatureStateW(szProduct, strFeature);
			if (is == INSTALLSTATE_LOCAL || is == INSTALLSTATE_SOURCE)
				ListOnce(reinstall, strFeature);
			else if (is == INSTALLSTATE_UNKNOWN && Listed(added, p->str))
				ListOnce(add, strFeature);
		}
	}
	for (CCode3* pReinstall = reinstall.First(); pReinstall; pReinstall = pReinstall->pNext)
	{
		if (rReinstall.Length())
			rReinstall.Add(L",");
		rReinstall.Add(pReinstall->str);
	}
	for (CCode3* pAdd = add.First(); pAdd; pAdd = pAdd->pNext)
	{
		if (rAdd.Length())
			rAdd.Add(L",");
		rAdd.Add(pAdd->str);
	}
	DEBUGMSG2(TEXT("The patch is for the installed features '%s' and brings '%s'"), (const ICHAR*)rReinstall, (const ICHAR*)rAdd);
}

//____________________________________________________________________________
//
// the exports
//____________________________________________________________________________

extern "C" UINT __stdcall MsiExtractPatchXMLDataW(LPCWSTR szPatch, DWORD dwReserved, LPWSTR szXml, DWORD* pcchXml)
{
	if (szXml && !pcchXml)
		return ERROR_INVALID_PARAMETER;
	CText strXml;
	UINT ui = ExtractPatchXMLData(szPatch, dwReserved, strXml);
	return ui == ERROR_SUCCESS ? Copy3(strXml, szXml, pcchXml) : ui;
}
extern "C" UINT __stdcall MsiExtractPatchXMLDataA(LPCSTR szPatch, DWORD dwReserved, LPSTR szXml, DWORD* pcchXml)
{
	if (szXml && !pcchXml)
		return ERROR_INVALID_PARAMETER;
	CText strXml;
	UINT ui = ExtractPatchXMLData(CWideArg(szPatch), dwReserved, strXml);
	return ui == ERROR_SUCCESS ? Copy3(strXml, szXml, pcchXml) : ui;
}

// the descriptions of patches of an ANSI caller; the answers go back into his
class CWideInfo
{
public:
	CWideInfo(DWORD c, MSIPATCHSEQUENCEINFOA* rg) : m_c((int)c > 0 && rg ? c : 0), m_rgAnsi(rg), m_rgInfo(0), m_rgText(0)
	{
		if (!m_c || !m_services)
			return;
		m_rgInfo = new MSIPATCHSEQUENCEINFOW[m_c];
		m_rgText = new CText[m_c];
		for (DWORD i = 0; i < m_c && m_rgInfo && m_rgText; i++)
		{
			CWideArg arg(rg[i].szPatchData);
			m_rgText[i].Set(arg ? (const ICHAR*)arg : L"");
			m_rgInfo[i].szPatchData = arg ? (const ICHAR*)m_rgText[i] : 0;
			m_rgInfo[i].ePatchDataType = rg[i].ePatchDataType;
			// (what the caller has there goes back to him unchanged when nothing is worked out, in a custom action)
			m_rgInfo[i].dwOrder = rg[i].dwOrder;
			m_rgInfo[i].uStatus = rg[i].uStatus;
		}
	}
	~CWideInfo()
	{
		for (DWORD i = 0; i < m_c && m_rgInfo && m_rgText; i++)
			m_rgAnsi[i].dwOrder = m_rgInfo[i].dwOrder, m_rgAnsi[i].uStatus = m_rgInfo[i].uStatus;
		delete[] m_rgText;
		delete[] m_rgInfo;
	}
	operator MSIPATCHSEQUENCEINFOW*() const { return m_rgInfo; }
private:
	CServices3             m_services;       // first: the arrays below live in its memory
	DWORD                  m_c;
	MSIPATCHSEQUENCEINFOA* m_rgAnsi;
	MSIPATCHSEQUENCEINFOW* m_rgInfo;
	CText*                 m_rgText;
};

extern "C" UINT __stdcall MsiDetermineApplicablePatchesW(LPCWSTR szPackage, DWORD cInfo, MSIPATCHSEQUENCEINFOW* rgInfo)
{
	return DetermineApplicablePatches(szPackage, cInfo, rgInfo);
}
extern "C" UINT __stdcall MsiDetermineApplicablePatchesA(LPCSTR szPackage, DWORD cInfo, MSIPATCHSEQUENCEINFOA* rgInfo)
{
	return DetermineApplicablePatches(CWideArg(szPackage), cInfo, CWideInfo(cInfo, rgInfo));
}

extern "C" UINT __stdcall MsiDeterminePatchSequenceW(LPCWSTR szProduct, LPCWSTR szSid, DWORD dwContext, DWORD cInfo, MSIPATCHSEQUENCEINFOW* rgInfo)
{
	return DeterminePatchSequence(szProduct, szSid, dwContext, cInfo, rgInfo);
}
extern "C" UINT __stdcall MsiDeterminePatchSequenceA(LPCSTR szProduct, LPCSTR szSid, DWORD dwContext, DWORD cInfo, MSIPATCHSEQUENCEINFOA* rgInfo)
{
	return DeterminePatchSequence(CWideArg(szProduct), CWideArg(szSid), dwContext, cInfo, CWideInfo(cInfo, rgInfo));
}

extern "C" UINT __stdcall MsiApplyMultiplePatchesW(LPCWSTR szPatches, LPCWSTR szProduct, LPCWSTR szProperties)
{
	return ApplyMultiplePatches(szPatches, szProduct, szProperties);
}
extern "C" UINT __stdcall MsiApplyMultiplePatchesA(LPCSTR szPatches, LPCSTR szProduct, LPCSTR szProperties)
{
	return ApplyMultiplePatches(CWideArg(szPatches), CWideArg(szProduct), CWideArg(szProperties));
}

extern "C" UINT __stdcall MsiRemovePatchesW(LPCWSTR szPatches, LPCWSTR szProduct, DWORD dwUninstallType, LPCWSTR szProperties)
{
	return RemovePatches(szPatches, szProduct, dwUninstallType, szProperties);
}
extern "C" UINT __stdcall MsiRemovePatchesA(LPCSTR szPatches, LPCSTR szProduct, DWORD dwUninstallType, LPCSTR szProperties)
{
	return RemovePatches(CWideArg(szPatches), CWideArg(szProduct), dwUninstallType, CWideArg(szProperties));
}
