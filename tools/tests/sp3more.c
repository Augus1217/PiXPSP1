/*
 * sp3more.c: the second part of sp3test.c, for the other functions Windows XP has from Service Pack 2 and 3: a line for
 * each answer, the same program on a real XP SP3 and on the port, to compare the two lists (diff). No C run-time.
 *     sp3more.exe LETTER > list      one part a run, so that one that ends the program takes no other with it:
 *         g gdi32   t ntdll's streams   o COM, type libraries, side by side   n network   x authz   m the others
 */
#define COBJMACROS
#include <windows.h>

typedef LONG NTSTATUS;
#pragma function(memset)
void *__cdecl memset(void *p, int c, size_t n) { char volatile *b = p; while (n--) *b++ = (char)c; return p; }
#pragma function(memcpy)
void *__cdecl memcpy(void *p, const void *q, size_t n) { char volatile *b = p; const char *c = q; while (n--) *b++ = *c++; return p; }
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

static void hex(const char *what, const void *p, int n)
{
    static const char d[] = "0123456789abcdef"; char b[400]; int i;
    for (i = 0; i < n && i < 190; i++) { b[2 * i] = d[((const BYTE *)p)[i] >> 4]; b[2 * i + 1] = d[((const BYTE *)p)[i] & 15]; }
    b[2 * i] = 0; say("%s %s", what, b);
}

static LONG WINAPI ended(EXCEPTION_POINTERS *e) { say("exception %08X at %p", e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress); say("end"); ExitProcess(1); return 0; }

/* ---- gdi32 ---- */

typedef struct { DWORD type, size, d[60]; } REC;

static void gdi(void)
{
    ULONG (WINAPI *bits)(const BITMAPINFO *) = fn("gdi32.dll", "GdiGetBitmapBitsSize"); BOOL (WINAPI *val)(void *, void *) = fn("gdi32.dll", "IsValidEnhMetaRecord");
    BOOL (WINAPI *ext)(void *, void *, DWORD, DWORD) = fn("gdi32.dll", "IsValidEnhMetaRecordOffExt");
    static const int b[][5] = { { 10, 10, 1, 0, 0 }, { 33, 7, 4, 0, 0 }, { 5, -5, 8, 0, 0 }, { 3, 3, 16, 3, 0 }, { 3, 3, 24, 0, 0 }, { 3, 3, 32, 3, 0 }, { 100, 100, 8, 1, 1234 }, { 100, 100, 0, 4, 777 }, { 0x7fffffff, 0x7fffffff, 32, 0, 0 }, { 0, 5, 8, 0, 0 } };
    struct { DWORD fill; HGDIOBJ h[8]; } hts; HANDLETABLE *ht = (HANDLETABLE *)hts.h; int i, k; BITMAPINFO bi; REC r;

    for (i = 0; bits && i < sizeof(b) / sizeof(b[0]); i++) {
        ZeroMemory(&bi, sizeof(bi)); bi.bmiHeader.biSize = 40; bi.bmiHeader.biWidth = b[i][0]; bi.bmiHeader.biHeight = b[i][1]; bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = (WORD)b[i][2]; bi.bmiHeader.biCompression = b[i][3]; bi.bmiHeader.biSizeImage = b[i][4];
        say("GdiGetBitmapBitsSize(%d x %d, %d bits, kind %d, size %d): %u", b[i][0], b[i][1], b[i][2], b[i][3], b[i][4], bits(&bi));
    }
    if (!val || !ext) return;
    ZeroMemory(&hts, sizeof(hts));
    for (i = 0; i <= 123; i++) {
        char o[80]; int n = 0;
        for (k = 0; k < 6; k++) {
            ZeroMemory(&r, sizeof(r)); r.type = i; r.size = k == 0 ? 8 : k == 1 ? 12 : k == 2 ? 16 : k == 3 ? 24 : k == 4 ? 28 : 100;
            o[n++] = val(ht, &r) ? '1' : '0';
        }
        o[n] = 0; say("IsValidEnhMetaRecord(%d) of 8, 12, 16, 24, 28, 100: %s", i, o);
    }
    ZeroMemory(&r, sizeof(r)); r.type = 76; r.size = 100;
    { static const DWORD oe[][2] = { { 0, 0 }, { 8, 92 }, { 8, 93 }, { 100, 0 }, { 96, 4 }, { 101, 0 }, { 0xfffffff0, 0x20 }, { 0, 100 }, { 4, 4 }, { 50, 0x80000000 } };
      for (i = 0; i < sizeof(oe) / sizeof(oe[0]); i++) say("IsValidEnhMetaRecordOffExt(%X, %X) of 100: %d", oe[i][0], oe[i][1], ext(ht, &r, oe[i][0], oe[i][1])); }
}

/* ---- the memory streams of ntdll ---- */

typedef struct { const void *vt; LONG ref; ULONG flags; BYTE *cur, *begin, *end; void (WINAPI *final)(void *); void *more; } STM;
static int g_final;
static void WINAPI final(void *s) { g_final++; }

