/*
 * sp3test.c: what the functions Windows XP has from Service Pack 2 and 3 answer, a line each, the same program on a
 * real XP SP3 and on the port, so that the two lists can be compared (diff). Each function is looked for by name; one
 * that is not there says so. What differs by machine or by run (a cookie, a count of processors) is not printed as it
 * is but by what must hold of it. No C run-time.
 *     sp3test.exe [k][n][s][w][u][z][i][a] > list   the parts: kernel32, ntdll, shlwapi, ws2_32, urlmon, urlmon with its question,
 *                                             iphlpapi, advapi32 with msvcrt; none: all but the question
 */
#include <windows.h>

typedef LONG NTSTATUS;
#pragma function(memset)
void *__cdecl memset(void *p, int c, size_t n) { char volatile *b = p; while (n--) *b++ = (char)c; return p; }
static HANDLE g_out;

static void say(const char *f, ...)
{
    char b[1200]; DWORD n; va_list a;
    va_start(a, f); n = wvsprintfA(b, f, a); va_end(a);
    b[n++] = '\r'; b[n++] = '\n';
    WriteFile(g_out, b, n, &n, NULL);
}

static void *fn(const char *dll, const char *name)
{
    HMODULE h = LoadLibraryA(dll); void *p = h ? (void *)GetProcAddress(h, name) : NULL;
    if (!p) say("%s %s: not there", dll, name);
    return p;
}

/* ---- kernel32 ---- */

typedef struct { ULONG_PTR Mask; ULONG Rel; union { BYTE Flags; DWORD Node; struct { BYTE Level, Assoc; WORD Line; DWORD Size; DWORD Type; } Cache; ULONGLONG R[2]; } u; } SLPI;

static void kernel(void)
{
    static const char *const enc[4][2] = { { "EncodePointer", "DecodePointer" }, { "EncodeSystemPointer", "DecodeSystemPointer" },
        { "DecodePointer", "EncodePointer" }, { "DecodeSystemPointer", "EncodeSystemPointer" } };
    int i; DWORD len, e, n, fl; BOOL ok, perm; SLPI *b;
    BOOL (WINAPI *glpi)(void *, DWORD *); int (WINAPI *gsys)(void); BOOL (WINAPI *setp)(DWORD); BOOL (WINAPI *getp)(HANDLE, DWORD *, BOOL *);

    for (i = 0; i < 4; i++) {
        void *(WINAPI *a)(void *) = fn("kernel32.dll", enc[i][0]); void *(WINAPI *d)(void *) = fn("kernel32.dll", enc[i][1]); void *p = (void *)(ULONG_PTR)0x12345678, *q;
        if (!a || !d) continue;
        q = a(p);
        say("%s: changed %d, back %d, same again %d, of 0 is not 0 %d, high half kept %d", enc[i][0], q != p, d(q) == p, a(p) == q, a(NULL) != NULL,
            sizeof(void *) == 4 || !((ULONGLONG)(ULONG_PTR)q >> 32));
    }
    if ((glpi = fn("kernel32.dll", "GetLogicalProcessorInformation")) != NULL) {
        SYSTEM_INFO si; int core = 0, numa = 0, cache = 0, pkg = 0, other = 0, order = 1, last = 0; ULONG_PTR all = 0, m;
        SetLastError(0); ok = glpi(NULL, NULL); say("GetLogicalProcessorInformation(0, 0): %d, error %u", ok, GetLastError());
        len = 0; SetLastError(0); ok = glpi(NULL, &len); e = GetLastError();
        say("GetLogicalProcessorInformation(0, 0 bytes): %d, error %u, length asked for is whole records %d, some %d", ok, e, len % sizeof(SLPI) == 0, len != 0);
        n = len; b = HeapAlloc(GetProcessHeap(), 0, len + 64); len = n - 1; SetLastError(0); ok = glpi(b, &len);
        say("one byte less: %d, error %u, same length %d", ok, GetLastError(), len == n);
        len = n + 8; ok = glpi(b, &len); say("8 more than enough: %d, same length %d, record size %u", ok, len == n, (UINT)sizeof(SLPI));
        GetSystemInfo(&si);
        for (i = 0; i < (int)(n / sizeof(SLPI)); i++) {
            m = b[i].Mask;
            switch (b[i].Rel) { case 0: core++; all |= m; break; case 1: numa++; break; case 2: cache++; if (b[i].u.Cache.Line < 16 || b[i].u.Cache.Level < 1 || b[i].u.Cache.Level > 4 || !b[i].u.Cache.Size) order = 0; break; case 3: pkg++; break; default: other++; }
            if (!m || (m & ~si.dwActiveProcessorMask)) order = 0;
            last = b[i].Rel;
        }
        say("records: cores cover all processors %d, NUMA nodes %d, packages not none %d, unknown %d, last is the node %d, fields good %d", all == si.dwActiveProcessorMask, numa, pkg > 0, other, last == 1, order);
        len = n; SetLastError(0); ok = glpi((void *)8, &len); say("a bad buffer: %d, error %u", ok, GetLastError());
    }
    gsys = fn("kernel32.dll", "GetSystemDEPPolicy"); getp = fn("kernel32.dll", "GetProcessDEPPolicy"); setp = fn("kernel32.dll", "SetProcessDEPPolicy");
    if (gsys) say("GetSystemDEPPolicy: %d", gsys());
    if (getp && setp) {
#define GET(w) do { fl = 77; perm = 77; SetLastError(0); ok = getp(GetCurrentProcess(), &fl, &perm); say("  %s: get %d, flags %u, permanent %u, error %u", w, ok, fl, perm, ok ? 0 : GetLastError()); } while (0)
#define SET(v) do { SetLastError(0); ok = setp(v); say("SetProcessDEPPolicy(%u): %d, error %u", v, ok, ok ? 0 : GetLastError()); GET("then"); } while (0)
        GET("at start");
        fl = 77; perm = 77; SetLastError(0); ok = getp(NULL, &fl, &perm); say("  of no process: %d, error %u", ok, ok ? 0 : GetLastError());
        SET(4); SET(2); SET(0); SET(3); SET(0); SET(1);
    }
}

