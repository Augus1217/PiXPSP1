/*
 * msitest.c: the functions Windows Installer has from 3.0 on. It makes its own packages and patches (tables, transforms,
 * no cabinet), installs, patches, asks and removes; a line for each answer. The same program on a real XP SP3 and on
 * the port, to compare the two lists (diff). No C run-time.   msitest.exe DIRECTORY > list
 */
#include <windows.h>
#pragma function(memset)
void *__cdecl memset(void *p, int c, size_t n) { char volatile *b = p; while (n--) *b++ = (char)c; return p; }
#pragma function(memcpy)
void *__cdecl memcpy(void *p, const void *q, size_t n) { char volatile *b = p; const char *c = q; while (n--) *b++ = *c++; return p; }
typedef INT_PTR A;
static HANDLE g_out; static HMODULE g_msi; static WCHAR g_dir[300]; static int g_dirn;

static void out(const char *b, DWORD n) { WriteFile(g_out, b, n, &n, NULL); }
static void say(const char *f, ...)
{
    static char b[4096]; DWORD n; va_list a; char *p, d[300], *q;
    va_start(a, f); n = wvsprintfA(b, f, a); va_end(a);
    WideCharToMultiByte(CP_ACP, 0, g_dir, -1, d, 300, NULL, NULL);
    for (p = b, q = b; *p;) {
        if (g_dirn && CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, p, min(g_dirn, lstrlenA(p)), d, g_dirn) == CSTR_EQUAL) { out(q, (DWORD)(p - q)); out("<DIR>", 5); p += g_dirn; q = p; }
        else p++;
    }
    out(q, (DWORD)(p - q)); out("\r\n", 2);
}
static FARPROC m(const char *n) { FARPROC p = GetProcAddress(g_msi, n); if (!p) { say("%s: not there", n); say("end"); ExitProcess(1); } return p; }
#define c1(n,a) ((UINT)((A (WINAPI *)(A))m(n))((A)(a)))
#define c2(n,a,b) ((UINT)((A (WINAPI *)(A,A))m(n))((A)(a),(A)(b)))
#define c3(n,a,b,c) ((UINT)((A (WINAPI *)(A,A,A))m(n))((A)(a),(A)(b),(A)(c)))
#define c4(n,a,b,c,d) ((UINT)((A (WINAPI *)(A,A,A,A))m(n))((A)(a),(A)(b),(A)(c),(A)(d)))
#define c5(n,a,b,c,d,e) ((UINT)((A (WINAPI *)(A,A,A,A,A))m(n))((A)(a),(A)(b),(A)(c),(A)(d),(A)(e)))
#define c6(n,a,b,c,d,e,f) ((UINT)((A (WINAPI *)(A,A,A,A,A,A))m(n))((A)(a),(A)(b),(A)(c),(A)(d),(A)(e),(A)(f)))
#define c7(n,a,b,c,d,e,f,g) ((UINT)((A (WINAPI *)(A,A,A,A,A,A,A))m(n))((A)(a),(A)(b),(A)(c),(A)(d),(A)(e),(A)(f),(A)(g)))
#define c8(n,a,b,c,d,e,f,g,h) ((UINT)((A (WINAPI *)(A,A,A,A,A,A,A,A))m(n))((A)(a),(A)(b),(A)(c),(A)(d),(A)(e),(A)(f),(A)(g),(A)(h)))
#define c10(n,a,b,c,d,e,f,g,h,i,j) ((UINT)((A (WINAPI *)(A,A,A,A,A,A,A,A,A,A))m(n))((A)(a),(A)(b),(A)(c),(A)(d),(A)(e),(A)(f),(A)(g),(A)(h),(A)(i),(A)(j)))
#define c11(n,a,b,c,d,e,f,g,h,i,j,k) ((UINT)((A (WINAPI *)(A,A,A,A,A,A,A,A,A,A,A))m(n))((A)(a),(A)(b),(A)(c),(A)(d),(A)(e),(A)(f),(A)(g),(A)(h),(A)(i),(A)(j),(A)(k)))
typedef ULONG MH;

#define PC1 L"{A0000001-1111-4111-8111-000000000001}"
#define PC2 L"{A0000002-1111-4111-8111-000000000002}"
#define PC3 L"{A0000003-1111-4111-8111-000000000003}"       /* a second product that the patches t1 and t2 are for too */
#define PC4 L"{A0000004-1111-4111-8111-000000000004}"       /* advertised to the user alone, never installed */
#define PCX L"{A0000009-1111-4111-8111-000000000009}"
#define PT1 L"{D00000A1-1111-4111-8111-0000000000A1}"
#define PT2 L"{D00000A2-1111-4111-8111-0000000000A2}"
#define UC1 L"{B0000001-1111-4111-8111-000000000001}"
#define CA  L"{C000000A-1111-4111-8111-00000000000A}"
#define CB  L"{C000000B-1111-4111-8111-00000000000B}"
#define CC  L"{C000000C-1111-4111-8111-00000000000C}"
#define P(n) L"{D000000" L#n L"-1111-4111-8111-00000000000" L#n L"}"

static WCHAR *path(WCHAR *b, const WCHAR *f) { wsprintfW(b, L"%s\\%s", g_dir, f); return b; }
static UINT g_bad;
static void sql(MH db, const WCHAR *f, ...)
{
    WCHAR b[1025]; va_list a; MH v = 0; UINT u;
    va_start(a, f); wvsprintfW(b, f, a); va_end(a);
    if ((u = c3("MsiDatabaseOpenViewW", db, b, &v)) != 0 || (u = c2("MsiViewExecute", v, 0)) != 0) { g_bad++; say("sql %u: %S", u, b); }
    if (v) { c1("MsiViewClose", v); c1("MsiCloseHandle", v); }
}
static void sums(MH db, int id, const WCHAR *s) { MH h = 0; UINT u = c4("MsiGetSummaryInformationW", db, 0, 20, &h);
    if (!u) u = c6("MsiSummaryInfoSetPropertyW", h, id, 30, 0, 0, s); if (!u) u = c1("MsiSummaryInfoPersist", h); if (u) say("summary %d: %u", id, u); c1("MsiCloseHandle", h); }
static void sumi(MH db, int id, int i) { MH h = 0; UINT u = c4("MsiGetSummaryInformationW", db, 0, 20, &h);
    if (!u) u = c6("MsiSummaryInfoSetPropertyW", h, id, 3, i, 0, 0); if (!u) u = c1("MsiSummaryInfoPersist", h); if (u) say("summary %d: %u", id, u); c1("MsiCloseHandle", h); }

