/*
 * tlstest.c: the thread local storage of a DLL that is loaded while the process runs, which the loader of the
 * port gives it (XP's own does not; ntdll, LdrpAddDynamicTls) and, since 2026-12-31, takes back when the DLL is
 * unloaded. Before that the storage of an unloaded DLL stayed in the loader's list: after LoadLibrary and
 * FreeLibrary every new thread copied its first values from memory that was no longer there and faulted as it
 * started, and the 17th load of such a DLL failed for want of an index.
 *   1. tlsdll.dll is loaded; this thread and a new one read the first value, each its own copy;
 *   2. it is unloaded, and a thread is started (the fault of before);
 *   3. 40 times loaded and unloaded (the indices of before were 16), a thread each time, the value right each time.
 * Says "ok" or what went wrong; tlsdll.dll beside it. No C run-time.
 */
#include <windows.h>

static HANDLE g_out;
static void say(const char *s) { DWORD n; WriteFile(g_out, s, lstrlenA(s), &n, NULL); WriteFile(g_out, "\r\n", 2, &n, NULL); }

typedef int (*VALUE)(void);
typedef void (*SET)(int);
static VALUE g_get;
static volatile LONG g_seen, g_ran;

static DWORD WINAPI reader(void *p) { g_seen = g_get ? g_get() : 0; g_ran = 1; return 0; }

static int thread(void)                 /* a thread that reads the value, or just runs; 0 if it did not end in time */
{
    HANDLE t; DWORD w;
    g_ran = 0; g_seen = 0;
    t = CreateThread(NULL, 0, reader, NULL, 0, NULL);
    if (t == NULL) return 0;
    w = WaitForSingleObject(t, 10000);
    CloseHandle(t);
    return w == WAIT_OBJECT_0 && g_ran;
}

void entry(void)
{
    const int first = 0x5A5A1234 + 3;
    HMODULE m; SET set; int i;

    g_out = GetStdHandle(STD_OUTPUT_HANDLE);
    m = LoadLibraryA("tlsdll.dll");
    if (m == NULL) { say("tlstest: tlsdll.dll does not load"); ExitProcess(2); }
    g_get = (VALUE)GetProcAddress(m, "TlsValue"); set = (SET)GetProcAddress(m, "TlsSet");
    if (g_get == NULL || set == NULL) { say("tlstest: no exports"); ExitProcess(2); }
    if (g_get() != first) { say("tlstest: THE FIRST VALUE IS WRONG IN THE THREAD THAT LOADED"); ExitProcess(1); }
    set(77);
    if (!thread() || g_seen != first) { say("tlstest: A NEW THREAD DID NOT GET ITS OWN FIRST VALUE"); ExitProcess(1); }
    if (g_get() != 77 + 3) { say("tlstest: THE VALUE SET WAS LOST"); ExitProcess(1); }
    g_get = NULL; FreeLibrary(m);
    if (!thread()) { say("tlstest: A THREAD STARTED AFTER THE UNLOAD DID NOT RUN"); ExitProcess(1); }
    for (i = 0; i < 40; i += 1) {
        m = LoadLibraryA("tlsdll.dll");
        if (m == NULL) { say("tlstest: A LATER LOAD FAILED (no index left?)"); ExitProcess(1); }
        g_get = (VALUE)GetProcAddress(m, "TlsValue");
        if (g_get() != first || !thread() || g_seen != first) { say("tlstest: A LATER LOAD HAS WRONG VALUES"); ExitProcess(1); }
        g_get = NULL; FreeLibrary(m);
        if (!thread()) { say("tlstest: A THREAD AFTER A LATER UNLOAD DID NOT RUN"); ExitProcess(1); }
    }
    say("tlstest: ok");
    ExitProcess(0);
}
