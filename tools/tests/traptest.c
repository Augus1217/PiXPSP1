/*
 * traptest.c: things a program can do to the kernel's trap handling, found by the review of 2026-12-30
 * (kernel/ke/arm, kernel/ke/arm64). One a run, since the first two stopped or held the system before the fixes:
 *
 *   traptest teb    the register NtCurrentTeb reads (x18; TPIDRURW on 32 bits) is the program's to write, and the
 *                   kernel reads the same register. It is pointed at a copy of the TEB and a call is made that has
 *                   win32k set the last error: the kernel has to write to the TEB of the thread, not to the copy.
 *   traptest bkpt   a breakpoint instruction in the last two bytes of a page with nothing behind it (32 bits: the
 *                   kernel read four bytes there, and stopped). The program has to get its breakpoint exception.
 *   traptest xn     a jump to the shared data page, which is not executable (32 bits: the fault was taken for a
 *                   translation that was missing, filled again and taken again, without end). The program has to
 *                   get an access violation.
 *
 *                   (ARM64 has no pages a program can read and not execute, as XP SP1 has none on an x86:
 *                   nothing to show there, and it says so.)
 *   traptest probe  a system service given an address it cannot write, 200,000 times: each ends in an exception
 *                   handler of the kernel, which continues through the restore of a context record (the record
 *                   was read after the stack pointer had left it behind). It has to answer "access violation"
 *                   each time; this one can only fail by chance, so it is a regression run and not a proof.
 *
 *   traptest clock  asks for a clock of one millisecond (NtSetTimerResolution) and times a hundred waits of one
 *                   millisecond: about 200 ms with it, 1000 to 2000 with the ten milliseconds the ARM64 HAL had
 *                   alone until 2026-12-30. Says what it measured, and "ok" below 500.
 *
 *   traptest div    an integer division by zero: the program has to get the exception for it (C0000094). On 32
 *                   bits the division is a helper of the run-time, which went on with 0 until 2026-12-31.
 *
 * Each says "ok" or what went wrong. No C run-time.
 */
#include <windows.h>
#if defined(_M_ARM64)
#include <intrin.h>
#endif

static HANDLE g_out;
static void say(const char *s) { DWORD n; WriteFile(g_out, s, lstrlenA(s), &n, NULL); WriteFile(g_out, "\r\n", 2, &n, NULL); }

static volatile LONG g_code, g_seen;

static void other(const char *what)                         /* "what: ANOTHER EXCEPTION c000001d, 1 seen" */
{
    char b[80]; const char *h = "0123456789abcdef"; int i, n;
    lstrcpyA(b, what); lstrcatA(b, ": ANOTHER EXCEPTION "); n = lstrlenA(b);
    for (i = 0; i < 8; i += 1) b[n + i] = h[((ULONG)g_code >> (28 - 4 * i)) & 15];
    b[n + 8] = ','; b[n + 9] = ' '; b[n + 10] = (char)('0' + (g_seen > 9 ? 9 : g_seen)); b[n + 11] = 0;
    lstrcatA(b, " seen");
    say(b);
}

static LONG CALLBACK handler(EXCEPTION_POINTERS *x)
{
    g_code = (LONG)x->ExceptionRecord->ExceptionCode;
    g_seen += 1;
#if defined(_M_ARM64)
    x->ContextRecord->Pc = x->ContextRecord->Lr;            /* as if the function called had returned */
#else
    x->ContextRecord->Pc = x->ContextRecord->Lr & ~1u;
#endif
    return EXCEPTION_CONTINUE_EXECUTION;
}

typedef ULONG_PTR (*SWAP)(ULONG_PTR);
typedef void (*CODE)(void);

