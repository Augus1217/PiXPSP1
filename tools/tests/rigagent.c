// rigagent.c: the hand of a test script inside a guest: a service that takes one request a connection on TCP 2323.
// FOR TEST GUESTS ONLY: it runs anything as SYSTEM for whoever connects. Never on a card, never on a real network.
//   R COMMAND          cmd /c COMMAND as SYSTEM in session 0; what it prints comes back
//   S SESSION COMMAND  the same as the user of SESSION, on their desktop (not waited for); the process id comes back
//   P SIZE PATH        SIZE bytes that follow the line are written to PATH
//   G PATH             the file PATH comes back
//   M FROM TO          at the next start of the system FROM takes the place of TO (before Windows File Protection runs)
//   X r / X s          the machine restarts / shuts down
//   rigagent install   makes and starts the service (automatic); rigagent run: without a service
//   cl rigagent.c advapi32.lib ws2_32.lib user32.lib
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

typedef BOOL (WINAPI *PFNQUT)(ULONG, PHANDLE);
static SERVICE_STATUS_HANDLE g_h;
static SERVICE_STATUS g_s;

static void Say(SOCKET s, const char *f, DWORD a) { char b[200]; send(s, b, _snprintf(b, sizeof(b), f, a), 0); }

static void Run(SOCKET s, char *cmd)
{
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    STARTUPINFOA si; PROCESS_INFORMATION pi; HANDLE r, w, nul; char line[4200], b[4096]; DWORD n;
    if (!CreatePipe(&r, &w, &sa, 0)) return;
    SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0);
    nul = CreateFileA("NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si); si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = nul; si.hStdOutput = w; si.hStdError = w;
    _snprintf(line, sizeof(line), "cmd.exe /c %s", cmd); line[sizeof(line) - 1] = 0;
    if (!CreateProcessA(NULL, line, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, "C:\\", &si, &pi)) Say(s, "no process: %lu\n", GetLastError());
    else { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    CloseHandle(w); CloseHandle(nul);
    while (ReadFile(r, b, sizeof(b), &n, NULL) && n) if (send(s, b, n, 0) <= 0) break;
    CloseHandle(r);
}

static void InSession(SOCKET s, char *arg)
{
    PFNQUT q = (PFNQUT)GetProcAddress(LoadLibraryA("wtsapi32.dll"), "WTSQueryUserToken");
    HANDLE t; STARTUPINFOA si; PROCESS_INFORMATION pi; char line[4200]; char *cmd = strchr(arg, ' ');
    if (!cmd || !q) { Say(s, "bad request\n", 0); return; }
    if (!q(atoi(arg), &t)) { Say(s, "no token: %lu\n", GetLastError()); return; }
    ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si); si.lpDesktop = "winsta0\\default";
    _snprintf(line, sizeof(line), "%s", cmd + 1); line[sizeof(line) - 1] = 0;
    if (!CreateProcessAsUserA(t, NULL, line, NULL, NULL, FALSE, 0, NULL, "C:\\", &si, &pi)) Say(s, "no process: %lu\n", GetLastError());
    else { Say(s, "pid %lu\n", pi.dwProcessId); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    CloseHandle(t);
}

// (shutdown.exe wants the privilege for remote shutdowns too, which LocalSystem has not)
static void Shut(SOCKET s, char *how)
{
    HANDLE t; TOKEN_PRIVILEGES p;
    OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &t);
    p.PrivilegeCount = 1; p.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    LookupPrivilegeValueA(NULL, "SeShutdownPrivilege", &p.Privileges[0].Luid);
    AdjustTokenPrivileges(t, FALSE, &p, 0, NULL, NULL); CloseHandle(t);
    if (InitiateSystemShutdownA(NULL, NULL, 0, TRUE, how[0] == 'r')) Say(s, "shutting down\n", 0);
    else Say(s, "no shutdown: %lu\n", GetLastError());
}

