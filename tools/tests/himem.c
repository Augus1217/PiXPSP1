// himem.c: fills most of the memory of a machine and checks it, for memory above 1 GB on the 32-bit port and the SD driver's
// transfers to and from it (2026-12-29).
//   himem MB [ROUNDS [PROCESSES]]   PROCESSES (2) share MB between them, four threads each: every page gets a pattern of its
//                                   address, process and round, and is read back; then 32 MB go through a file, uncached and
//                                   cached, and come back; then code is written to pages, run, and written again
// Prints and appends to C:\himem.txt; exit code: the number of errors.
//   cl himem.c kernel32.lib
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

#define PAGE 4096
#define THREADS 4
#define FILEMB 32
static ULONG *g_Base; static ULONG g_Pages, g_Round, g_Id; static volatile LONG g_Errors;

static void Say(const char *f, ULONG a, ULONG b, ULONG c, ULONG d)
{
    char s[300]; DWORD n; HANDLE h; int l = _snprintf(s, sizeof(s), f, g_Id, a, b, c, d);
    printf("%s", s); fflush(stdout);
    h = CreateFileA("C:\\himem.txt", FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, FILE_FLAG_WRITE_THROUGH, NULL);
    if (h != INVALID_HANDLE_VALUE) { WriteFile(h, s, l, &n, NULL); CloseHandle(h); }
}
#define PATTERN(p, w) ((ULONG)((p) * 0x9E3779B1u) ^ ((w) * 0x01000193u) ^ (g_Round << 24) ^ (g_Id << 16))