static void streams(void)
{
    static const char *const names[] = { "RtlAddRefMemoryStream", "RtlCloneMemoryStream", "RtlCommitMemoryStream", "RtlCopyMemoryStreamTo", "RtlCopyOutOfProcessMemoryStreamTo", "RtlCreateSystemVolumeInformationFolder", "RtlFinalReleaseOutOfProcessMemoryStream", "RtlInitMemoryStream", "RtlInitOutOfProcessMemoryStream", "RtlLockMemoryStreamRegion", "RtlQueryInterfaceMemoryStream", "RtlReadMemoryStream", "RtlReadOutOfProcessMemoryStream", "RtlReleaseMemoryStream", "RtlRevertMemoryStream", "RtlSeekMemoryStream", "RtlSetMemoryStreamSize", "RtlStatMemoryStream", "RtlUnlockMemoryStreamRegion", "RtlWriteMemoryStream", "RtlInitializeStackTraceDataBase" };
    void (WINAPI *init)(STM *) = fn("ntdll.dll", "RtlInitMemoryStream"); void (WINAPI *inito)(STM *) = fn("ntdll.dll", "RtlInitOutOfProcessMemoryStream");
    BYTE a[32], o[32]; STM s; IStream *p = (IStream *)&s; ULONG n; HRESULT hr; LARGE_INTEGER l; ULARGE_INTEGER u; STATSTG st; IUnknown *q; int i, k; void *(WINAPI *tr)(void);

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) if (fn("ntdll.dll", names[i])) say("%s: there", names[i]);
    for (i = 0; i < 32; i++) a[i] = (BYTE)(i + 1);
    for (k = 0; k < 2; k++) {
        if (!(k ? inito : init)) continue;
        ZeroMemory(&s, sizeof(s)); (k ? inito : init)(&s);
        say("-- %s: vtable %d, count %d, flags %u, final %d", k ? "out of process" : "in process", s.vt != NULL, s.ref, s.flags, s.final != NULL);
        s.ref = 1; s.cur = s.begin = a; s.end = a + 20; s.final = final; s.more = k ? GetCurrentProcess() : NULL;
        ZeroMemory(o, 32); n = 77; hr = IStream_Read(p, o, 7, &n); say("read 7: %08X, %u, at %d", hr, n, (int)(s.cur - s.begin)); hex("  ", o, 8);
        l.QuadPart = 5; hr = IStream_Seek(p, l, 1, &u); say("seek 5 on: %08X, %u", hr, u.LowPart);
        n = 77; hr = IStream_Read(p, o, 32, &n); say("read 32: %08X, %u", hr, n);
        n = 77; hr = IStream_Read(p, o, 1, &n); say("read at the end: %08X, %u", hr, n);
        l.QuadPart = -4; hr = IStream_Seek(p, l, 2, &u); say("seek 4 before the end: %08X, %u", hr, u.LowPart);
        l.QuadPart = -4; hr = IStream_Seek(p, l, 0, &u); say("seek before the start: %08X, at %d", hr, (int)(s.cur - s.begin));
        l.QuadPart = 21; hr = IStream_Seek(p, l, 0, NULL); say("seek past the end: %08X, at %d", hr, (int)(s.cur - s.begin));
        l.QuadPart = 1; hr = IStream_Seek(p, l, 9, &u); say("seek of no kind: %08X", hr);
        n = 77; hr = IStream_Write(p, o, 2, &n); say("write: %08X", hr);
        u.QuadPart = 4; hr = IStream_SetSize(p, u); say("set size: %08X", hr);
        hr = IStream_Commit(p, 0); say("commit: %08X", hr); hr = IStream_Revert(p); say("revert: %08X", hr);
        hr = IStream_LockRegion(p, u, u, 0); say("lock: %08X", hr); hr = IStream_UnlockRegion(p, u, u, 0); say("unlock: %08X", hr);
        q = NULL; hr = IStream_Clone(p, (IStream **)&q); say("clone: %08X", hr);
        FillMemory(&st, sizeof(st), 0x55); hr = IStream_Stat(p, &st, 1); say("stat: %08X, type %u, size %u", hr, st.type, st.cbSize.LowPart);
        { static const GUID ids[] = { { 0, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } }, { 0xC, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } }, { 0x0C733A30, 0x2A1C, 0x11CE, { 0xAD, 0xE5, 0, 0xAA, 0, 0x44, 0x77, 0x3D } }, { 0xB, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } } };
          for (i = 0; i < 4; i++) { q = NULL; hr = IStream_QueryInterface(p, &ids[i], (void **)&q); say("interface %d: %08X, itself %d, count %d", i, hr, (void *)q == (void *)&s, s.ref); if (SUCCEEDED(hr) && q) IUnknown_Release(q); } }
        g_final = 0; n = IStream_AddRef(p); say("add: %u", n); n = IStream_Release(p); say("release: %u", n); n = IStream_Release(p); say("release: %u, final called %d", n, g_final);
    }
    if ((tr = fn("ntdll.dll", "RtlGetUnloadEventTrace")) != NULL) {
        BYTE *t; void *base; HMODULE h = LoadLibraryA("mspatcha.dll"); base = h; FreeLibrary(h); t = tr(); k = 0;
        for (i = 0; i < 16; i++) if (*(void **)(t + i * (sizeof(void *) == 8 ? 0x60 : 0x54)) == base) k++;
        say("RtlGetUnloadEventTrace: there %d, has the DLL just let go %d", t != NULL, k > 0);
    }
}