static DWORD WINAPI One(void *p)
{
    SOCKET s = (SOCKET)p; char l[4096], b[16384]; int n = 0, k; DWORD d, left; HANDLE f; char *path;
    while (n < (int)sizeof(l) - 1 && recv(s, l + n, 1, 0) == 1 && l[n] != '\n') n++;
    l[n] = 0; if (n && l[n - 1] == '\r') l[n - 1] = 0;
    if (l[0] == 'R') Run(s, l + 2);
    else if (l[0] == 'S') InSession(s, l + 2);
    else if (l[0] == 'X') Shut(s, l + 2);
    else if (l[0] == 'M' && (path = strchr(l + 2, ' ')) != NULL) {
        *path++ = 0;
        if (MoveFileExA(l + 2, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_DELAY_UNTIL_REBOOT)) Say(s, "at the next start\n", 0);
        else Say(s, "not moved: %lu\n", GetLastError());
    }
    else if (l[0] == 'P' && (path = strchr(l + 2, ' ')) != NULL) {
        left = strtoul(l + 2, NULL, 10); path++;
        f = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_FLAG_WRITE_THROUGH, NULL);
        if (f == INVALID_HANDLE_VALUE) Say(s, "not written: %lu\n", GetLastError());
        else { while (left && (k = recv(s, b, left < sizeof(b) ? (int)left : (int)sizeof(b), 0)) > 0) { WriteFile(f, b, k, &d, NULL); left -= k; }
               FlushFileBuffers(f); CloseHandle(f); Say(s, "%lu bytes missing\n", left); }
    } else if (l[0] == 'G') {
        f = CreateFileA(l + 2, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (f != INVALID_HANDLE_VALUE) { while (ReadFile(f, b, sizeof(b), &d, NULL) && d) if (send(s, b, d, 0) <= 0) break; CloseHandle(f); }
    }
    shutdown(s, SD_SEND); closesocket(s); return 0;
}

static void Serve(void)
{
    WSADATA w; SOCKET l, s; struct sockaddr_in a; HANDLE t;
    WSAStartup(0x0202, &w); l = socket(AF_INET, SOCK_STREAM, 0);
    ZeroMemory(&a, sizeof(a)); a.sin_family = AF_INET; a.sin_port = htons(2323);
    while (bind(l, (struct sockaddr *)&a, sizeof(a)) != 0) Sleep(1000);
    listen(l, 20);
    while ((s = accept(l, NULL, NULL)) != INVALID_SOCKET) if ((t = CreateThread(NULL, 0, One, (void *)s, 0, NULL)) != NULL) CloseHandle(t);
}

static void WINAPI Ctl(DWORD c) { if (c == SERVICE_CONTROL_STOP || c == SERVICE_CONTROL_SHUTDOWN) g_s.dwCurrentState = SERVICE_STOPPED; SetServiceStatus(g_h, &g_s); if (g_s.dwCurrentState == SERVICE_STOPPED) ExitProcess(0); }
static void WINAPI Main(DWORD c, char **v)
{
    g_h = RegisterServiceCtrlHandlerA("rigagent", Ctl);
    g_s.dwServiceType = SERVICE_WIN32_OWN_PROCESS; g_s.dwCurrentState = SERVICE_RUNNING; g_s.dwControlsAccepted = SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN;
    SetServiceStatus(g_h, &g_s); Serve();
}

int main(int c, char **v)
{
    SERVICE_TABLE_ENTRYA t[2] = { { "rigagent", Main }, { NULL, NULL } }; char p[MAX_PATH]; SC_HANDLE m, s;
    if (c > 1 && !strcmp(v[1], "run")) { Serve(); return 0; }
    if (c > 1) {
        GetModuleFileNameA(NULL, p, sizeof(p)); m = OpenSCManagerA(NULL, NULL, SC_MANAGER_ALL_ACCESS);
        s = CreateServiceA(m, "rigagent", "rigagent", SERVICE_ALL_ACCESS, SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START, SERVICE_ERROR_NORMAL, p, NULL, NULL, "Tcpip\0", NULL, NULL);
        if (!s) s = OpenServiceA(m, "rigagent", SERVICE_ALL_ACCESS);
        printf("service %s, start %d, error %lu\n", s ? "made" : "not made", StartServiceA(s, 0, NULL), GetLastError()); return 0;
    }
    StartServiceCtrlDispatcherA(t); return 0;
}