static int teb(void)
{
#if defined(_M_ARM64)
    static const ULONG swap[] = { 0xAA1203E9, 0xAA0003F2, 0xAA0903E0, 0xD65F03C0 };  /* x0 <-> x18 */
    const SIZE_T size = 0x2000, error = 0x68;
#else
    static const USHORT swap[] = { 0xEE1D, 0x1F50, 0xEE0D, 0x0F50, 0x4608, 0x4770 }; /* r0 <-> TPIDRURW */
    const SIZE_T size = 0x1000, error = 0x34;
#endif
    BYTE *code = VirtualAlloc(NULL, 0x1000, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    BYTE *copy = VirtualAlloc(NULL, size, MEM_COMMIT, PAGE_READWRITE);
#if defined(_M_ARM64)
    BYTE *real = (BYTE *)__getReg(18);
#else
    BYTE *real = (BYTE *)NtCurrentTeb();
#endif
    SWAP f;
    ULONG_PTR old;
    int i, wrong = 0, right = 0;

    if (code == NULL || copy == NULL) { say("no memory"); return 2; }
    CopyMemory(code, swap, sizeof(swap));
    FlushInstructionCache(GetCurrentProcess(), code, sizeof(swap));
#if defined(_M_ARM64)
    f = (SWAP)code;
#else
    f = (SWAP)(code + 1);
#endif
    for (i = 0; i < 200; i += 1) {
        CopyMemory(copy, real, size);
        *(ULONG *)(copy + error) = 0;
        *(ULONG *)(real + error) = 0;
        old = f((ULONG_PTR)copy);
        GetDC((HWND)(ULONG_PTR)0x7FFE1234);                 /* no such window: win32k sets the last error */
        f(old);
        if (*(ULONG *)(copy + error) != 0) wrong += 1;
        if (*(ULONG *)(real + error) != 0) right += 1;
    }

    if (wrong != 0) { say("teb: THE KERNEL WROTE WHERE THE PROGRAM'S REGISTER POINTED"); return 1; }
    if (right != 200) { say("teb: no last error was set, nothing is shown"); return 2; }
    if (g_seen) { other("teb"); return 1; }               /* (an exception nobody expected) */
    say("teb: ok");
    return 0;
}

static int bkpt(void)
{
    BYTE *two = VirtualAlloc(NULL, 0x2000, MEM_RESERVE, PAGE_NOACCESS);
    BYTE *page = two ? VirtualAlloc(two, 0x1000, MEM_COMMIT, PAGE_EXECUTE_READWRITE) : NULL;
    CODE f;

    if (page == NULL) { say("no memory"); return 2; }
#if defined(_M_ARM64)
    *(ULONG *)(page + 0xFFC) = 0xD43E0000;                  /* brk #0xf000 */
    f = (CODE)(page + 0xFFC);
#else
    *(USHORT *)(page + 0xFFE) = 0xBE00;                     /* bkpt 0 */
    f = (CODE)(page + 0xFFE + 1);
#endif
    FlushInstructionCache(GetCurrentProcess(), page + 0xFF0, 16);
    f();
    if (g_seen == 1 && g_code == (LONG)EXCEPTION_BREAKPOINT) { say("bkpt: ok"); return 0; }
    if (g_seen) other("bkpt"); else say("bkpt: NO EXCEPTION");
    return 1;
}

static DWORD WINAPI jump(void *p)
{
#if defined(_M_ARM64)
    ((CODE)(ULONG_PTR)0x7FFE0000)();
#else
    ((CODE)(ULONG_PTR)0x7FFE0001)();
#endif
    return 0;
}

LONG NTAPI NtQueryPerformanceCounter(LARGE_INTEGER *Counter, LARGE_INTEGER *Frequency);

static int probe(void)
{
    int i;

    for (i = 0; i < 200000; i += 1) {
        if (NtQueryPerformanceCounter((LARGE_INTEGER *)(ULONG_PTR)0x10000 - 1, NULL) != (LONG)0xC0000005) {
            say("probe: ANOTHER ANSWER");
            return 1;
        }
    }

    if (g_seen) { other("probe"); return 1; }               /* (an exception nobody expected) */
    say("probe: ok");
    return 0;
}

LONG NTAPI NtSetTimerResolution(ULONG Desired, BOOLEAN Set, ULONG *Current);

static int clock(void)
{
    LARGE_INTEGER f, a, b;
    ULONG current = 0, ms;
    char text[80];
    int i;

    NtSetTimerResolution(10000, TRUE, &current);
    Sleep(50);                                              /* the new rate is taken at a tick */
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&a);
    for (i = 0; i < 100; i += 1) Sleep(1);
    QueryPerformanceCounter(&b);
    ms = (ULONG)(((b.QuadPart - a.QuadPart) * 1000) / f.QuadPart);
    if (g_seen) { other("clock"); return 1; }
    wsprintfA(text, "clock: resolution %lu (100 ns), 100 waits of 1 ms took %lu ms: %s", current, ms,
              ms < 500 ? "ok" : "THE CLOCK IS COARSE");
    say(text);
    return ms < 500 ? 0 : 1;
}

static volatile int g_zero, g_ten = 10;

static DWORD WINAPI divide(void *p) { g_ten = g_ten / g_zero; return 0; }

static int divz(void)
{
    HANDLE t = CreateThread(NULL, 0, divide, NULL, 0, NULL);

    /* (the handler continues at the link register of the fault, which inside a helper is in the routine that
       divides: it may divide again. One exception is enough to see; the thread is left to itself.) */
    WaitForSingleObject(t, 3000);
    if (g_seen >= 1 && g_code == (LONG)0xC0000094) { say("div: ok"); return 0; }
    if (g_seen) other("div"); else say("div: NO EXCEPTION, THE DIVISION WENT ON");
    return 1;
}

static int xn(void)
{
#if defined(_M_ARM64)
    say("xn: nothing to show, a page that can be read can be executed on this port");
    return 0;
#else
    HANDLE t = CreateThread(NULL, 0, jump, NULL, 0, NULL);

    if (WaitForSingleObject(t, 5000) != WAIT_OBJECT_0) { say("xn: THE THREAD FAULTS WITHOUT END"); return 1; }
    if (g_seen == 1 && g_code == (LONG)EXCEPTION_ACCESS_VIOLATION) { say("xn: ok"); return 0; }
    if (g_seen) other("xn"); else say("xn: NO EXCEPTION, THE PAGE WAS EXECUTED");
    return 1;
#endif
}

void entry(void)
{
    const char *c = GetCommandLineA();
    int r = 2;

    g_out = GetStdHandle(STD_OUTPUT_HANDLE);
    AddVectoredExceptionHandler(1, handler);
    while (*c && *c != ' ') c += 1;
    while (*c == ' ') c += 1;
    if ((c[0] | 0x20) == 't') r = teb();                    /* (a word may be followed by a space: "teb > file") */
    else if ((c[0] | 0x20) == 'b') r = bkpt();
    else if ((c[0] | 0x20) == 'x') r = xn();
    else if ((c[0] | 0x20) == 'p') r = probe();
    else if ((c[0] | 0x20) == 'c') r = clock();
    else if ((c[0] | 0x20) == 'd') r = divz();
    else say("usage: traptest teb|bkpt|xn|probe|clock|div");
    ExitProcess(r);
}