/* ---- ntdll ---- */

static void addr(void)
{
    static const char *const v4[] = { "1.2.3.4", "1.2.3.4:80", "1.2.3.4:0x50", "1.2.3.4:010", "1.2.3.4:65536", "1.2.3.4:", "1.2.3", "0x7f.1", "1.2.3.4 ", "", "255.255.255.255:65535", "1.2.3.4:8a", "010.1.1.1" };
    static const char *const v6[] = { "::1", "[::1]:80", "::1%5", "[fe80::1%12]:0x1F90", "fe80::1%", "[::1", "::1]", "[::1]:", "[::1]:65536", "::ffff:1.2.3.4", "1:2:3:4:5:6:7:8", "::1%4294967296", "::1%4294967295", "[::1]x", "" };
    NTSTATUS (NTAPI *s4a)(const char *, BOOLEAN, void *, USHORT *) = fn("ntdll.dll", "RtlIpv4StringToAddressExA");
    NTSTATUS (NTAPI *s4w)(const WCHAR *, BOOLEAN, void *, USHORT *) = fn("ntdll.dll", "RtlIpv4StringToAddressExW");
    NTSTATUS (NTAPI *a4a)(const void *, USHORT, char *, ULONG *) = fn("ntdll.dll", "RtlIpv4AddressToStringExA");
    NTSTATUS (NTAPI *a4w)(const void *, USHORT, WCHAR *, ULONG *) = fn("ntdll.dll", "RtlIpv4AddressToStringExW");
    NTSTATUS (NTAPI *s6a)(const char *, void *, ULONG *, USHORT *) = fn("ntdll.dll", "RtlIpv6StringToAddressExA");
    NTSTATUS (NTAPI *s6w)(const WCHAR *, void *, ULONG *, USHORT *) = fn("ntdll.dll", "RtlIpv6StringToAddressExW");
    NTSTATUS (NTAPI *a6a)(const void *, ULONG, USHORT, char *, ULONG *) = fn("ntdll.dll", "RtlIpv6AddressToStringExA");
    NTSTATUS (NTAPI *a6w)(const void *, ULONG, USHORT, WCHAR *, ULONG *) = fn("ntdll.dll", "RtlIpv6AddressToStringExW");
    int i, k; BYTE a[16]; USHORT p; ULONG sc, n; WCHAR w[100]; char o[100]; NTSTATUS st;

    for (i = 0; s4a && s4w && i < sizeof(v4) / sizeof(v4[0]); i++) for (k = 0; k < 4; k++) {
        ZeroMemory(a, 16); p = 0x7777; MultiByteToWideChar(CP_ACP, 0, v4[i], -1, w, 100);
        st = k & 2 ? s4w(w, (BOOLEAN)(k & 1), a, &p) : s4a(v4[i], (BOOLEAN)(k & 1), a, &p);
        say("Ipv4StringToAddressEx%c('%s', strict %d): %08X", k & 2 ? 'W' : 'A', v4[i], k & 1, st);
        if (st >= 0) say("   %u.%u.%u.%u port %04X", a[0], a[1], a[2], a[3], p);
    }
    for (i = 0; s6a && s6w && i < sizeof(v6) / sizeof(v6[0]); i++) for (k = 0; k < 2; k++) {
        ZeroMemory(a, 16); p = 0x7777; sc = 0x55; MultiByteToWideChar(CP_ACP, 0, v6[i], -1, w, 100);
        st = k ? s6w(w, a, &sc, &p) : s6a(v6[i], a, &sc, &p);
        say("Ipv6StringToAddressEx%c('%s'): %08X", k ? 'W' : 'A', v6[i], st);
        if (st >= 0) say("   %02X%02X..%02X%02X%02X%02X scope %u port %04X", a[0], a[1], a[12], a[13], a[14], a[15], sc, p);
    }
    for (i = 0; a4a && a4w && a6a && a6w && i < 6; i++) {
        static const BYTE x[16] = { 0xfe, 0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x12, 0x34 };
        ULONG give = i < 2 ? 100 : i == 2 ? 16 : i == 3 ? 10 : i == 4 ? 0 : 22; USHORT port = i & 1 ? 0x5000 : 0;
        n = give; o[0] = 0; st = a4a(x, port, o, &n); say("Ipv4AddressToStringExA(port %04X, %u): %08X, length %u, '%s'", port, give, st, n, st < 0 ? "" : o);
        n = give; w[0] = 0; st = a4w(x, port, w, &n); say("Ipv4AddressToStringExW(port %04X, %u): %08X, length %u, '%ls'", port, give, st, n, st < 0 ? L"" : w);
        n = give; o[0] = 0; st = a6a(x, i * 3, port, o, &n); say("Ipv6AddressToStringExA(scope %u port %04X, %u): %08X, length %u, '%s'", i * 3, port, give, st, n, st < 0 ? "" : o);
        n = give; w[0] = 0; st = a6w(x, i * 3, port, w, &n); say("Ipv6AddressToStringExW(scope %u port %04X, %u): %08X, length %u, '%ls'", i * 3, port, give, st, n, st < 0 ? L"" : w);
    }
    if (a4a) { n = 100; say("Ipv4AddressToStringExA, no address: %08X; no length: %08X", a4a(NULL, 0, o, &n), a4a(a, 0, o, NULL)); }
}