/* a package; what: 0 the product, else what a patch adds to it: 'A' value and component B, 'B' value, 'C' component C, 'D' ... */
static MH package(const WCHAR *file, const WCHAR *product, const WCHAR *version, int what)
{
    static const struct { const WCHAR *a; int n; } seq[] = { { L"CostInitialize", 800 }, { L"FileCost", 900 }, { L"CostFinalize", 1000 }, { L"InstallValidate", 1400 },
        { L"InstallInitialize", 1500 }, { L"ProcessComponents", 1600 }, { L"UnpublishFeatures", 1800 }, { L"RemoveRegistryValues", 2600 }, { L"RemoveFiles", 3500 }, { L"InstallFiles", 4000 },
        { L"WriteRegistryValues", 5000 }, { L"RegisterProduct", 6100 }, { L"PublishFeatures", 6300 }, { L"PublishProduct", 6400 }, { L"InstallFinalize", 6600 } };
    WCHAR p[400]; MH db = 0; int i; UINT u = c3("MsiOpenDatabaseW", path(p, file), 3, &db);
    if (u) { say("create %S: %u", file, u); return 0; }
    sql(db, L"CREATE TABLE `Property` (`Property` CHAR(72) NOT NULL, `Value` LONGCHAR NOT NULL LOCALIZABLE PRIMARY KEY `Property`)");
    sql(db, L"CREATE TABLE `Directory` (`Directory` CHAR(72) NOT NULL, `Directory_Parent` CHAR(72), `DefaultDir` CHAR(255) NOT NULL LOCALIZABLE PRIMARY KEY `Directory`)");
    sql(db, L"CREATE TABLE `Component` (`Component` CHAR(72) NOT NULL, `ComponentId` CHAR(38), `Directory_` CHAR(72) NOT NULL, `Attributes` SHORT NOT NULL, `Condition` CHAR(255), `KeyPath` CHAR(72) PRIMARY KEY `Component`)");
    sql(db, L"CREATE TABLE `Feature` (`Feature` CHAR(38) NOT NULL, `Feature_Parent` CHAR(38), `Title` CHAR(64) LOCALIZABLE, `Description` CHAR(255) LOCALIZABLE, `Display` SHORT, `Level` SHORT NOT NULL, `Directory_` CHAR(72), `Attributes` SHORT NOT NULL PRIMARY KEY `Feature`)");
    sql(db, L"CREATE TABLE `FeatureComponents` (`Feature_` CHAR(38) NOT NULL, `Component_` CHAR(72) NOT NULL PRIMARY KEY `Feature_`, `Component_`)");
    sql(db, L"CREATE TABLE `File` (`File` CHAR(72) NOT NULL, `Component_` CHAR(72) NOT NULL, `FileName` CHAR(255) NOT NULL LOCALIZABLE, `FileSize` LONG NOT NULL, `Version` CHAR(72), `Language` CHAR(20), `Attributes` SHORT, `Sequence` SHORT NOT NULL PRIMARY KEY `File`)");
    sql(db, L"CREATE TABLE `Media` (`DiskId` SHORT NOT NULL, `LastSequence` SHORT NOT NULL, `DiskPrompt` CHAR(64) LOCALIZABLE, `Cabinet` CHAR(255), `VolumeLabel` CHAR(32), `Source` CHAR(72) PRIMARY KEY `DiskId`)");
    sql(db, L"CREATE TABLE `Registry` (`Registry` CHAR(72) NOT NULL, `Root` SHORT NOT NULL, `Key` CHAR(255) NOT NULL LOCALIZABLE, `Name` CHAR(255) LOCALIZABLE, `Value` LONGCHAR LOCALIZABLE, `Component_` CHAR(72) NOT NULL PRIMARY KEY `Registry`)");
    sql(db, L"CREATE TABLE `InstallExecuteSequence` (`Action` CHAR(72) NOT NULL, `Condition` CHAR(255), `Sequence` SHORT PRIMARY KEY `Action`)");
    for (i = 0; i < sizeof(seq) / sizeof(seq[0]); i++) sql(db, L"INSERT INTO `InstallExecuteSequence` (`Action`,`Sequence`) VALUES ('%s',%d)", seq[i].a, seq[i].n);
#define PR(n, v) sql(db, L"INSERT INTO `Property` (`Property`,`Value`) VALUES ('%s','%s')", n, v)
    PR(L"ProductCode", product); PR(L"ProductVersion", version); PR(L"UpgradeCode", UC1); PR(L"ProductLanguage", L"1033"); PR(L"ProductName", L"PiXP test"); PR(L"Manufacturer", L"PiXP");
    if (what != 'U') PR(L"ALLUSERS", L"1");
    else {      /* what advertising runs */
        static const struct { const WCHAR *a; int n; } adv[] = { { L"CostInitialize", 800 }, { L"CostFinalize", 1000 }, { L"InstallValidate", 1400 }, { L"InstallInitialize", 1500 },
            { L"PublishFeatures", 6300 }, { L"PublishProduct", 6400 }, { L"InstallFinalize", 6600 } };
        sql(db, L"CREATE TABLE `AdvtExecuteSequence` (`Action` CHAR(72) NOT NULL, `Condition` CHAR(255), `Sequence` SHORT PRIMARY KEY `Action`)");
        for (i = 0; i < sizeof(adv) / sizeof(adv[0]); i++) sql(db, L"INSERT INTO `AdvtExecuteSequence` (`Action`,`Sequence`) VALUES ('%s',%d)", adv[i].a, adv[i].n);
    }
    PR(L"ARPCONTACT", L"nobody"); PR(L"ARPHELPLINK", L"http://localhost/help"); PR(L"DiskPrompt", L"Disk [1]");
    sql(db, L"INSERT INTO `Directory` (`Directory`,`DefaultDir`) VALUES ('TARGETDIR','SourceDir')");
    sql(db, L"INSERT INTO `Directory` (`Directory`,`Directory_Parent`,`DefaultDir`) VALUES ('WindowsFolder','TARGETDIR','.')");
    sql(db, L"INSERT INTO `Directory` (`Directory`,`Directory_Parent`,`DefaultDir`) VALUES ('INSTALLDIR','WindowsFolder','msitest:.')");
    sql(db, L"INSERT INTO `Feature` (`Feature`,`Title`,`Display`,`Level`,`Attributes`) VALUES ('Main','Main',1,1,0)");
    sql(db, L"INSERT INTO `Feature` (`Feature`,`Title`,`Display`,`Level`,`Attributes`) VALUES ('Extra','Extra',2,100,0)");
    sql(db, L"INSERT INTO `Component` (`Component`,`ComponentId`,`Directory_`,`Attributes`,`KeyPath`) VALUES ('CompA','" CA L"','INSTALLDIR',0,'a.txt')");
    sql(db, L"INSERT INTO `FeatureComponents` (`Feature_`,`Component_`) VALUES ('Main','CompA')");
    sql(db, L"INSERT INTO `File` (`File`,`Component_`,`FileName`,`FileSize`,`Attributes`,`Sequence`) VALUES ('a.txt','CompA','a.txt',5,0,1)");
    sql(db, L"INSERT INTO `Media` (`DiskId`,`LastSequence`,`DiskPrompt`,`VolumeLabel`) VALUES (1,10,'1','PIXPDISK')");
    sql(db, L"INSERT INTO `Registry` (`Registry`,`Root`,`Key`,`Name`,`Value`,`Component_`) VALUES ('r1',2,'Software\\PiXPMsiTest','v','%s','CompA')",
        what == 'A' ? L"small A" : what == 'B' ? L"small B" : version);
    sql(db, L"INSERT INTO `Registry` (`Registry`,`Root`,`Key`,`Name`,`Value`,`Component_`) VALUES ('r2',2,'Software\\PiXPMsiTest','w','%s','CompA')", what == 'C' ? L"small C" : L"first");
    if (what == 'A' || what == 'B') {
        sql(db, L"INSERT INTO `Component` (`Component`,`ComponentId`,`Directory_`,`Attributes`,`KeyPath`) VALUES ('CompB','" CB L"','INSTALLDIR',0,'b.txt')");
        sql(db, L"INSERT INTO `FeatureComponents` (`Feature_`,`Component_`) VALUES ('Main','CompB')");
        sql(db, L"INSERT INTO `File` (`File`,`Component_`,`FileName`,`FileSize`,`Attributes`,`Sequence`) VALUES ('b.txt','CompB','b.txt',5,0,2)");
        sql(db, L"INSERT INTO `Registry` (`Registry`,`Root`,`Key`,`Name`,`Value`,`Component_`) VALUES ('r3',2,'Software\\PiXPMsiTest\\B','b','there','CompB')");
    }
    if (what == 'C') {
        sql(db, L"INSERT INTO `Component` (`Component`,`ComponentId`,`Directory_`,`Attributes`,`KeyPath`) VALUES ('CompC','" CC L"','INSTALLDIR',4,'r4')");
        sql(db, L"INSERT INTO `FeatureComponents` (`Feature_`,`Component_`) VALUES ('Main','CompC')");
        sql(db, L"INSERT INTO `Registry` (`Registry`,`Root`,`Key`,`Name`,`Value`,`Component_`) VALUES ('r4',2,'Software\\PiXPMsiTest\\C','c','there','CompC')");
    }
    sums(db, 2, L"Installation Database"); sums(db, 3, L"PiXP test"); sums(db, 4, L"PiXP"); sums(db, 7, L"Intel;1033");
    wsprintfW(p, L"{E%07X-1111-4111-8111-%012X}", what * 256 + (version[0] - '0') * 16 + (version[2] - '0'), (product[8] - '0')); sums(db, 9, p);
    sumi(db, 14, 110); sumi(db, 15, 0);
    if ((u = c1("MsiDatabaseCommit", db)) != 0) say("commit %S: %u", file, u);
    return db;
}