/* ---- COM ---- */

static void guid(const char *w, HRESULT hr, const GUID *g) { say("%s: %08X, {%08X-%04X-%04X}", w, hr, g->Data1, g->Data2, g->Data3); }

static void com(void)
{
    HRESULT (WINAPI *perm)(int, void **) = fn("ole32.dll", "CoGetSystemSecurityPermissions"); HRESULT (WINAPI *map)(const GUID *, GUID *); int i; void *sd; HRESULT hr; GUID g;
    HRESULT (WINAPI *reg)(void *, WCHAR *, WCHAR *) = fn("oleaut32.dll", "RegisterTypeLibForUser"); HRESULT (WINAPI *unreg)(const GUID *, WORD, WORD, LCID, int) = fn("oleaut32.dll", "UnRegisterTypeLibForUser");
    HRESULT (WINAPI *load)(const WCHAR *, int, void **) = fn("oleaut32.dll", "LoadTypeLibEx"); BOOL (WINAPI *str)(void *, DWORD, DWORD, char **, ULONG *) = fn("advapi32.dll", "ConvertSecurityDescriptorToStringSecurityDescriptorA");
    BOOL (WINAPI *cvt)(void *, void *, void *) = fn("rpcrt4.dll", "CheckVerificationTrailer"); void (WINAPI *strict)(void); LONG (WINAPI *restr)(void *);
    static const GUID xml = { 0x2933BF90, 0x7B36, 0x11D2, { 0xB2, 0x0E, 0, 0xC0, 0x4F, 0x98, 0x3E, 0x60 } }, ole = { 0x00020430, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } };

    for (i = -1; perm && i < 6; i++) {
        sd = (void *)1; hr = perm(i, &sd); say("CoGetSystemSecurityPermissions(%d): %08X, given %d", i, hr, sd != (void *)1 && sd != NULL);
        if (SUCCEEDED(hr) && sd && str) { char *s; if (str(sd, 1, 7, &s, NULL)) say("  %s", s); }
    }
    if (perm) say("  with no place: %08X", perm(0, NULL));
    if ((map = fn("sxs.dll", "SxsOleAut32MapConfiguredClsidToReferenceClsid")) != NULL) { ZeroMemory(&g, 16); hr = map(&xml, &g); guid("SxsOleAut32MapConfiguredClsidToReferenceClsid", hr, &g); hr = map(NULL, NULL); say("  of nothing: %08X", hr); }
    if ((map = fn("sxs.dll", "SxsOleAut32MapIIDOrCLSIDToTypeLibrary")) != NULL) { ZeroMemory(&g, 16); hr = map(&xml, &g); guid("SxsOleAut32MapIIDOrCLSIDToTypeLibrary", hr, &g); hr = map(NULL, NULL); say("  of nothing: %08X", hr); }
    if ((strict = fn("rpcrt4.dll", "I_RpcSessionStrictContextHandle")) != NULL) { strict(); say("I_RpcSessionStrictContextHandle: back"); }
    if ((restr = fn("rpcrt4.dll", "I_RpcServerCheckClientRestriction")) != NULL) say("I_RpcServerCheckClientRestriction outside a call: %d", restr(NULL));
    if (cvt) {
        DWORD m[40]; BYTE rm[128]; static const BYTE sig[8] = { 0x8a, 0xe3, 0x13, 0x71, 0x02, 0xf4, 0x36, 0x71 };
        ZeroMemory(m, sizeof(m)); ZeroMemory(rm, sizeof(rm)); say("CheckVerificationTrailer, no trailer: %d", cvt(m, m + 40, rm));
        for (i = 0; i < 8; i++) ((BYTE *)m)[16 + i] = sig[i];
        say("  the mark alone: %d", cvt(m, (BYTE *)m + 24, rm));
        m[6] = 0x4000 | 0x7f; say("  an unknown command, the last: %d", cvt(m, (BYTE *)m + 28, rm));
        m[6] = 0x8000 | 0x4000 | 0x7f; say("  an unknown command that must be known: %d", cvt(m, (BYTE *)m + 28, rm));
        m[6] = 0x7f; say("  no last command: %d", cvt(m, (BYTE *)m + 28, rm));
        m[6] = 0x4001 | 0x40000; m[7] = 0; say("  the bit mask, 0: %d", cvt(m, (BYTE *)m + 32, rm));
        m[7] = 1; say("  the bit mask, 1: %d", cvt(m, (BYTE *)m + 32, rm));
        m[6] = 0x4001 | 0x200000; say("  a length past the end: %d", cvt(m, (BYTE *)m + 32, rm));
    }
    if (reg && unreg && load) {
        IUnknown *tl = NULL; WCHAR w[MAX_PATH]; HKEY k; LONG e; GetSystemDirectoryW(w, MAX_PATH); lstrcatW(w, L"\\stdole2.tlb");
        hr = load(w, 2, (void **)&tl); say("LoadTypeLibEx: %08X", hr); if (FAILED(hr)) return;
        hr = reg(tl, w, NULL); say("RegisterTypeLibForUser: %08X", hr);
        e = RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Classes\\TypeLib\\{00020430-0000-0000-C000-000000000046}\\2.0\\0", 0, KEY_READ, &k); say("  the key of the user: %d", e); if (!e) RegCloseKey(k);
        hr = unreg(&ole, 2, 0, 0, 1); say("UnRegisterTypeLibForUser: %08X", hr);
        e = RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\Classes\\TypeLib\\{00020430-0000-0000-C000-000000000046}", 0, KEY_READ, &k); say("  the key of the user: %d", e); if (!e) RegCloseKey(k);
        hr = unreg(&ole, 2, 0, 0, 1); say("  once more: %08X", hr);
    }
}