static void nt(void)
{
    static const char *const names[] = { "RtlEncodePointer", "RtlDecodePointer", "RtlEncodeSystemPointer", "RtlDecodeSystemPointer" };
    NTSTATUS (NTAPI *qip)(HANDLE, ULONG, void *, ULONG, ULONG *) = fn("ntdll.dll", "NtQueryInformationProcess");
    NTSTATUS (NTAPI *sip)(HANDLE, ULONG, void *, ULONG) = fn("ntdll.dll", "NtSetInformationProcess");
    NTSTATUS (NTAPI *qsi)(ULONG, void *, ULONG, ULONG *) = fn("ntdll.dll", "NtQuerySystemInformation");
    int i; ULONG v[4], n; NTSTATUS st;

    for (i = 0; i < 4; i++) { void *(NTAPI *f)(void *) = fn("ntdll.dll", names[i]); if (f) say("%s: twice is the pointer again %d", names[i], f(f((void *)(ULONG_PTR)0x1000)) == (void *)(ULONG_PTR)0x1000); }
    n = 99; st = qip((HANDLE)-1, 0x24, v, 4, &n); say("process class 24: %08X, length %u, not 0 %d", st, n, v[0] != 0);
    say("process class 24, 8 bytes: %08X", qip((HANDLE)-1, 0x24, v, 8, NULL));
    say("process class 24, no handle: %08X", qip(NULL, 0x24, v, 4, NULL));
    n = 99; st = qip((HANDLE)-1, 0x22, v, 8, &n); say("process class 22, 8 bytes: %08X", st);
    n = 99; st = qip((HANDLE)-1, 0x22, v, 4, &n); say("process class 22: %08X, length %u", st, n);
    v[0] = 0x40; say("set class 22 to 40: %08X", sip((HANDLE)-1, 0x22, v, 4));
    v[0] = 2; say("set class 22, 8 bytes: %08X", sip((HANDLE)-1, 0x22, v, 8));
    n = 99; st = qsi(0x49, NULL, 0, &n); say("system class 49, nothing: %08X, some length %d", st, n && n != 99);
    say("SharedUserData: cookie not 0 %d, policy %u", *(ULONG volatile *)(ULONG_PTR)0x7ffe0330 != 0, *(UCHAR volatile *)(ULONG_PTR)0x7ffe02d5);
    addr();
}

/* ---- shlwapi ---- */