typedef struct { const WCHAR *name, *code, *obsolete, *from, *fromver, *to, *tover; int what; const WCHAR *family, *seq; int attr, removable, meta; int validate; const WCHAR *also; } PATCH;
/* validation: language 1, product 2, version 0x10 major.minor.update 0x20, equal 0x100 -- ANY: base <=: 0x80; upgrade code 0x800 */
static const PATCH g_p[] = {
    { L"s1.msp", P(1), L"",   PC1, L"1.0.0", PC1, L"1.0.0", 'A', L"FamA", L"1.0.0", 0, 1, 1, 0x922 },
    { L"s2.msp", P(2), L"",   PC1, L"1.0.0", PC1, L"1.0.0", 'B', L"FamA", L"2.0",   1, 1, 1, 0x922 },
    { L"s3.msp", P(3), L"",   PC1, L"1.0.0", PC1, L"1.0.0", 'C', L"FamB", L"1.0.0", 0, 0, 1, 0x922 },
    { L"s4.msp", P(4), P(3),  PC1, L"1.0.0", PC1, L"1.0.0", 'C', NULL,    NULL,     0, 0, 0, 0x922 },
    { L"m5.msp", P(5), L"",   PC1, L"1.0.0", PC1, L"1.1.0", 0,   L"FamA", L"3.0.0", 1, 1, 1, 0x922 },
    { L"j6.msp", P(6), L"",   PC1, L"1.0.0", PC2, L"2.0.0", 0,   L"FamA", L"4.0.0", 0, 0, 1, 0x922 },
    { L"s7.msp", P(7), L"",   PC1, L"1.1.0", PC1, L"1.1.0", 'A', L"FamA", L"3.1.0", 0, 1, 1, 0x922 },
    { L"n8.msp", P(8), L"",   PCX, L"1.0.0", PCX, L"1.0.0", 'C', L"FamX", L"1.0.0", 0, 1, 1, 0x922 },
    { L"s9.msp", P(9), L"",   PC1, L"1.0.0", PC1, L"1.0.0", 'C', L"FamB", L"0.9",   0, 1, 1, 0x822 },
    /* for two products, the second takes the place of the first: what one product does to a patch the other keeps */
    { L"t1.msp", PT1,  L"",   PC1, L"1.0.0", PC1, L"1.0.0", 'A', L"FamT", L"1.0.0", 0, 1, 1, 0x922, PC3 },
    { L"t2.msp", PT2,  L"",   PC1, L"1.0.0", PC1, L"1.0.0", 'B', L"FamT", L"2.0",   1, 1, 1, 0x922, PC3 },
};
#define NP (sizeof(g_p) / sizeof(g_p[0]))