/* ---- network ---- */

static void net(void)
{
    DWORD (WINAPI *gets)(WCHAR *, DWORD, void **, DWORD *), (WINAPI *sets)(WCHAR *, DWORD, void *), (WINAPI *v)(void); void *p; DWORD n, e; int i, a, b, c;
    static const char *const gn[] = { "NetDfsGetSecurity", "NetDfsGetStdContainerSecurity", "NetDfsGetFtContainerSecurity" }, *const sn[] = { "NetDfsSetSecurity", "NetDfsSetStdContainerSecurity", "NetDfsSetFtContainerSecurity" };
    static WCHAR *const paths[] = { NULL, L"", L"\\\\nosuch\\share\\link", L"nosuch", L"\\\\localhost\\noroot" };
    HRESULT (WINAPI *ext)(int, int, int, DWORD, BOOL *, int *), (WINAPI *txt)(int, BOOL, BSTR *), (WINAPI *ipc)(const GUID *), (WINAPI *byg)(const GUID *, BOOL *, int *); int (WINAPI *norm)(int, BOOL);
    void (WINAPI *key)(void *, const char *); GUID g; BOOL ck; int st; HRESULT hr; WCHAR **ad, *desc; HANDLE ev;
    DWORD (WINAPI *conns)(void *, WCHAR ***, DWORD *), (WINAPI *regn)(DWORD, HANDLE *, WCHAR **), (WINAPI *dereg)(DWORD, WCHAR *), (WINAPI *recon)(WCHAR *); void (WINAPI *fre)(void *);

    for (i = 0; i < 3; i++) if ((gets = fn("netapi32.dll", gn[i])) != NULL) for (a = 0; a < 5; a++) { p = (void *)1; n = 5; e = gets(paths[a], 4, &p, &n); say("%s(%ls): %u", gn[i], paths[a] ? paths[a] : L"nothing", e); }
    for (i = 0; i < 3; i++) if ((sets = fn("netapi32.dll", sn[i])) != NULL) for (a = 0; a < 4; a++) { e = sets(paths[a], 4, NULL); say("%s(%ls, no descriptor): %u", sn[i], paths[a] ? paths[a] : L"nothing", e); }
    if ((v = fn("netapi32.dll", "I_NetWkstaResetDfsCache")) != NULL) say("I_NetWkstaResetDfsCache: %u", v());

    if ((ext = fn("netshell.dll", "HrGetExtendedStatusFromNCS")) != NULL)
        for (a = 0; a <= 13; a++) for (b = 0; b <= 9; b++) {
            char o[80]; int k = 0; for (c = 0; c <= 9; c++) { ck = 7; st = 77; hr = ext(a, b, c, 0, &ck, &st); o[k++] = (char)(hr ? '?' : st < 10 ? '0' + st : 'a' + st - 10); }
            o[k] = 0; say("HrGetExtendedStatusFromNCS(%d, %d, 0..9): %s", a, b, o);
        }
    if (ext) for (i = 0; i < 8; i++) { ck = 7; st = 77; hr = ext(2, 3, 1, i << 20, &ck, &st); say("  connected, characteristics %06X: %08X, checked %d, %d", i << 20, hr, ck, st); }
    if ((norm = fn("netshell.dll", "NormalizeExtendedStatus")) != NULL) for (i = 0; i < 21; i++) say("NormalizeExtendedStatus(%d): %d, checked %d", i, norm(i, 0), norm(i, 1));
    if ((txt = fn("netshell.dll", "HrGetStatusStringFromNetConExtendedStatus")) != NULL) for (i = 0; i < 20; i++) for (a = 0; a < 2; a++) { BSTR s = NULL; hr = txt(i, a, &s); say("HrGetStatusStringFromNetConExtendedStatus(%d, %d): %08X '%ls'", i, a, hr, s ? s : L""); }
    ZeroMemory(&g, 16); g.Data1 = 0x12345678;
    if ((ipc = fn("netshell.dll", "HrIsIpStateCheckingEnabled")) != NULL) say("HrIsIpStateCheckingEnabled of no adapter: %08X", ipc(&g));
    if ((byg = fn("netshell.dll", "HrGetNetConExtendedStatusFromGuid")) != NULL) { say("HrGetNetConExtendedStatusFromGuid with no place: %08X", byg(&g, &ck, NULL)); hr = byg(&g, &ck, &st); say("  of no adapter: %08X", hr); }

    if ((key = fn("wzcsapi.dll", "WZCPassword2Key")) != NULL) {
        static const char *const pw[] = { "password", "ThisIsAPassword", "012345678901234567890123456789012345678901234567890123456789012" }; static const char *const id[] = { "IEEE", "ThisIsASSID", "x" };
        for (i = 0; i < 3; i++) { BYTE w[512]; ZeroMemory(w, 512); *(DWORD *)w = 200; *(DWORD *)(w + 16) = lstrlenA(id[i]); CopyMemory(w + 20, id[i], lstrlenA(id[i])); key(w, pw[i]); for (n = 512; n && !w[n - 1]; n--); say("WZCPassword2Key('%s', '%s'): %u bytes used", pw[i], id[i], n); hex("  ", w + 52, 60); hex("  ", w + 112, 60); }
    }

    conns = fn("dhcpcsvc.dll", "DhcpGetDhcpServicedConnections"); fre = fn("dhcpcsvc.dll", "DhcpFreeMem");
    if (conns && fre) {
        ad = NULL; n = 77; e = conns(NULL, &ad, &n); say("DhcpGetDhcpServicedConnections: %u, some %d", e, !e && n); if (!e) { for (i = 0; i < (int)n; i++) say("  GUID %d", ad[i][0] == '{'); fre(ad); }
        say("  with no place: %u", conns(NULL, NULL, &n)); say("  with no count: %u", conns(NULL, &ad, NULL)); say("  with a first argument: %u", conns(&n, &ad, &n));
    }
    regn = fn("dhcpcsvc.dll", "DhcpRegisterConnectionStateNotification"); dereg = fn("dhcpcsvc.dll", "DhcpDeRegisterConnectionStateNotification");
    if (regn && dereg) {
        struct { void *s; DWORD n; } q; DWORD (WINAPI *stat)(WCHAR *, void *) = fn("dhcpcsvc.dll", "DhcpGetNotificationStatus"); static const DWORD t[] = { 0, 1, 0xc, 0x1f, 0x20, 0x3f };
        for (i = 0; i < 6; i++) { ev = NULL; desc = NULL; e = regn(t[i], &ev, &desc); say("DhcpRegisterConnectionStateNotification(%X): %u, event %d, descriptor %d", t[i], e, ev != NULL, desc != NULL);
            if (!e) { say("  event set %d", WaitForSingleObject(ev, 0) == 0); if (stat) { for (a = 0; a < 3; a++) { q.s = NULL; q.n = a == 2 ? 77 : a; e = stat(desc, &q); say("  DhcpGetNotificationStatus given %d: %u, some %d", q.n, e, !e && q.n); } } e = dereg(t[i], desc); say("  DhcpDeRegisterConnectionStateNotification: %u", e); e = dereg(t[i], desc); say("  again %u", e); } }
        say("  with no event: %u, no descriptor: %u", regn(1, NULL, &desc), regn(1, &ev, NULL)); if (stat) say("  status of no descriptor: %u, of a wrong one: %u", stat(NULL, &q), stat(L"nosuch", &q));
        say("  end of a wrong descriptor: %u, of none: %u", dereg(1, L"nosuch"), dereg(1, NULL));
    }
    if ((recon = fn("dhcpcsvc.dll", "DhcpNotifyMediaReconnected")) != NULL) say("DhcpNotifyMediaReconnected of nothing: %u, of no adapter: %u", recon(NULL), recon(L"{12345678-0000-0000-0000-000000000000}"));
    { DWORD (WINAPI *cache)(void *, WCHAR *, void *, DWORD, void *) = fn("dhcpcsvc.dll", "DhcpRequestCachedParams"); DWORD (WINAPI *ven)(DWORD, WCHAR *, void *, DWORD, void *, DWORD *) = fn("dhcpcsvc.dll", "DhcpSetMSFTVendorSpecificOptions");
      struct { ULONG flags, id; BOOL vendor; BYTE *data; DWORD n; } o; ZeroMemory(&o, sizeof(o)); o.id = 1;
      if (cache) say("DhcpRequestCachedParams: reserved %u, no adapter named %u, no options %u, unknown adapter %u", cache(&o, L"{1}", NULL, 1, &o), cache(NULL, NULL, NULL, 1, &o), cache(NULL, L"{1}", NULL, 0, NULL), cache(NULL, L"{12345678-0000-0000-0000-000000000000}", NULL, 1, &o));
      if (ven) for (i = 0; i < 5; i++) { n = 77; e = ven(i, L"{12345678-0000-0000-0000-000000000000}", NULL, 0, NULL, &n); say("DhcpSetMSFTVendorSpecificOptions(%d) of an unknown adapter, nothing: %u; ", i, e); e = ven(i, NULL, NULL, 1, &o, &n); say("  of none: %u", e); } }
}