static void shl(void)
{
    static const WCHAR *const ext[] = { L".jpg", L".JPG", L".wav", L".avi", L".zip", L".exe", L".txt", L".doc", L".nosuch", L"jpg", L"", L".sp3a", L".sp3b" };
    HRESULT (WINAPI *gpt)(const WCHAR *, int *, DWORD *, WCHAR **) = fn("shlwapi.dll", "AssocGetPerceivedType");
    BOOL (WINAPI *sa)(CHAR) = fn("shlwapi.dll", "IsCharSpaceA"); BOOL (WINAPI *sw)(WCHAR) = fn("shlwapi.dll", "IsCharSpaceW");
    HRESULT (WINAPI *ctr)(LONG *, IUnknown **) = fn("shlwapi.dll", "SHCreateThreadRef");
    LONG (WINAPI *ga)(HKEY, const char *, const char *, DWORD, DWORD *, void *, DWORD *) = fn("shlwapi.dll", "SHRegGetValueA");
    LONG (WINAPI *gw)(HKEY, const WCHAR *, const WCHAR *, DWORD, DWORD *, void *, DWORD *) = fn("shlwapi.dll", "SHRegGetValueW");
    static const char *const named[] = { "SHAllocShared", "SHLockShared", "SHUnlockShared", "SHFreeShared", "GetAcceptLanguagesA", "GetAcceptLanguagesW", "IsCharSpaceW", "StrCmpCA", "StrCmpCW", "StrCmpICA", "StrCmpICW" };
    static const WORD num[] = { 7, 8, 9, 10, 14, 15, 29, 155, 156, 157, 158 };
    HMODULE h = LoadLibraryA("shlwapi.dll"), sh = LoadLibraryA("shell32.dll"); int i, t; DWORD fl, ty, n; WCHAR *s; HKEY k; char o[80]; WCHAR w[80]; LONG r;

    for (i = 0; i < 11; i++) say("%s: by name %d, is number %u %d", named[i], GetProcAddress(h, named[i]) != 0, num[i], GetProcAddress(h, named[i]) == GetProcAddress(h, (char *)(ULONG_PTR)num[i]));
    say("SHGetImageList: by name %d, is number 727 %d", GetProcAddress(sh, "SHGetImageList") != 0, GetProcAddress(sh, "SHGetImageList") == GetProcAddress(sh, (char *)727));
    RegCreateKeyExA(HKEY_CURRENT_USER, "Software\\Classes\\.sp3a", 0, NULL, 0, KEY_ALL_ACCESS, NULL, &k, NULL); RegSetValueExA(k, "PerceivedType", 0, REG_SZ, (BYTE *)"Text", 5); RegCloseKey(k);
    RegCreateKeyExA(HKEY_CURRENT_USER, "Software\\Classes\\.sp3b", 0, NULL, 0, KEY_ALL_ACCESS, NULL, &k, NULL); RegSetValueExA(k, "PerceivedType", 0, REG_SZ, (BYTE *)"mine", 5); RegCloseKey(k);
    for (i = 0; gpt && i < sizeof(ext) / sizeof(ext[0]); i++) { t = 99; fl = 99; s = NULL; r = gpt(ext[i], &t, &fl, &s); say("AssocGetPerceivedType('%ls'): %08X, type %d, flags %X, '%ls'", ext[i], r, t, fl, s ? s : L"-"); }
    RegDeleteKeyA(HKEY_CURRENT_USER, "Software\\Classes\\.sp3a"); RegDeleteKeyA(HKEY_CURRENT_USER, "Software\\Classes\\.sp3b");
    if (sa && sw) for (n = 0, t = 0, i = 0; i < 128; i++) { if (sa((CHAR)i)) { n = n * 31 + i; t++; } if (!sa((CHAR)i) != !sw((WCHAR)i)) say("IsCharSpace differs at %d", i); if (i == 127) say("IsCharSpaceA: %d of 128, sum %u", t, n); }
    if (ctr) { LONG c = 5; IUnknown *p = NULL; ULONG a, b; MSG m; PeekMessageA(&m, NULL, 0, 0, PM_NOREMOVE); r = ctr(&c, &p); say("SHCreateThreadRef: %08X, count %d", r, c);
        a = p->lpVtbl->AddRef(p); b = p->lpVtbl->Release(p); say("   AddRef %u, Release %u, count %d", a, b, c); b = p->lpVtbl->Release(p); say("   last Release %u, count %d, a message %d", b, c, PeekMessageA(&m, (HWND)-1, 0, 0, PM_REMOVE) && m.message == WM_NULL); }
    if (ga && gw) {
        static const DWORD fls[] = { 2, 4, 6, 0x10000004, 0x10000002, 0x10, 0x18, 0x48, 0x20, 0xffff, 0x1000ffff, 0, 0x0001ffff, 0x0002ffff, 0x2000ffff, 0x20000010 };
        static const char *const vals[] = { "sz", "raw", "exp", "dw", "bin4", "bin8", "bin9", "multi", "mraw", "none", "absent" }; int v;
        RegCreateKeyExA(HKEY_CURRENT_USER, "Software\\sp3test\\sub", 0, NULL, 0, KEY_ALL_ACCESS, NULL, &k, NULL);
        RegSetValueExA(k, "sz", 0, REG_SZ, (BYTE *)"hello", 6); RegSetValueExA(k, "raw", 0, REG_SZ, (BYTE *)"hello", 5); RegSetValueExA(k, "exp", 0, REG_EXPAND_SZ, (BYTE *)"a%SystemDrive%b", 16);
        r = 0x11223344; RegSetValueExA(k, "dw", 0, REG_DWORD, (BYTE *)&r, 4); RegSetValueExA(k, "bin4", 0, REG_BINARY, (BYTE *)"1234", 4); RegSetValueExA(k, "bin8", 0, REG_BINARY, (BYTE *)"12345678", 8); RegSetValueExA(k, "bin9", 0, REG_BINARY, (BYTE *)"123456789", 9);
        RegSetValueExA(k, "multi", 0, REG_MULTI_SZ, (BYTE *)"a\0b\0", 5); RegSetValueExA(k, "mraw", 0, REG_MULTI_SZ, (BYTE *)"a\0b", 3); RegSetValueExA(k, "none", 0, REG_NONE, (BYTE *)"zz", 2);
        for (v = 0; v < 11; v++) for (i = 0; i < 16; i++) {
            WCHAR wv[20]; MultiByteToWideChar(CP_ACP, 0, vals[v], -1, wv, 20);
            ty = 99; n = 40; FillMemory(o, 80, 'x'); r = ga(HKEY_CURRENT_USER, "Software\\sp3test\\sub", vals[v], fls[i], &ty, o, &n); say("SHRegGetValueA(%s, %X): %d, type %u, size %u, %02X%02X%02X%02X", vals[v], fls[i], r, ty, n, (BYTE)o[0], (BYTE)o[1], (BYTE)o[2], (BYTE)o[3]);
            ty = 99; n = 80; FillMemory(w, 160, 'x'); r = gw(k, NULL, wv, fls[i], &ty, w, &n); say("SHRegGetValueW(%s, %X): %d, type %u, size %u, %04X%04X", vals[v], fls[i], r, ty, n, w[0], w[1]);
        }
        for (v = 0; v < 11; v++) { ty = 99; n = 3; FillMemory(o, 80, 'x'); r = ga(k, "", vals[v], 0xffff, &ty, o, &n); say("SHRegGetValueA(%s) into 3: %d, type %u, size %u", vals[v], r, ty, n); ty = 99; n = 99; r = ga(k, "", vals[v], 0xffff, &ty, NULL, &n); say("   size alone: %d, type %u, size %u", r, ty, n); say("   nothing asked: %d; a buffer without its size: %d", ga(k, "", vals[v], 0xffff, NULL, NULL, NULL), ga(k, "", vals[v], 0xffff, NULL, o, NULL)); }
        RegCloseKey(k); RegDeleteKeyA(HKEY_CURRENT_USER, "Software\\sp3test\\sub"); RegDeleteKeyA(HKEY_CURRENT_USER, "Software\\sp3test");
        say("SHRegGetValueA(no key): %d; absent key: %d", ga(NULL, NULL, "x", 0xffff, NULL, NULL, NULL), ga(HKEY_CURRENT_USER, "no such key sp3", NULL, 0xffff, NULL, NULL, NULL));
    }
}