static void storage(MH db, const WCHAR *name, const WCHAR *file)
{
    MH v = 0, r = c1("MsiCreateRecord", 2); UINT u;
    c3("MsiRecordSetStringW", r, 1, name);
    if ((u = c3("MsiRecordSetStreamW", r, 2, file)) || (u = c3("MsiDatabaseOpenViewW", db, L"INSERT INTO `_Storages` (`Name`,`Data`) VALUES (?,?)", &v)) || (u = c2("MsiViewExecute", v, r))) say("storage %S: %u", name, u);
    c1("MsiCloseHandle", v); c1("MsiCloseHandle", r);
}
static void patch(const PATCH *q)
{
    WCHAR p[400], t[400], t2[400], b[200]; MH o, n, n2, db = 0; UINT u;
    o = package(L"old.tmp", q->from, q->fromver, 0); n = package(L"new.tmp", q->to, q->tover, q->what); n2 = package(L"new2.tmp", q->to, q->tover, q->what);
    sql(n2, L"CREATE TABLE `PatchPackage` (`PatchId` CHAR(38) NOT NULL, `Media_` SHORT NOT NULL PRIMARY KEY `PatchId`)");
    sql(n2, L"INSERT INTO `PatchPackage` (`PatchId`,`Media_`) VALUES ('%s',%d)", q->code, 100 + (int)(q - g_p));
    sql(n2, L"INSERT INTO `Media` (`DiskId`,`LastSequence`,`VolumeLabel`) VALUES (%d,%d,'PATCH')", 100 + (int)(q - g_p), 100 + (int)(q - g_p));
    c1("MsiDatabaseCommit", n2);
    path(t, L"t1.mst"); path(t2, L"t2.mst"); DeleteFileW(t); DeleteFileW(t2);
    if ((u = c5("MsiDatabaseGenerateTransformW", n, o, t, 0, 0)) || (u = c5("MsiCreateTransformSummaryInfoW", n, o, t, 0, q->validate))) say("transform %S: %u", q->name, u);
    if ((u = c5("MsiDatabaseGenerateTransformW", n2, n, t2, 0, 0)) || (u = c5("MsiCreateTransformSummaryInfoW", n2, n, t2, 0x1f, 0))) say("transform 2 %S: %u", q->name, u);
    if ((u = c3("MsiOpenDatabaseW", path(p, q->name), 35, &db)) != 0) { say("create %S: %u", q->name, u); return; }
    if (q->family) {
        sql(db, L"CREATE TABLE `MsiPatchSequence` (`PatchFamily` CHAR(72) NOT NULL, `ProductCode` CHAR(38), `Sequence` CHAR(72) NOT NULL, `Attributes` LONG PRIMARY KEY `PatchFamily`, `ProductCode`)");
        sql(db, L"INSERT INTO `MsiPatchSequence` (`PatchFamily`,`Sequence`,`Attributes`) VALUES ('%s','%s',%d)", q->family, q->seq, q->attr);
    }
    if (q->meta) {
        sql(db, L"CREATE TABLE `MsiPatchMetadata` (`Company` CHAR(72), `Property` CHAR(72) NOT NULL, `Value` LONGCHAR NOT NULL LOCALIZABLE PRIMARY KEY `Company`, `Property`)");
        sql(db, L"INSERT INTO `MsiPatchMetadata` (`Property`,`Value`) VALUES ('AllowRemoval','%d')", q->removable);
        sql(db, L"INSERT INTO `MsiPatchMetadata` (`Property`,`Value`) VALUES ('DisplayName','PiXP patch %s')", q->name);
        sql(db, L"INSERT INTO `MsiPatchMetadata` (`Property`,`Value`) VALUES ('MoreInfoURL','http://localhost/%s')", q->name);
        sql(db, L"INSERT INTO `MsiPatchMetadata` (`Property`,`Value`) VALUES ('ManufacturerName','PiXP')");
        sql(db, L"INSERT INTO `MsiPatchMetadata` (`Property`,`Value`) VALUES ('Classification','Update')");
    }
    storage(db, L"T1", t); storage(db, L"#T1", t2);
    wsprintfW(b, L"%s%s", q->code, q->obsolete); sums(db, 9, b); sums(db, 2, L"Patch"); sums(db, 3, L"PiXP patch"); sums(db, 7, q->from); sums(db, 8, L":T1;:#T1"); sumi(db, 15, q->family ? 4 : 1);
    c1("MsiCloseHandle", o); c1("MsiCloseHandle", n); c1("MsiCloseHandle", n2);
    if (q->also) {      /* the same for the second product, as a second pair of transforms */
        o = package(L"old.tmp", q->also, q->fromver, 0); n = package(L"new.tmp", q->also, q->tover, q->what); n2 = package(L"new2.tmp", q->also, q->tover, q->what);
        sql(n2, L"CREATE TABLE `PatchPackage` (`PatchId` CHAR(38) NOT NULL, `Media_` SHORT NOT NULL PRIMARY KEY `PatchId`)");
        sql(n2, L"INSERT INTO `PatchPackage` (`PatchId`,`Media_`) VALUES ('%s',%d)", q->code, 100 + (int)(q - g_p));
        sql(n2, L"INSERT INTO `Media` (`DiskId`,`LastSequence`,`VolumeLabel`) VALUES (%d,%d,'PATCH')", 100 + (int)(q - g_p), 100 + (int)(q - g_p));
        c1("MsiDatabaseCommit", n2);
        path(t, L"t3.mst"); path(t2, L"t4.mst"); DeleteFileW(t); DeleteFileW(t2);
        if ((u = c5("MsiDatabaseGenerateTransformW", n, o, t, 0, 0)) || (u = c5("MsiCreateTransformSummaryInfoW", n, o, t, 0, q->validate))) say("transform 3 %S: %u", q->name, u);
        if ((u = c5("MsiDatabaseGenerateTransformW", n2, n, t2, 0, 0)) || (u = c5("MsiCreateTransformSummaryInfoW", n2, n, t2, 0x1f, 0))) say("transform 4 %S: %u", q->name, u);
        storage(db, L"T2", t); storage(db, L"#T2", t2);
        wsprintfW(b, L"%s;%s", q->from, q->also); sums(db, 7, b); sums(db, 8, L":T1;:#T1;:T2;:#T2");
        c1("MsiCloseHandle", o); c1("MsiCloseHandle", n); c1("MsiCloseHandle", n2);
    }
    if ((u = c1("MsiDatabaseCommit", db)) != 0) say("commit %S: %u", q->name, u);
    c1("MsiCloseHandle", db);
}

typedef struct { const WCHAR *data; DWORD type, order; UINT status; } SEQ;
static void order(const char *what, UINT u, SEQ *s, int n)
{
    char b[400]; int i, k = 0;
    for (i = 0; i < n; i++) { const WCHAR *w = s[i].data + lstrlenW(s[i].data); while (w > s[i].data && w[-1] != '\\' && s[i].type != 2) w--; k += wsprintfA(b + k, " %S=%d/%u", s[i].type == 2 ? L"xml" : w, s[i].order, s[i].status); }
    b[k] = 0; say("%s: %u%s", what, u, b);
}
static WCHAR g_xml[NP][6000], g_names[NP][400];
static void sequences(int installed)
{
    static const char *const list[] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "01", "10", "012", "210", "23", "32", "83", "38", "45", "04", "40", "46", "64", "046", "056", "0145", "654", "0123456", "876543210", "00", "07", "0823" };
    int i, k, t; SEQ s[12]; WCHAR p[400]; char what[100]; UINT u;
    for (t = 0; t < 3; t += 2) for (i = 0; i < sizeof(list) / sizeof(list[0]); i++) {
        for (k = 0; list[i][k]; k++) { s[k].data = t ? g_xml[list[i][k] - '0'] : g_names[list[i][k] - '0']; s[k].type = t; s[k].order = 77; s[k].status = 77; }
        wsprintfA(what, "%s %s%s", installed ? "sequence" : "applicable", list[i], t ? " xml" : "");
        u = installed ? c5("MsiDeterminePatchSequenceW", PC1, 0, 4, k, s) : c3("MsiDetermineApplicablePatchesW", path(p, L"base.msi"), k, s);
        order(what, u, s, k);
    }
}
static void ask(const char *f, UINT u, const WCHAR *w, DWORD n) { say("%s: %u [%S] %u", f, u, u ? L"" : w, n); }