/* ---- authz ---- */

typedef struct { DWORD f; WCHAR *name, *msg, *xml, *acc, *exe; void *r; DWORD n; struct { WCHAR *s; DWORD o; } t[2]; } SRC;

static void list(BOOL (WINAPI *en)(DWORD, void *, DWORD *, DWORD *), const char *when)
{
    static BYTE b[20000]; DWORD c = 77, l = 0, i; BOOL ok; SRC *s = (SRC *)b; DWORD e;
    SetLastError(0); ok = en(0, NULL, &c, &l); e = GetLastError(); say("%s: AuthzEnumerateSecurityEventSources, no room: %d, error %u, some length %d", when, ok, ok ? 0 : e, l != 0);
    l = sizeof(b); c = 77; SetLastError(0); ok = en(0, b, &c, &l); e = GetLastError(); say("  %d, error %u, %u of them", ok, ok ? 0 : e, c);
    for (i = 0; ok && i < c && i < 1; i++) say("  first: flags %X '%ls' message '%ls' schema '%ls' access '%ls' program '%ls' objects %u", s->f, s->name ? s->name : L"-", s->msg ? s->msg : L"-", s->xml ? s->xml : L"-", s->acc ? s->acc : L"-", s->exe ? s->exe : L"-", s->n);
}