/* ---- ws2_32 ---- */

typedef struct aiw { int flags, family, type, proto; size_t len; WCHAR *canon; BYTE *addr; struct aiw *next; } AIW;

static void ws(void)
{
    static const WCHAR *const nodes[] = { L"127.0.0.1", L"localhost", L"1.2.3", L"::1", NULL, L"no.such.host.invalid" }; static const WCHAR *const svc[] = { L"80", L"http", L"99999", L"nosuchservice", NULL };
    int (WINAPI *start)(WORD, void *) = fn("ws2_32.dll", "WSAStartup"); int (WINAPI *gai)(const WCHAR *, const WCHAR *, const AIW *, AIW **) = fn("ws2_32.dll", "GetAddrInfoW");
    void (WINAPI *fai)(AIW *) = fn("ws2_32.dll", "FreeAddrInfoW"); int (WINAPI *gni)(const void *, int, WCHAR *, DWORD, WCHAR *, DWORD, int) = fn("ws2_32.dll", "GetNameInfoW");
    BYTE data[600]; AIW h, *r, *q; int i, j, f, e; WCHAR a[100], b[100]; BYTE sa[16] = { 2, 0, 0, 80, 127, 0, 0, 1 };
    if (!start || !gai || !fai || !gni) return;
    say("GetAddrInfoW before WSAStartup: %d", gai(L"127.0.0.1", L"80", NULL, &r)); start(0x202, data);
    for (i = 0; i < 6; i++) for (j = 0; j < 5; j++) for (f = 0; f < 4; f++) {
        ZeroMemory(&h, sizeof(h)); h.type = f ? 1 : 0; h.flags = f == 2 ? 2 : f == 3 ? 4 : 0; if (i == 5 && f != 3) continue;
        r = (AIW *)1; e = gai(nodes[i], svc[j], &h, &r); say("GetAddrInfoW(%ls, %ls, type %d, flags %d): %d", nodes[i] ? nodes[i] : L"-", svc[j] ? svc[j] : L"-", h.type, h.flags, e);
        if (e) continue; for (q = r; q; q = q->next) say("   family %d type %d proto %d length %u canon %ls port %02X%02X addr %u.%u.%u.%u", q->family, q->type, q->proto, (UINT)q->len, q->canon && nodes[i] && nodes[i][0] != 'l' ? q->canon : L"-", q->addr[2], q->addr[3], q->addr[4], q->addr[5], q->addr[6], q->addr[7]);
        fai(r);
    }
    for (f = 0; f < 32; f++) { a[0] = b[0] = 0; e = gni(sa, 16, f & 2 ? a : NULL, f & 2 ? 100 : 0, b, 100, f); say("GetNameInfoW(flags %d): %d, '%ls' '%ls'", f, e, a, b); }
    say("GetNameInfoW: small buffer %d, short address %d, no address %d, nothing asked %d", gni(sa, 16, a, 3, NULL, 0, 2), gni(sa, 8, a, 100, NULL, 0, 2), gni(NULL, 16, a, 100, NULL, 0, 2), gni(sa, 16, NULL, 0, NULL, 0, 2));
}

