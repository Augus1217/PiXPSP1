/*
 * bstrlock.c: the loader lock against the lock of oleaut32's cache of strings (the port's oleaut32 is Wine's). A thread
 * that has the loader lock, as the DllMain of a DLL being loaded has, allocates a string; another frees one at that
 * moment. Until 2026-12-30 the one that freed looked up a function of ntdll.dll inside the lock of the cache, the first
 * time a module asked for a debug channel (winecrt0, load_func), which needs the loader lock: each waited for the
 * other. So the service host of the firewall stopped at the first start of an ARM64 system with the firewall on
 * (ipnathlp.dll loads a type library in its DllMain; System Restore freed a string), and the logon with it.
 * Says "no deadlock" or "DEADLOCK"; a process of its own each run, since only the first look matters. No C run-time.
 */
#include <windows.h>
#include <oleauto.h>

LONG NTAPI LdrLockLoaderLock(ULONG Flags, ULONG *State, ULONG_PTR *Cookie);
LONG NTAPI LdrUnlockLoaderLock(ULONG Flags, ULONG_PTR Cookie);

static HANDLE g_out, g_held, g_ready;
static BSTR g_first;
static void say(const char *s) { DWORD n; WriteFile(g_out, s, lstrlenA(s), &n, NULL); WriteFile(g_out, "\r\n", 2, &n, NULL); }

static DWORD WINAPI holder(void *p)
{
    ULONG_PTR cookie = 0; BSTR b;
    LdrLockLoaderLock(0, NULL, &cookie);
    SetEvent(g_held);
    Sleep(1500);                        /* the other is inside the cache's lock by now, or through it */
    b = SysAllocString(L"with the loader lock");
    SysFreeString(b);
    LdrUnlockLoaderLock(0, cookie);
    return 0;
}

static DWORD WINAPI other(void *p)
{
    SetEvent(g_ready);
    WaitForSingleObject(g_held, INFINITE);
    SysFreeString(g_first);             /* the first string this process frees */
    return 0;
}

void __cdecl start(void)
{
    HANDLE t[2]; DWORD id, w;
    g_out = GetStdHandle(STD_OUTPUT_HANDLE);
    g_held = CreateEventW(NULL, TRUE, FALSE, NULL);
    g_ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    g_first = SysAllocString(L"the first string");
    /* (the one that frees first, and waiting: a thread does not start while another has the loader lock) */
    t[1] = CreateThread(NULL, 0, other, NULL, 0, &id);
    WaitForSingleObject(g_ready, INFINITE);
    t[0] = CreateThread(NULL, 0, holder, NULL, 0, &id);
    w = WaitForMultipleObjects(2, t, TRUE, 15000);
    say(w == WAIT_TIMEOUT ? "DEADLOCK: the loader lock and the lock of the string cache" : "no deadlock");
    say("end");
    ExitProcess(w == WAIT_TIMEOUT);     /* (the two threads go with the process) */
}