static void auth(void)
{
    BOOL (WINAPI *en)(DWORD, void *, DWORD *, DWORD *) = fn("authz.dll", "AuthzEnumerateSecurityEventSources"); BOOL (WINAPI *in)(DWORD, SRC *) = fn("authz.dll", "AuthzInstallSecurityEventSource"), (WINAPI *un)(DWORD, const WCHAR *) = fn("authz.dll", "AuthzUninstallSecurityEventSource");
    BOOL (WINAPI *rg)(DWORD, const WCHAR *, HANDLE *) = fn("authz.dll", "AuthzRegisterSecurityEventSource"), (WINAPI *ur)(DWORD, HANDLE *) = fn("authz.dll", "AuthzUnregisterSecurityEventSource"); BOOL (__cdecl *rp)(DWORD, HANDLE, DWORD, void *, DWORD, ...) = fn("authz.dll", "AuthzReportSecurityEvent");
    BOOL (WINAPI *fp)(DWORD, HANDLE, DWORD, void *, void *) = fn("authz.dll", "AuthzReportSecurityEventFromParams"), (WINAPI *q)(DWORD, void *, WCHAR *, DWORD, void *, DWORD *) = fn("authz.dll", "AuthziQueryAuditPolicy"), (WINAPI *sp)(DWORD, void *, WCHAR *, void *) = fn("authz.dll", "AuthziSetAuditPolicy");
    SRC s; HANDLE h = NULL; HKEY k; LONG e; DWORD n; BYTE b[400];
#define OK(w, x) do { BOOL r_; SetLastError(0); r_ = (x); say("%s: %d, error %u", w, r_, r_ ? 0 : GetLastError()); } while (0)
    if (!en || !in || !un || !rg || !ur || !rp || !fp || !q || !sp) return;
    list(en, "at start");
    ZeroMemory(&s, sizeof(s)); OK("install, no name", in(0, &s)); s.name = L"Sp3Test"; OK("install, a name alone", in(0, &s)); OK("remove it", un(0, L"Sp3Test"));
    s.msg = L"C:\\msg.dll"; s.exe = L"C:\\nosuch\\sp3more.exe"; s.f = 1; OK("install flags 1 and a program", in(0, &s)); OK("install again", in(0, &s)); s.f = 8; s.name = L"Sp3Test2"; OK("install unknown flags in it", in(0, &s)); OK("install unknown flags beside it", (s.f = 1, in(1, &s)));
    list(en, "installed");
    e = RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SYSTEM\\CurrentControlSet\\Services\\EventLog\\Security\\Sp3Test", 0, KEY_READ, &k); say("the key: %d", e);
    if (!e) { char v[64]; BYTE d[256]; DWORD i, vl, dl, ty; for (i = 0; vl = 64, dl = 256, !RegEnumValueA(k, i, v, &vl, NULL, &ty, d, &dl); i++) { say("  value %s, type %u, %u bytes", v, ty, dl); if (ty == 4) say("    %X", *(DWORD *)d); } RegCloseKey(k); }
    OK("register another name", rg(0, L"nosuch", &h)); OK("register, no place", rg(0, L"Sp3Test", NULL)); OK("register, not the program it names", rg(0, L"Sp3Test", &h));
    if (!h) h = NULL; OK("report to no source", rp(0, h, 5, NULL, 0)); OK("report from parameters to no source", fp(0, h, 5, NULL, NULL)); OK("unregister none", ur(0, &h));
    OK("remove", un(0, L"Sp3Test")); OK("remove again", un(0, L"Sp3Test")); OK("remove the second", un(0, L"Sp3Test2")); OK("remove nothing", un(0, NULL)); list(en, "removed");
    n = 0; OK("AuthziQueryAuditPolicy, flags 0", q(0, NULL, NULL, 0, NULL, &n)); n = sizeof(b); OK("AuthziQueryAuditPolicy, flags 1", q(1, NULL, NULL, 0, b, &n)); OK("AuthziSetAuditPolicy, flags 0", sp(0, NULL, NULL, NULL));
}