/* ---- urlmon ---- */

static void um(int dlg)
{
    static const WCHAR *const url[] = { L"http://www.example.com/", L"file:///C:/x.htm", L"about:blank" }; static const DWORD fls[] = { 1, 2, 4, 8, 0x10, 0x20, 0x40, 0x80, 0 };
    HRESULT (WINAPI *en)(int, DWORD) = fn("urlmon.dll", "CoInternetIsFeatureEnabled"); HRESULT (WINAPI *url_)(int, DWORD, const WCHAR *, void *) = fn("urlmon.dll", "CoInternetIsFeatureEnabledForUrl");
    HRESULT (WINAPI *set)(int, DWORD, BOOL) = fn("urlmon.dll", "CoInternetSetFeatureEnabled"); HRESULT (WINAPI *zone)(const WCHAR *, const WCHAR *, void *, DWORD) = fn("urlmon.dll", "CoInternetIsFeatureZoneElevationEnabled");
    int i, j;
    if (!en || !url_ || !set || !zone) return;
    for (i = -1; i < 21; i++) { for (j = 0; j < 9; j++) say("IsFeatureEnabled(%d, %X): %08X", i, fls[j], en(i, fls[j])); for (j = 0; j < 3; j++) say("IsFeatureEnabledForUrl(%d, 2, %ls): %08X", i, url[j], url_(i, 2, url[j], NULL)); }
    for (i = -1; i < 20; i++) for (j = 0; j < 9; j++) { HRESULT a = set(i, fls[j], TRUE), b = en(i, fls[j]), c = set(i, fls[j], FALSE); say("SetFeatureEnabled(%d, %X): %08X then %08X, off %08X then %08X", i, fls[j], a, b, c, en(i, fls[j])); }
    say("ZoneElevation off: %08X", zone(url[0], url[1], NULL, 2));
    if (!dlg) return;       /* (what follows asks the user) */
    set(1, 2, TRUE); for (i = 0; i < 2; i++) say("ZoneElevation on, to %ls: %08X", url[i], zone(url[0], url[i], NULL, 2)); say("ZoneElevation on, no addresses: %08X", zone(NULL, NULL, NULL, 2));
}

/* ---- iphlpapi ---- */

/* The tables of connections and endpoints and the module of an entry: this program listens at 127.0.0.1:12345,
 * connects to itself and has UDP endpoints at 12346 (chosen) and at a port it is given; the end point mapper (135)
 * is the entry of a service host. */
#define SWAP(p) ((USHORT)(((p) << 8) | ((p) >> 8)))
static USHORT g_given;