static DWORD WINAPI Fill(void *a)
{
    ULONG t = (ULONG)(ULONG_PTR)a, p, w;
    for (p = t; p < g_Pages; p += THREADS) for (w = 0; w < PAGE / 4; w++) g_Base[p * (PAGE / 4) + w] = PATTERN(p, w);
    return 0;
}
static DWORD WINAPI Check(void *a)
{
    ULONG t = ((ULONG)(ULONG_PTR)a + 1) % THREADS, p, w;    // another thread's pages than those it filled
    for (p = t; p < g_Pages; p += THREADS) for (w = 0; w < PAGE / 4; w++)
        if (g_Base[p * (PAGE / 4) + w] != PATTERN(p, w)) {
            if (InterlockedIncrement(&g_Errors) < 10) Say("%lu: page %lx word %lx is %08lx, not %08lx\r\n", p, w, g_Base[p * (PAGE / 4) + w], PATTERN(p, w));
            break;
        }
    return 0;
}
static void All(LPTHREAD_START_ROUTINE f)
{
    HANDLE h[THREADS]; ULONG i; DWORD id;
    for (i = 0; i < THREADS; i++) h[i] = CreateThread(NULL, 0, f, (void *)(ULONG_PTR)i, 0, &id);
    WaitForMultipleObjects(THREADS, h, TRUE, INFINITE);
    for (i = 0; i < THREADS; i++) CloseHandle(h[i]);
}
static void Files(DWORD flags)
{
    char n[60]; HANDLE h; ULONG i, bytes = FILEMB << 20, first = g_Pages - (FILEMB << 8), chunk = 256 << 10; DWORD d; char *from, *to;
    sprintf(n, "C:\\himem%lu.tmp", g_Id); from = (char *)&g_Base[first * (PAGE / 4)];
    to = VirtualAlloc(NULL, bytes, MEM_COMMIT, PAGE_READWRITE);
    if (to == NULL) { Say("%lu: no buffer (%lu)\r\n", GetLastError(), 0, 0, 0); g_Errors++; return; }
    h = CreateFileA(n, GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, flags, NULL);
    if (h == INVALID_HANDLE_VALUE) { Say("%lu: no file (%lu)\r\n", GetLastError(), 0, 0, 0); g_Errors++; VirtualFree(to, 0, MEM_RELEASE); return; }
    for (i = 0; i < bytes; i += chunk) if (!WriteFile(h, from + i, chunk, &d, NULL) || d != chunk) { Say("%lu: write at %lx failed (%lu)\r\n", i, GetLastError(), 0, 0); g_Errors++; break; }
    SetFilePointer(h, 0, NULL, FILE_BEGIN);
    for (i = 0; i < bytes; i += chunk) if (!ReadFile(h, to + i, chunk, &d, NULL) || d != chunk) { Say("%lu: read at %lx failed (%lu)\r\n", i, GetLastError(), 0, 0); g_Errors++; break; }
    CloseHandle(h); DeleteFileA(n);
    for (i = 0; i < bytes; i += PAGE) if (memcmp(from + i, to + i, PAGE)) { if (InterlockedIncrement(&g_Errors) < 10) Say("%lu: file differs at %lx (flags %lx)\r\n", i, flags, 0, 0); }
    VirtualFree(to, 0, MEM_RELEASE);
}
static void Code(void)
{
    ULONG p, n = 0, v, r; DWORD old; BYTE *c = VirtualAlloc(NULL, 256 * PAGE, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    if (c == NULL) { g_Errors++; return; }
    for (r = 0; r < 4; r++) for (p = 0; p < 256; p++) {
        v = (p + r * 37) & 0xFF;
#if defined(_M_ARM64) || defined(_ARM64_)
        ((ULONG *)(c + p * PAGE))[0] = 0x52800000 | (v << 5); ((ULONG *)(c + p * PAGE))[1] = 0xD65F03C0;   // mov w0,#v; ret
        FlushInstructionCache(GetCurrentProcess(), c + p * PAGE, 8); n += ((ULONG (*)(void))(c + p * PAGE))() != v;
#else
        ((USHORT *)(c + p * PAGE))[0] = (USHORT)(0x2000 | v); ((USHORT *)(c + p * PAGE))[1] = 0x4770;       // movs r0,#v; bx lr
        FlushInstructionCache(GetCurrentProcess(), c + p * PAGE, 4); n += ((ULONG (*)(void))(c + p * PAGE + 1))() != v;
#endif
    }
    if (n) { Say("%lu: %lu runs of new code gave an old result\r\n", n, 0, 0, 0); g_Errors += n; }
    VirtualFree(c, 0, MEM_RELEASE);
}
int main(int argc, char **argv)
{
    ULONG mb = argc > 1 ? atoi(argv[1]) : 256, rounds = argc > 2 ? atoi(argv[2]) : 2, procs = argc > 3 ? atoi(argv[3]) : 2, i, r;
    MEMORYSTATUS m; DWORD t, code, sum = 0; HANDLE h[16]; STARTUPINFOA si; PROCESS_INFORMATION pi; char line[MAX_PATH + 80], me[MAX_PATH];
    if (argc > 4) {
        g_Id = atoi(argv[4]); g_Pages = mb << 8;
        g_Base = VirtualAlloc(NULL, (SIZE_T)mb << 20, MEM_COMMIT, PAGE_READWRITE);
        if (g_Base == NULL) { Say("%lu: %lu MB not allocated (%lu)\r\n", mb, GetLastError(), 0, 0); return 1; }
        for (r = 0; r < rounds; r++) {
            t = GetTickCount(); g_Round = r; All(Fill);
            m.dwLength = sizeof(m); GlobalMemoryStatus(&m);
            All(Check); Files(FILE_FLAG_NO_BUFFERING | FILE_FLAG_WRITE_THROUGH); Files(0); Code(); All(Check);
            Say("%lu: round %lu, %lu MB free when full, %lu errors, %lu ms\r\n", r, (ULONG)(m.dwAvailPhys >> 20), g_Errors, GetTickCount() - t);
        }
        return g_Errors > 255 ? 255 : g_Errors;
    }
    m.dwLength = sizeof(m); GlobalMemoryStatus(&m);
    Say("%lu: himem: %lu MB of memory, %lu free; %lu MB in %lu processes\r\n", (ULONG)(m.dwTotalPhys >> 20), (ULONG)(m.dwAvailPhys >> 20), mb, procs);
    GetModuleFileNameA(NULL, me, sizeof(me)); if (procs > 16) procs = 16;
    for (i = 0; i < procs; i++) {
        ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si); sprintf(line, "\"%s\" %lu %lu %lu %lu", me, mb / procs, rounds, procs, i + 1);
        if (!CreateProcessA(NULL, line, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) { Say("%lu: no process (%lu)\r\n", GetLastError(), 0, 0, 0); return 1; }
        CloseHandle(pi.hThread); h[i] = pi.hProcess;
    }
    for (i = 0; i < procs; i++) { WaitForSingleObject(h[i], INFINITE); GetExitCodeProcess(h[i], &code); sum += code; CloseHandle(h[i]); }
    Say(sum ? "%lu: himem: FAILED, %lu errors\r\n" : "%lu: himem: passed, %lu errors\r\n", sum, 0, 0, 0);
    return (int)sum;
}