static void reg(const char *key, const char *name)
{
    HKEY h; char b[200]; DWORD n = sizeof(b), t; LONG l = RegOpenKeyExA(HKEY_LOCAL_MACHINE, key, 0, KEY_READ | 0x200, &h);
    b[0] = 0; if (!l) { l = RegQueryValueExA(h, name, NULL, &t, (BYTE *)b, &n); RegCloseKey(h); }
    say("  %s %s: %s", key, name, l ? "not there" : b);
}
static void state(const char *when)
{
    static const WCHAR *const pi[] = { L"LocalPackage", L"Transforms", L"State", L"Uninstallable", L"DisplayName", L"MoreInfoURL", L"InstallDate", L"LUAEnabled", L"PatchType", L"nothing" };
    WCHAR w[400], pc[40], tp[40], sid[100]; DWORD i, n, c; UINT u; int k;
    say("-- %s", when);
    reg("Software\\PiXPMsiTest", "v"); reg("Software\\PiXPMsiTest", "w"); reg("Software\\PiXPMsiTest\\B", "b"); reg("Software\\PiXPMsiTest\\C", "c");
    GetWindowsDirectoryW(w, 300); lstrcatW(w, L"\\msitest\\a.txt"); say("  a.txt %d", GetFileAttributesW(w) != (DWORD)-1);
    GetWindowsDirectoryW(w, 300); lstrcatW(w, L"\\msitest\\b.txt"); say("  b.txt %d", GetFileAttributesW(w) != (DWORD)-1);
    say("  product %d %d", c1("MsiQueryProductStateW", PC1), c1("MsiQueryProductStateW", PC2));
    for (i = 0; i < 12; i++) {
        n = 100; pc[0] = tp[0] = sid[0] = 0; c = 0;
        u = c10("MsiEnumPatchesExW", PC1, 0, 4, 15, i, pc, tp, &c, sid, &n); say("  patch %u: %u %S %S %u [%S]", i, u, pc, tp, c, sid); if (u) break;
        for (k = 0; k < 10; k++) { n = 400; w[0] = 0; u = c7("MsiGetPatchInfoExW", pc, tp, 0, 4, pi[k], w, &n); say("    %S: %u [%S]", pi[k], u, u ? L"" : (k == 0 || k == 6) ? (w[0] ? L"some" : L"") : w); }
    }
}
/* a patch that was removed, or whose product was: nothing is known of it any more */
static void gone(const char *when, const WCHAR *code)
{
    static const WCHAR *const pi[] = { L"State", L"DisplayName", L"Uninstallable", L"PatchType" };
    WCHAR w[400]; DWORD n; UINT u; int k;
    for (k = 0; k < 4; k++) { n = 400; w[0] = 0; u = c7("MsiGetPatchInfoExW", code, PC1, 0, 4, pi[k], w, &n); say("%s, %S of the patch: %u [%S]", when, pi[k], u, u ? L"" : w); }
}
/* the patches of one product, and whether the package of each is known and there */
static void shared(const char *when, const WCHAR *product)
{
    WCHAR w[400], pc[40], tp[40], sid[100]; DWORD i, n, c; UINT u;
    say("-- %s: product %d", when, c1("MsiQueryProductStateW", product));
    for (i = 0; i < 6; i++) {
        n = 100; pc[0] = tp[0] = sid[0] = 0; c = 0;
        u = c10("MsiEnumPatchesExW", product, 0, 4, 15, i, pc, tp, &c, sid, &n); say("  patch %u: %u %S %u", i, u, pc, c); if (u) break;
        n = 400; w[0] = 0; u = c7("MsiGetPatchInfoExW", pc, product, 0, 4, L"LocalPackage", w, &n); say("    package: %u, file %d", u, !u && w[0] && GetFileAttributesW(w) != (DWORD)-1);
        n = 400; w[0] = 0; u = c7("MsiGetPatchInfoExW", pc, product, 0, 4, L"State", w, &n); say("    State: %u [%S]", u, u ? L"" : w);
    }
}
/* a product of the user that is advertised and no more: is it among those of everyone? */
static void advertised(void)
{
    static const struct { const WCHAR *sid; DWORD ctx; const char *what; } q[] = { { 0, 7, "mine, any context" }, { 0, 2, "mine, unmanaged" }, { 0, 4, "mine, machine" },
        { L"S-1-1-0", 7, "everyone, any context" }, { L"S-1-1-0", 2, "everyone, unmanaged" }, { L"S-1-1-0", 1, "everyone, managed" } };
    WCHAR p[400], pc[40], sid[100], mine[100], key[300]; DWORD i, n, x; UINT u; int k, found; HKEY h; MH db;
    db = package(L"adv.msi", PC4, L"1.0.0", 'U'); c1("MsiCloseHandle", db);
    u = c4("MsiAdvertiseProductW", path(p, L"adv.msi"), 1, 0, 0); say("advertise to the user: %u, state %d", u, c1("MsiQueryProductStateW", PC4));
    mine[0] = 0;
    for (k = 0; k < sizeof(q) / sizeof(q[0]); k++) {
        found = 0; x = 77; sid[0] = 0;
        for (i = 0; i < 500; i++) {
            n = 100; pc[0] = 0; u = c8("MsiEnumProductsExW", 0, q[k].sid, q[k].ctx, i, pc, &x, sid, &n); if (u) break;
            if (!lstrcmpiW(pc, PC4)) { found = 1; if (sid[0] && !mine[0]) lstrcpyW(mine, sid); break; }
        }
        say("  %s: %s, context %u, a user named %d, the same user %d; ended with %u", q[k].what, found ? "there" : "not there", found ? x : 0, found && sid[0] != 0, found && mine[0] && !lstrcmpiW(sid, mine), found ? 0 : u);
    }
    n = 100; x = 77; sid[0] = 0; u = c8("MsiEnumProductsExW", PC4, L"S-1-1-0", 7, 0, pc, &x, sid, &n); say("  asked for by its code, everyone: %u, context %u, a user named %d", u, u ? 0 : x, !u && sid[0] != 0);
    /* (what the answers may hang on: whether this user has installed anything of his own before) */
    wsprintfW(key, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Installer\\UserData\\%s", mine);
    k = mine[0] && !RegOpenKeyExW(HKEY_LOCAL_MACHINE, key, 0, KEY_READ | 0x100, &h); if (k) RegCloseKey(h);
    say("  the user has a key of installed products: %d", k);
    /* (and the product one in it: {A0000004-1111-4111-8111-000000000004} as the Installer writes a code) */
    lstrcatW(key, L"\\Products\\4000000A111111141811000000000040");
    k = mine[0] && !RegOpenKeyExW(HKEY_LOCAL_MACHINE, key, 0, KEY_READ | 0x100, &h); if (k) RegCloseKey(h);
    say("  the advertised product has a key there: %d", k);
    if (!RegOpenKeyExW(HKEY_LOCAL_MACHINE, key, 0, KEY_READ | 0x100, &h)) {     /* what is in it, two levels */
        HKEY h2; WCHAR nm[100], nm2[100]; DWORD j;
        for (i = 0; i < 8; i++) { n = 100; if (RegEnumKeyExW(h, i, nm, &n, 0, 0, 0, 0)) break; say("    key %S", nm);
            if (!RegOpenKeyExW(h, nm, 0, KEY_READ | 0x100, &h2)) {
                for (j = 0; j < 6; j++) { n = 100; if (RegEnumValueW(h2, j, nm2, &n, 0, 0, 0, 0)) break; say("      value %S", nm2); }
                for (j = 0; j < 6; j++) { n = 100; if (RegEnumKeyExW(h2, j, nm2, &n, 0, 0, 0, 0)) break; say("      key %S", nm2); }
                RegCloseKey(h2); } }
        RegCloseKey(h);
    }
    u = c3("MsiConfigureProductW", PC4, 0, 2); say("take the advertisement away: %u, state %d", u, c1("MsiQueryProductStateW", PC4));
}
static void feature(void)
{
    int s = 77; UINT u = c5("MsiQueryFeatureStateExW", PC1, 0, 4, L"Main", &s); say("feature Main: %u %d", u, s);
    s = 77; u = c5("MsiQueryFeatureStateExW", PC1, 0, 4, L"Extra", &s); say("feature Extra: %u %d", u, s);
    s = 77; u = c5("MsiQueryFeatureStateExW", PC1, 0, 4, L"None", &s); say("feature None: %u %d", u, s);
    s = 77; u = c5("MsiQueryFeatureStateExW", PCX, 0, 4, L"Main", &s); say("feature, no product: %u %d", u, s);
    s = 77; u = c5("MsiQueryFeatureStateExW", PC1, 0, 3, L"Main", &s); say("feature, context 3: %u %d", u, s);
    s = 77; u = c5("MsiQueryComponentStateW", PC1, 0, 4, CA, &s); say("component A: %u %d", u, s);
    s = 77; u = c5("MsiQueryComponentStateW", PC1, 0, 4, CB, &s); say("component B: %u %d", u, s);
    s = 77; u = c5("MsiQueryComponentStateW", PC1, 0, 4, CC, &s); say("component C: %u %d", u, s);
    s = 77; u = c5("MsiQueryComponentStateW", PCX, 0, 4, CA, &s); say("component, no product: %u %d", u, s);
}
static void product(void)
{
    static const WCHAR *const pr[] = { L"ProductName", L"InstalledProductName", L"VersionString", L"Version", L"VersionMajor", L"VersionMinor", L"ProductState", L"State", L"Language", L"PackageCode", L"PackageName", L"InstallSource",
        L"InstallLocation", L"InstallDate", L"LocalPackage", L"Publisher", L"HelpLink", L"RegOwner", L"ProductID", L"AssignmentType", L"Transforms", L"InstanceType", L"AuthorizedLUAApp", L"LastUsedSource", L"LastUsedType", L"MediaPackagePath", L"DiskPrompt", L"Contact", L"x" };
    int i; WCHAR w[400]; char c[400]; DWORD n; UINT u; WCHAR sid[100]; DWORD x; WCHAR pc[40];
    for (i = 0; i < sizeof(pr) / sizeof(pr[0]); i++) {
        BOOL var = i == 13 || i == 14 || i == 17;
        n = 400; w[0] = 0; u = c6("MsiGetProductInfoExW", PC1, 0, 4, pr[i], w, &n); say("info %S: %u [%S] %u", pr[i], u, u ? L"" : var ? (w[0] ? L"some" : L"") : w, var ? 0 : i == 11 ? 1 : n);
    }
    n = 3; u = c6("MsiGetProductInfoExW", PC1, 0, 4, L"ProductName", w, &n); say("info, small buffer: %u %u", u, n);
    n = 0; u = c6("MsiGetProductInfoExW", PC1, 0, 4, L"ProductName", 0, &n); say("info, no buffer: %u %u", u, n);
    n = 400; u = c6("MsiGetProductInfoExA", "{A0000001-1111-4111-8111-000000000001}", 0, 4, "ProductName", c, &n); say("info A: %u [%s] %u", u, u ? "" : c, n);
    u = c6("MsiGetProductInfoExW", PC1, 0, 2, L"ProductName", w, 0); say("info, unmanaged: %u", u);
    u = c6("MsiGetProductInfoExW", PC1, L"S-1-5-18", 4, L"ProductName", w, 0); say("info, system: %u", u);
    u = c6("MsiGetProductInfoExW", PC1, L"junk", 2, L"ProductName", w, 0); say("info, junk user: %u", u);
    u = c6("MsiGetProductInfoExW", L"junk", 0, 4, L"ProductName", w, 0); say("info, junk product: %u", u);
    n = 100; u = c8("MsiEnumProductsExW", PC1, 0, 7, 0, pc, &x, sid, &n); say("enum one: %u %S %u [%S] %u", u, pc, x, sid, n);
    n = 100; u = c8("MsiEnumProductsExW", PC1, 0, 7, 1, pc, &x, sid, &n); say("enum one, 1: %u", u);
    n = 100; u = c8("MsiEnumProductsExW", PCX, 0, 7, 0, pc, &x, sid, &n); say("enum none: %u", u);
    n = 100; u = c8("MsiEnumProductsExW", PC1, 0, 8, 0, pc, &x, sid, &n); say("enum context 8: %u", u);
    n = 100; u = c8("MsiEnumProductsExW", PC1, 0, 7, 5, pc, &x, sid, &n); say("enum from 5: %u", u);
    n = 100; u = c8("MsiEnumProductsExW", PC1, L"S-1-1-0", 7, 0, pc, &x, sid, &n); say("enum everyone: %u %u [%S]", u, x, sid);
}
static void sources(const WCHAR *code, DWORD o)
{
    static const WCHAR *const pr[] = { L"MediaPackagePath", L"DiskPrompt", L"LastUsedSource", L"LastUsedType", L"PackageName", L"x" };
    WCHAR w[400], v[400]; DWORD n, n2, i, id; UINT u; int k;
    say("-- sources %S", code);
#define LIST(t) say(" after %s", t); for (k = 0; k < 2; k++) for (i = 0; i < 9; i++) { n = 400; u = c7("MsiSourceListEnumSourcesW", code, 0, 4, (k ? 2 : 1) | o, i, w, &n); if (u) { say("  %s %u: %u", k ? "url" : "net", i, u); break; } say("  %s %u: [%S] %u", k ? "url" : "net", i, w, k ? n : 0); }
    LIST("start")
    u = c6("MsiSourceListAddSourceExW", code, 0, 4, 1 | o, 0, 0); say("add null: %u", u);
    u = c6("MsiSourceListAddSourceExW", code, 0, 4, 1 | o, L"C:\\one", 0); say("add one: %u", u);
    u = c6("MsiSourceListAddSourceExW", code, 0, 4, 1 | o, L"C:\\two\\", 1); say("add two at 1: %u", u);
    u = c6("MsiSourceListAddSourceExW", code, 0, 4, 1 | o, L"C:\\three", 2); say("add three at 2: %u", u);
    u = c6("MsiSourceListAddSourceExW", code, 0, 4, 1 | o, L"C:\\far", 50); say("add far at 50: %u", u);
    u = c6("MsiSourceListAddSourceExW", code, 0, 4, 1 | o, L"C:\\ONE", 1); say("move one to 1: %u", u);
    u = c6("MsiSourceListAddSourceExW", code, 0, 4, 2 | o, L"http://localhost/x", 0); say("add url: %u", u);
    u = c6("MsiSourceListAddSourceExW", code, 0, 4, 4 | o, L"x", 0); say("add media: %u", u);
    LIST("add")
    u = c5("MsiSourceListClearSourceW", code, 0, 4, 1 | o, L"C:\\two"); say("clear two: %u", u);
    u = c5("MsiSourceListClearSourceW", code, 0, 4, 1 | o, L"C:\\nothing"); say("clear nothing: %u", u);
    LIST("clear")
    u = c7("MsiSourceListAddMediaDiskW", code, 0, 4, o, 7, L"LABEL7", L"prompt 7"); say("media 7: %u", u);
    u = c7("MsiSourceListAddMediaDiskW", code, 0, 4, o, 3, L"LABEL3", 0); say("media 3: %u", u);
    u = c7("MsiSourceListAddMediaDiskW", code, 0, 4, o, 7, 0, L"other 7"); say("media 7 again: %u", u);
    u = c7("MsiSourceListAddMediaDiskW", code, 0, 4, o, 8, L"", L"x"); say("media, empty label: %u", u);
#define DISKS for (i = 0; i < 9; i++) { n = n2 = 400; id = 0; w[0] = v[0] = 0; u = c10("MsiSourceListEnumMediaDisksW", code, 0, 4, o, i, &id, w, &n, v, &n2); say("  disk %u: %u %u [%S] %u [%S] %u", i, u, id, w, u ? 0 : n, v, u ? 0 : n2); if (u) break; }
    DISKS
    u = c5("MsiSourceListClearMediaDiskW", code, 0, 4, o, 3); say("clear media 3: %u", u);
    u = c5("MsiSourceListClearMediaDiskW", code, 0, 4, o, 33); say("clear media 33: %u", u);
    DISKS
    for (i = 0; i < 6; i++) { n = 400; w[0] = 0; u = c7("MsiSourceListGetInfoW", code, 0, 4, o, pr[i], w, &n); say("get %S: %u [%S]", pr[i], u, u ? L"" : w); }
    u = c6("MsiSourceListSetInfoW", code, 0, 4, o, L"MediaPackagePath", L"\\sub"); say("set path: %u", u);
    u = c6("MsiSourceListSetInfoW", code, 0, 4, o, L"DiskPrompt", L"Give me [1]"); say("set prompt: %u", u);
    u = c6("MsiSourceListSetInfoW", code, 0, 4, 1 | o, L"LastUsedSource", L"C:\\last"); say("set last: %u", u);
    u = c6("MsiSourceListSetInfoW", code, 0, 4, o, L"LastUsedSource", L"C:\\last"); say("set last, no kind: %u", u);
    u = c6("MsiSourceListSetInfoW", code, 0, 4, o, L"PackageName", L"new.msi"); say("set package: %u", u);
    u = c6("MsiSourceListSetInfoW", code, 0, 4, o, L"x", L"y"); say("set x: %u", u);
    for (i = 0; i < 6; i++) { n = 400; w[0] = 0; u = c7("MsiSourceListGetInfoW", code, 0, 4, o, pr[i], w, &n); say("get %S: %u [%S]", pr[i], u, u ? L"" : w); }
    LIST("set")
    u = c4("MsiSourceListForceResolutionExW", code, 0, 4, o); say("force: %u", u);
    n = 400; w[0] = 0; u = c7("MsiSourceListGetInfoW", code, 0, 4, o, L"LastUsedSource", w, &n); say("last then: %u [%S]", u, w);
    u = c4("MsiSourceListClearAllExW", code, 0, 4, 1 | o); say("clear all: %u", u);
    LIST("clear all")
    /* all disks gone: and what of the prompt and the path, which are in the same key? */
    u = c4("MsiSourceListClearAllExW", code, 0, 4, 4 | o); say("clear all media: %u", u);
    DISKS
    for (i = 0; i < 2; i++) { n = 400; w[0] = 0; u = c7("MsiSourceListGetInfoW", code, 0, 4, o, pr[i], w, &n); say("get %S, no media: %u [%S]", pr[i], u, u ? L"" : w); }
    u = c6("MsiSourceListSetInfoW", code, 0, 4, o, L"MediaPackagePath", L"\\sub"); say("set path again: %u", u);
    u = c6("MsiSourceListSetInfoW", code, 0, 4, o, L"DiskPrompt", L"Give me [1]"); say("set prompt again: %u", u);
    u = c6("MsiSourceListAddSourceExW", code, 0, 4, 1 | o, g_dir, 0); say("add the source: %u", u);
    if (!o) { u = c6("MsiSourceListSetInfoW", code, 0, 4, o, L"PackageName", L"base.msi"); say("set package back: %u", u); }
}
static int g_ui[32]; static INT WINAPI handler(void *ctx, UINT type, MH rec) { g_ui[type >> 24 & 31]++; return 0; }
static LONG WINAPI ended(EXCEPTION_POINTERS *e) { say("exception %08X", e->ExceptionRecord->ExceptionCode); say("end"); ExitProcess(1); return 0; }
static void text(const WCHAR *f) { WCHAR p[400]; DWORD n; HANDLE h = CreateFileW(path(p, f), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); WriteFile(h, "text\n", 5, &n, NULL); CloseHandle(h); }

void __cdecl start(void)
{
    WCHAR p[400], q[1400], *a = GetCommandLineW(); int i; UINT u; DWORD n; void *old = 0; MH db; HANDLE h;
    g_out = GetStdHandle(STD_OUTPUT_HANDLE); SetUnhandledExceptionFilter(ended);
    while (*a && *a != ' ') a++; while (*a == ' ') a++;
    lstrcpynW(g_dir, a, 200); for (i = lstrlenW(g_dir); i && g_dir[i - 1] == ' ';) g_dir[--i] = 0;
    CreateDirectoryW(g_dir, NULL); g_msi = LoadLibraryA("msi.dll");
    c2("MsiSetInternalUI", 2, 0); c3("MsiEnableLogW", 0x3fff, path(p, L"log.txt"), 0);
    c3("MsiConfigureProductW", PC1, 0, 2); c3("MsiConfigureProductW", PC3, 0, 2); c3("MsiConfigureProductW", PC4, 0, 2);   /* left by a run that ended early */
    text(L"a.txt"); text(L"b.txt");
    db = package(L"base.msi", PC1, L"1.0.0", 0); c1("MsiCloseHandle", db);
    for (i = 0; i < NP; i++) { patch(&g_p[i]); path(g_names[i], g_p[i].name); }
    g_dirn = lstrlenW(g_dir); say("made, %u errors", g_bad);
    u = c4("MsiExtractPatchXMLDataW", 0, 0, 0, &n); say("xml of nothing: %u", u);
    u = c4("MsiExtractPatchXMLDataW", path(p, L"a.txt"), 0, 0, &n); say("xml of a text: %u", u);
    u = c4("MsiExtractPatchXMLDataW", path(p, L"none.msp"), 0, 0, &n); say("xml of no file: %u", u);
    u = c4("MsiExtractPatchXMLDataW", path(p, L"base.msi"), 0, 0, &n); say("xml of a package: %u", u);
    for (i = 0; i < NP; i++) {
        n = 0; u = c4("MsiExtractPatchXMLDataW", g_names[i], 0, 0, &n); say("xml %S size: %u %u", g_p[i].name, u, n);
        n = 10; u = c4("MsiExtractPatchXMLDataW", g_names[i], 0, q, &n); say("xml small: %u %u", u, n);
        n = 6000; g_xml[i][0] = 0; u = c4("MsiExtractPatchXMLDataW", g_names[i], 0, g_xml[i], &n); say("xml: %u %u", u, n);
        { static char b[6000]; WideCharToMultiByte(CP_ACP, 0, g_xml[i], -1, b, 6000, 0, 0); out(b, lstrlenA(b)); out("|\r\n", 3); }
    }
    sequences(0);
    { SEQ s[2]; s[0].data = path(p, L"none.msp"); s[0].type = 0; order("no file", c3("MsiDetermineApplicablePatchesW", path(q, L"base.msi"), 1, s), s, 1);
      s[0].data = path(p, L"a.txt"); s[0].type = 0; s[1].data = g_names[0]; s[1].type = 0; order("text and s1", c3("MsiDetermineApplicablePatchesW", path(q, L"base.msi"), 2, s), s, 2);
      s[0].data = L"<junk"; s[0].type = 2; order("junk xml", c3("MsiDetermineApplicablePatchesW", path(q, L"base.msi"), 1, s), s, 1);
      s[0].data = g_names[0]; s[0].type = 5; order("type 5", c3("MsiDetermineApplicablePatchesW", path(q, L"base.msi"), 1, s), s, 1);
      say("none: %u", c3("MsiDetermineApplicablePatchesW", path(q, L"base.msi"), 0, s)); say("no package: %u", c3("MsiDetermineApplicablePatchesW", path(q, L"none.msi"), 1, s));
      say("not installed: %u", c5("MsiDeterminePatchSequenceW", PC1, 0, 4, 1, s)); }
    say("remove, not installed: %u", c4("MsiRemovePatchesW", P(1), PC1, 2, 0));
    say("apply, not installed: %u", c3("MsiApplyMultiplePatchesW", g_names[0], PC1, 0));
    u = c4("MsiSetExternalUIRecord", handler, 0x3fffff, 0, &old); say("record handler: %u %d", u, old != 0);
    u = c2("MsiInstallProductW", path(p, L"base.msi"), 0); say("install: %u", u);
    u = c4("MsiSetExternalUIRecord", 0, 0, 0, &old); say("record handler off: %u %d", u, old == (void *)handler);
    for (i = 0; i < 32; i++) if (g_ui[i]) say("  messages of kind %d", i);
    state("installed"); feature(); product(); sequences(1);
    say("sequence S-1-5-18: %u", c5("MsiDeterminePatchSequenceW", PC1, L"S-1-5-18", 4, 1, 0));
    say("sequence context 7: %u", c5("MsiDeterminePatchSequenceW", PC1, 0, 7, 1, 0));
    say("apply nothing: %u", c3("MsiApplyMultiplePatchesW", 0, PC1, 0)); say("apply empty: %u", c3("MsiApplyMultiplePatchesW", L"", PC1, 0));
    say("apply not applicable: %u", c3("MsiApplyMultiplePatchesW", g_names[7], PC1, 0));
    wsprintfW(q, L"%s;%s", g_names[2], g_names[0]); u = c3("MsiApplyMultiplePatchesW", q, PC1, 0); say("apply s3;s1: %u", u); state("s3 and s1"); feature(); sequences(1);
    say("remove unknown: %u", c4("MsiRemovePatchesW", P(8), PC1, 2, 0)); say("remove junk: %u", c4("MsiRemovePatchesW", L"junk", PC1, 2, 0)); say("remove type 0: %u", c4("MsiRemovePatchesW", P(1), PC1, 0, 0));
    say("remove nothing: %u", c4("MsiRemovePatchesW", 0, PC1, 2, 0)); say("remove from all: %u", c4("MsiRemovePatchesW", P(1), 0, 2, 0));
    say("remove s3: %u", c4("MsiRemovePatchesW", P(3), PC1, 2, 0)); state("s3 stays");
    say("remove s1: %u", c4("MsiRemovePatchesW", P(1), PC1, 2, 0)); state("s1 removed"); gone("s1 removed", P(1)); feature();
    u = c3("MsiApplyMultiplePatchesW", g_names[1], 0, 0); say("apply s2, any product: %u", u); state("s2 and s3");
    say("remove s2 by file: %u", c4("MsiRemovePatchesW", g_names[1], PC1, 2, L"REBOOT=R")); state("s2 removed");
    sources(PC1, 0); u = c4("MsiApplyPatchW", g_names[0], 0, 0, L"REINSTALL=ALL REINSTALLMODE=omus"); say("apply s1 the old way: %u", u); state("s1 again");
    sources(P(1), 0x40000000);
    wsprintfW(q, L"%s;%s", g_names[4], g_names[6]); u = c3("MsiApplyMultiplePatchesW", q, PC1, 0); say("apply m5;s7: %u", u); state("m5 and s7"); sequences(1);
    say("remove m5: %u", c4("MsiRemovePatchesW", P(5), PC1, 2, 0)); state("m5 removed");
    say("uninstall: %u", c3("MsiConfigureProductW", PC1, 0, 2)); state("uninstalled"); gone("uninstalled", P(5));
    /* two products with the same two patches, of which the second has taken the place of the first on both: when one
       product goes, the other still has the package of the patch it only keeps, and gets that patch back */
    db = package(L"other.msi", PC3, L"1.0.0", 0); c1("MsiCloseHandle", db);
    u = c2("MsiInstallProductW", path(p, L"base.msi"), 0); say("install again: %u", u);
    u = c2("MsiInstallProductW", path(p, L"other.msi"), 0); say("install the other: %u", u);
    wsprintfW(q, L"%s;%s", g_names[9], g_names[10]); u = c3("MsiApplyMultiplePatchesW", q, 0, 0); say("apply t1;t2 to both: %u", u);
    shared("both patched, the first", PC1); shared("both patched, the other", PC3);
    say("uninstall the first: %u", c3("MsiConfigureProductW", PC1, 0, 2)); shared("the first gone, the other", PC3);
    { SEQ s[1]; s[0].data = g_names[10]; s[0].type = 0; s[0].order = 77; s[0].status = 77; order("sequence of the other", c5("MsiDeterminePatchSequenceW", PC3, 0, 4, 1, s), s, 1); }
    say("remove t2 from the other: %u", c4("MsiRemovePatchesW", PT2, PC3, 2, 0)); shared("t2 removed from the other", PC3);
    say("uninstall the other: %u", c3("MsiConfigureProductW", PC3, 0, 2)); shared("the other gone", PC3);
    advertised();
    say("end"); ExitProcess(0);
}