static void rows(const char *what, BYTE *t, DWORD size, int udp, int v6, int cls)
{
    int mod = udp ? cls == 2 : cls > 5, pid = udp ? cls == 1 : cls > 2; DWORD n = *(DWORD *)t, i, k, z; static BYTE info[4096]; FILETIME ft; ULONGLONG now;
    DWORD row = v6 ? udp ? mod ? 176 : 28 : mod ? 192 : 56 : udp ? mod ? 160 : pid ? 12 : 8 : mod ? 160 : pid ? 24 : 20;
    DWORD lp = v6 ? 20 : udp ? 4 : 8, pp = v6 ? udp ? 24 : 52 : udp ? 8 : 20, st = v6 ? 48 : 0, ts = v6 ? udp ? 32 : 56 : udp ? 16 : 24, fr = v6 ? udp ? 48 : 64 : 32;
    DWORD (WINAPI *own)(void *, int, void *, DWORD *) = fn("iphlpapi.dll", v6 ? udp ? "GetOwnerModuleFromUdp6Entry" : "GetOwnerModuleFromTcp6Entry" : udp ? "GetOwnerModuleFromUdpEntry" : "GetOwnerModuleFromTcpEntry");

    GetSystemTimeAsFileTime(&ft); now = *(ULONGLONG *)&ft;
    say("  %s: fits %d", what, n * row + (mod ? 8 : 4) <= size);
    for (i = 0; i < n; i++) {
        BYTE *r = t + (mod ? 8 : 4) + i * row; USHORT port = SWAP(*(USHORT *)(r + lp)); int mine = pid || mod ? *(DWORD *)(r + pp) == GetCurrentProcessId() : 0;
        if (port != 12345 && port != 12346 && port != 135 && !(udp && port == g_given)) continue;
        say("  port %s: state %u, mine %d", port == 135 ? "135" : port == 12345 ? "12345" : port == 12346 ? "12346" : "given", udp ? 0 : *(DWORD *)(r + st), mine);
        if (!mod) continue;
        for (k = z = 0; k < 16; k++) z += ((ULONGLONG *)(r + fr))[k] != 0;
        say("     time: none %d, of the last minute %d; has callers %d; flag %u", *(ULONGLONG *)(r + ts) == 0, now - *(ULONGLONG *)(r + ts) < 600000000, z > 0, udp ? *(DWORD *)(r + (v6 ? 40 : 24)) : 0);
        if (own) {
            DWORD len = 0, e = own(r, 0, NULL, &len), l2 = len, e2; ZeroMemory(info, sizeof(info)); e2 = len < sizeof(info) ? own(r, 0, info, &len) : 0;
            say("     owner: %u then %u, length kept %d; '%ls' path '%ls'", e, e2, l2 == len, e2 ? L"" : *(WCHAR **)info, e2 ? L"" : ((WCHAR **)info)[1]);
            say("     owner, class 1: %u; no length %u", own(r, 1, info, &len), own(r, 0, info, NULL));
        }
    }
}

typedef struct { short f; USHORT port; BYTE a[4]; char z[8]; } SIN;

static void ip(void)
{
    ULONG_PTR (WINAPI *sock)(int, int, int); int (WINAPI *bnd)(ULONG_PTR, const void *, int), (WINAPI *lis)(ULONG_PTR, int), (WINAPI *con)(ULONG_PTR, const void *, int), (WINAPI *gsn)(ULONG_PTR, void *, int *), (WINAPI *stt)(WORD, void *);
    DWORD (WINAPI *tt)(void *, DWORD *, BOOL, ULONG, int, ULONG) = fn("iphlpapi.dll", "GetExtendedTcpTable"), (WINAPI *ut)(void *, DWORD *, BOOL, ULONG, int, ULONG) = fn("iphlpapi.dll", "GetExtendedUdpTable");
    DWORD (WINAPI *nac)(HANDLE *, OVERLAPPED *) = fn("iphlpapi.dll", "NotifyAddrChange"), (WINAPI *nrc)(HANDLE *, OVERLAPPED *) = fn("iphlpapi.dll", "NotifyRouteChange"); BOOL (WINAPI *cic)(OVERLAPPED *) = fn("iphlpapi.dll", "CancelIPChangeNotify");
    static char wsd[1000]; ULONG_PTR l, c, u, v; SIN a; int n, udp, cls, af; DWORD size, e, first; BYTE *t; char w[60];

    stt = fn("ws2_32.dll", "WSAStartup"); sock = fn("ws2_32.dll", "socket"); bnd = fn("ws2_32.dll", "bind"); lis = fn("ws2_32.dll", "listen"); con = fn("ws2_32.dll", "connect"); gsn = fn("ws2_32.dll", "getsockname");
    stt(0x202, wsd); l = sock(2, 1, 0); c = sock(2, 1, 0); u = sock(2, 2, 0); v = sock(2, 2, 0);
    ZeroMemory(&a, sizeof(a)); a.f = 2; a.a[0] = 127; a.a[3] = 1; a.port = SWAP(12345); n = bnd(l, &a, sizeof(a)); say("sockets: %d %d", n, lis(l, 5));
    n = con(c, &a, sizeof(a)); a.port = SWAP(12346); say("  connect %d, bind %d", n, bnd(u, &a, sizeof(a))); a.port = 0; n = bnd(v, &a, sizeof(a)); e = sizeof(a); gsn(v, &a, (int *)&e); g_given = SWAP(a.port);

    for (af = 2; af < 24; af += 21) for (udp = 0; udp < 2; udp++) for (cls = -1; cls <= (udp ? 3 : 9); cls++) {
        DWORD (WINAPI *f)(void *, DWORD *, BOOL, ULONG, int, ULONG) = udp ? ut : tt; if (!f) continue;
        size = 0; first = f(NULL, &size, 1, af, cls, 0); wsprintfA(w, "%s%s class %d", udp ? "UDP" : "TCP", af == 2 ? "" : " IPv6", cls);
        say("%s: size asked %u, some %d", w, first, size != 0);
        if (first != ERROR_INSUFFICIENT_BUFFER) continue;
        t = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, size + 8); e = f(t, &size, 1, af, cls, 0); say("  read: %u", e); if (!e) rows(w, t, size, udp, af != 2, cls); HeapFree(GetProcessHeap(), 0, t);
    }
    if (tt && ut) {
        size = 0; say("other families: %u %u", tt(NULL, &size, 0, 0, 2, 0), ut(NULL, &size, 0, 6, 1, 0)); say("no length: %u %u", tt(NULL, NULL, 0, 2, 2, 0), ut(NULL, NULL, 0, 2, 1, 0));
        size = 100; say("no table but a length: %u %u", tt(NULL, &size, 0, 2, 2, 0), ut(NULL, &size, 0, 2, 1, 0));
    }
    if (cic && nac && nrc) {
        OVERLAPPED o, q; HANDLE h, g; DWORD got; ZeroMemory(&o, sizeof(o)); ZeroMemory(&q, sizeof(q)); o.hEvent = CreateEventA(NULL, 1, 0, NULL); q.hEvent = CreateEventA(NULL, 1, 0, NULL);
        SetLastError(0); n = cic(&o); say("CancelIPChangeNotify of nothing: %d, error %u", n, GetLastError());
        say("NotifyAddrChange %u, NotifyRouteChange %u", nac(&h, &o), nrc(&g, &q));
        n = cic(&q); e = WaitForSingleObject(q.hEvent, 2000); SetLastError(0); got = 0; af = GetOverlappedResult(g, &q, &got, 0); say("  cancel the route request: %d, done %u, result %d error %u; the other still waits %d", n, e, af, GetLastError(), WaitForSingleObject(o.hEvent, 0) == WAIT_TIMEOUT);
        n = cic(&o); e = WaitForSingleObject(o.hEvent, 2000); say("  cancel the address request: %d, done %u", n, e); SetLastError(0); n = cic(&o); say("  again: %d, error %u", n, GetLastError());
    }
}