/* ---- the others ---- */

static void misc(void)
{
    DWORD (WINAPI *ex)(const char *, DWORD, char *, DWORD *) = fn("wininet.dll", "_GetFileExtensionFromUrl"); HRESULT (WINAPI *cf)(const GUID *, DWORD *, DWORD *) = fn("urlmon.dll", "CompatFlagsFromClsid"), (WINAPI *hv)(void); BOOL (WINAPI *bv)(void); LONG (WINAPI *lh)(HANDLE); LONG (WINAPI *ips)(HKEY, DWORD, DWORD);
    static const char *const url[] = { "http://a/b/c.htm", "http://a/b/c.htm?x=1.txt", "http://a/b.d/c", "http://a/b/c.tar.gz#x.y", "http://a/b/c.", "http://a/", "c.txt", "http://a.com", "http://a/x.averyveryverylongextension", "http://a/b/x.cgi?y.gif", "http://a/b/x.asp/more.txt", "" };
    static const DWORD room[] = { 260, 5, 4, 1, 0 }; int i, k; char o[300]; DWORD n, e, m; BOOL (WINAPI *q)(const WCHAR *, const WCHAR *, DWORD *, void *, DWORD *); BOOL ok; BYTE b[64];

    if (ex) for (i = 0; i < 12; i++) for (k = 0; k < 5; k++) { o[0] = 'z'; o[1] = 0; n = room[k]; e = ex(url[i], 0, o, &n); say("_GetFileExtensionFromUrl('%s', %u): %u, length %u, '%s'", url[i], room[k], e, n, o); }
    if (ex) { n = 260; o[0] = 'z'; o[1] = 0; e = ex(url[0], 1, o, &n); say("  flags 1: %u, %u, '%s'", e, n, o); }
    if (cf) { static const GUID ids[] = { { 0xD27CDB6E, 0xAE6D, 0x11CF, { 0x96, 0xB8, 0x44, 0x45, 0x53, 0x54, 0, 0 } }, { 0x8856F961, 0x340A, 0x11D0, { 0xA9, 0x6B, 0, 0xC0, 0x4F, 0xD7, 0x05, 0xA2 } }, { 0x12345678, 0, 0, { 0 } } };
        for (i = 0; i < 3; i++) { n = m = 0x7777; e = cf(&ids[i], &n, &m); say("CompatFlagsFromClsid(%08X): %08X, %X, %X", ids[i].Data1, e, n, m); } }
    if ((hv = fn("urlmon.dll", "CoInternetFeatureSettingsChanged")) != NULL) say("CoInternetFeatureSettingsChanged: %08X", hv());
    fn("urlmon.dll", "InstallFlash");
    if ((bv = fn("regapi.dll", "RegIsMachineInHelpMode")) != NULL) say("RegIsMachineInHelpMode: %d", (BOOL)(BYTE)bv());
    if ((bv = fn("syssetup.dll", "SetupIsPnpRebootRequired")) != NULL) say("SetupIsPnpRebootRequired: %d", bv());
    if ((bv = fn("ddraw.dll", "CheckFullscreen")) != NULL) say("CheckFullscreen: %d", bv());
    if ((lh = fn("advapi32.dll", "ElfFlushEventLog")) != NULL) { HANDLE (WINAPI *op)(const char *, const char *) = fn("advapi32.dll", "OpenEventLogA"); HANDLE h = op(NULL, "Application"); say("ElfFlushEventLog of nothing: %08X, of a log %d: %08X", lh(NULL), h != NULL, lh(h)); }
    if ((ips = fn("polstore.dll", "IPSecChooseDriverBootMode")) != NULL) for (i = 0; i < 5; i++) for (k = 0; k < 4; k++) {
        HKEY key; LONG r = ips(HKEY_LOCAL_MACHINE, i, k); n = 77; m = 4; e = RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SYSTEM\\CurrentControlSet\\Services\\IPSec", 0, KEY_READ, &key); if (!e) { e = RegQueryValueExA(key, "OperationMode", NULL, NULL, (BYTE *)&n, &m); RegCloseKey(key); }
        say("IPSecChooseDriverBootMode(%d, %d): %d; OperationMode: %d, %d", i, k, r, e, n); }
    if ((q = fn("kernel32.dll", "BaseQueryModuleData")) != NULL) { static const WCHAR *const nm[] = { L"AuthorizedCDFPrefix", L"nosuch", NULL }; WCHAR w[MAX_PATH]; GetModuleFileNameW(NULL, w, MAX_PATH);
        for (i = 0; i < 3; i++) { n = sizeof(b); m = 77; SetLastError(0); ok = (BYTE)q(w, nm[i], &m, b, &n); say("BaseQueryModuleData(this, %ls): %d, type %u, length %u", nm[i] ? nm[i] : L"nothing", ok, m, n); } say("  of nothing: %d", (BYTE)q(NULL, nm[0], &m, b, &n)); }
    if ((q = fn("apphelp.dll", "ApphelpQueryModuleData")) != NULL) say("ApphelpQueryModuleData of no file: %d", (n = sizeof(b), (BYTE)q(L"C:\\nosuch.exe", L"x", &m, b, &n)));
    fn("kernel32.dll", "BasepCheckWinSaferRestrictions"); fn("kernel32.dll", "CreateProcessInternalWSecure"); fn("advapi32.dll", "CreateProcessAsUserSecure");
    { void (WINAPI *cps)(void) = (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "CreateProcessInternalWSecure"); if (cps) { cps(); say("CreateProcessInternalWSecure: back"); } cps = (void *)GetProcAddress(LoadLibraryA("advapi32.dll"), "CreateProcessAsUserSecure"); if (cps) { cps(); say("CreateProcessAsUserSecure: back"); } }
    { BOOL (WINAPI *en)(DWORD, void *, void *, void *) = fn("cryptnet.dll", "I_CryptNetEnumUrlCacheEntry"); if (en) { SetLastError(0); ok = en(0, NULL, NULL, NULL); say("I_CryptNetEnumUrlCacheEntry: %d, error %u", ok, GetLastError()); } }
    { HRESULT (WINAPI *xf)(HANDLE) = fn("userenv.dll", "CheckXForestLogon"); HANDLE t; if (xf && OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE | TOKEN_IMPERSONATE, &t)) say("CheckXForestLogon: %08X, of nothing %08X", xf(t), xf(NULL)); }
    { void (WINAPI *f1)(void *) = fn("adsldpc.dll", "LdapTypeFreeLdapModList"), (WINAPI *f2)(void *) = fn("adsldpc.dll", "LdapTypeFreeLdapModObject"); (void)f1; (void)f2; }
    { BOOL (WINAPI *bid)(HANDLE *, int, const WCHAR *, DWORD, UINT_PTR **, void *, void *, void *, void *) = fn("odbc32.dll", "DllBidEntryPoint"); HANDLE h = (HANDLE)77; UINT_PTR *c = NULL; if (bid) { ok = bid(&h, 9210, L"x", 0, &c, NULL, NULL, NULL, NULL); say("DllBidEntryPoint: %d, handle changed %d", ok, h != (HANDLE)77); } }
    fn("wintrust.dll", "WTHelperCertCheckValidSignature"); fn("spoolss.dll", "LoadDriverWithVersion"); fn("rasapi32.dll", "DwRasRefreshKerbScCreds"); fn("rasman.dll", "RasRefreshKerbCreds"); fn("rasman.dll", "RasStartPPPRenegotiation");
    { DWORD (WINAPI *nap)(void *, void *) = fn("rasapi32.dll", "RasGetNapStatus"); DWORD st[64]; if (nap) { ZeroMemory(st, sizeof(st)); say("RasGetNapStatus(nothing, nothing): %u", nap(NULL, NULL)); st[0] = sizeof(st); say("  of no connection, a wrong size: %u", nap(NULL, st)); } }
}

void __cdecl start(void)
{
    char *c = GetCommandLineA(), q = *c == '"' ? '"' : ' ';
    g_out = GetStdHandle(STD_OUTPUT_HANDLE); SetUnhandledExceptionFilter(ended); SetErrorMode(3);
    if (q == '"') c++; while (*c && *c != q) c++; if (q == '"' && *c) c++; while (*c == ' ') c++;
    switch (*c) { case 'g': gdi(); break; case 't': streams(); break; case 'o': { HRESULT (WINAPI *ci)(void *) = fn("ole32.dll", "CoInitialize"); if (ci) ci(NULL); com(); break; } case 'n': net(); break; case 'x': auth(); break; case 'm': misc(); break; default: say("sp3more g|t|o|n|x|m"); }
    say("end"); ExitProcess(0);
}
