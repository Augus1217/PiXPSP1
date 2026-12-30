/*
 * dhcppipe.c: requests to the DHCP client's pipe of the newer functions (ported/net/dhcp/client/nt/sp3.c) that the
 * functions of dhcpcsvc.dll would never send: what the service makes of them, and that it is still there afterwards.
 * For the port alone (Service Pack 3 has RPC there). As an administrator; a line for each answer. No C run-time.
 */
#include <windows.h>
#pragma function(memset)
void *__cdecl memset(void *p, int c, size_t n) { char volatile *b = p; while (n--) *b++ = (char)c; return p; }
#pragma function(memcpy)
void *__cdecl memcpy(void *p, const void *q, size_t n) { char volatile *b = p; const char *c = q; while (n--) *b++ = *c++; return p; }

static HANDLE g_out;
static void say(const char *f, ...) { char b[1024]; DWORD n; va_list a; va_start(a, f); n = wvsprintfA(b, f, a); va_end(a); WriteFile(g_out, b, n, &n, NULL); WriteFile(g_out, "\r\n", 2, &n, NULL); }

typedef struct { DWORD Room, OpCode, Operation, NameSize, ClassSize, Count; } REQUEST;
typedef struct { DWORD Id, IsVendor, Size; } OPTION;
typedef struct { DWORD Status, Size; BYTE Data[0x400]; } REPLY;

static WCHAR g_adapter[100];

/* one request: the name of the adapter, a class, n options each said to have data of size bytes (-1: none), of which
   sent are there (4 at most; as many as said, if not given); the status */
static DWORD ask2(DWORD opcode, DWORD operation, const WCHAR *name, const char *cls, DWORD n, DWORD id, DWORD size, DWORD sent, REPLY *r)
{
    static BYTE b[2000]; REQUEST *q = (REQUEST *)b; BYTE *p = (BYTE *)(q + 1); OPTION o; DWORD i, got = 0;
    memset(r, 0, sizeof(*r));
    q->Room = 0x400; q->OpCode = opcode; q->Operation = operation; q->Count = n;
    q->NameSize = name ? lstrlenW(name) * sizeof(WCHAR) : 0; memcpy(p, name, q->NameSize); p += q->NameSize;
    q->ClassSize = cls ? lstrlenA(cls) : 0; memcpy(p, cls, q->ClassSize); p += q->ClassSize;
    for (i = 0; i < n; i++) {
        o.Id = id + i; o.IsVendor = 0; o.Size = size; memcpy(p, &o, sizeof(o)); p += sizeof(o);
        memset(p, 'x', sent); p += sent;
    }
    if (!CallNamedPipeW(L"\\\\.\\pipe\\DhcpClientState", b, (DWORD)(p - b), r, sizeof(*r), &got, 20000)) return 100000 + GetLastError();
    return got < 8 ? 200000 : r->Status;
}

static DWORD ask(DWORD opcode, DWORD operation, const WCHAR *name, const char *cls, DWORD n, DWORD id, DWORD size, REPLY *r)
{
    return ask2(opcode, operation, name, cls, n, id, size, size == (DWORD)-1 ? 0 : min(size, 4), r);
}

void __cdecl start(void)
{
    REPLY r; HKEY k; DWORD i, e, n; WCHAR w[100];
    g_out = GetStdHandle(STD_OUTPUT_HANDLE);
    /* an adapter the service knows: the interfaces of TCP/IP are named as its adapters */
    if (!RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters\\Interfaces", 0, KEY_READ, &k)) {
        for (i = 0; !g_adapter[0]; i++) { n = 100; if (RegEnumKeyExW(k, i, w, &n, 0, 0, 0, 0)) break; if (ask(1, 2, w, NULL, 0, 0, 0, &r) != 2) lstrcpyW(g_adapter, w); }
        RegCloseKey(k);
    }
    say("an adapter of the service: %d", g_adapter[0] != 0);
    e = ask(6, 0, NULL, NULL, 0, 0, 0, &r); say("adapters: %u, some %d", e, r.Size != 0);
    e = ask(1, 2, g_adapter, NULL, 0, 0, 0, &r); say("room: %u, %d bytes of answer", e, r.Size);
    e = ask(1, 1, g_adapter, NULL, 1, 250, (DWORD)-1, &r); say("add an option without data: %u", e);
    e = ask(1, 1, g_adapter, "pixp", 2, 250, (DWORD)-1, &r); say("add two of a class without data: %u", e);
    e = ask(1, 0, g_adapter, NULL, 1, 250, 4, &r); say("operation 0: %u", e);
    e = ask(1, 9, g_adapter, NULL, 1, 250, 4, &r); say("operation 9: %u", e);
    e = ask2(1, 1, g_adapter, NULL, 1, 250, 5000, 4, &r); say("an option longer than the request: %u", e);
    e = ask2(1, 1, g_adapter, NULL, 1, 250, 0xfffffff0, 4, &r); say("and one nearly as long as all memory: %u", e);
    e = ask(2, 0, g_adapter, NULL, 1, 250, (DWORD)-1, &r); say("ask for one that is not there: %u, %d bytes of answer", e, r.Size);
    /* of a class: added twice it is there once, and it goes when it is taken away; twice over, for the count of the class */
    for (i = 0; i < 2; i++) {
        e = ask(1, 1, g_adapter, "pixp", 1, 251, 4, &r); say("add one of a class: %u", e);
        e = ask(1, 2, g_adapter, NULL, 0, 0, 0, &r); n = e ? 0 : *(DWORD *)r.Data;
        e = ask(1, 1, g_adapter, "pixp", 1, 251, 4, &r); say("add it again: %u", e);
        e = ask(1, 2, g_adapter, NULL, 0, 0, 0, &r); say("the room is the same: %d", !e && n == *(DWORD *)r.Data);
        e = ask(1, 3, g_adapter, "pixp", 1, 251, (DWORD)-1, &r); say("take it away: %u", e);
        e = ask(1, 3, g_adapter, "pixp", 1, 251, (DWORD)-1, &r); say("and again: %u", e);
    }
    /* without a class: that of the adapter, if it has one */
    e = ask(1, 1, g_adapter, NULL, 1, 252, 4, &r); say("add one without a class: %u", e);
    e = ask(1, 3, g_adapter, NULL, 1, 252, (DWORD)-1, &r); say("take it away: %u", e);
    e = ask(6, 0, NULL, NULL, 0, 0, 0, &r); say("adapters, at the end: %u, some %d", e, r.Size != 0);
    say("end"); ExitProcess(0);
}