/* ---- advapi32, msvcrt ---- */

static void adv(void)
{
    LONG (WINAPI *dis)(void) = fn("advapi32.dll", "RegDisablePredefinedCacheEx"); INT_PTR (__cdecl *gh)(void) = fn("msvcrt.dll", "_get_heap_handle"); void *(__cdecl *mal)(size_t) = fn("msvcrt.dll", "malloc"); HKEY k; LONG r; void *p;
    if (gh && mal) { p = mal(100); say("_get_heap_handle: some %d, holds what malloc gave %d, 100 bytes %d", gh() != 0, p && HeapValidate((HANDLE)gh(), 0, p), p && HeapSize((HANDLE)gh(), 0, p) == 100); }
    if (dis) {
        r = RegOpenKeyExA(HKEY_CURRENT_USER, "Software", 0, KEY_READ, &k); say("HKEY_CURRENT_USER\\Software: %u", r); if (!r) RegCloseKey(k);
        say("RegDisablePredefinedCacheEx: %u, again %u", dis(), dis());
        r = RegOpenKeyExA(HKEY_CURRENT_USER, "Software", 0, KEY_READ, &k); say("  then HKEY_CURRENT_USER\\Software: %u", r); if (!r) RegCloseKey(k);
        r = RegOpenKeyExA(HKEY_LOCAL_MACHINE, "Software", 0, KEY_READ, &k); say("  HKEY_LOCAL_MACHINE\\Software: %u", r); if (!r) RegCloseKey(k);
        r = RegOpenKeyExA(HKEY_CLASSES_ROOT, ".txt", 0, KEY_READ, &k); say("  HKEY_CLASSES_ROOT\\.txt: %u", r); if (!r) RegCloseKey(k);
    }
}

static int part(const char *p, char x) { while (*p) if (*p++ == x) return 1; return 0; }

void __cdecl start(void)
{
    char *c = GetCommandLineA(); int all;
    if (*c == '"') { c++; while (*c && *c != '"') c++; if (*c) c++; } else while (*c && *c != ' ') c++;
    while (*c == ' ') c++;
    all = !*c; g_out = GetStdHandle(STD_OUTPUT_HANDLE); SetErrorMode(SEM_NOOPENFILEERRORBOX | SEM_FAILCRITICALERRORS);
#define HAS(x) (all || part(c, x))
    if (HAS('n')) nt(); if (HAS('k')) kernel(); if (HAS('s')) shl(); if (HAS('w')) ws(); if (HAS('u') || part(c, 'z')) um(part(c, 'z')); if (HAS('i')) ip(); if (HAS('a')) adv();
    say("end"); ExitProcess(0);
}
