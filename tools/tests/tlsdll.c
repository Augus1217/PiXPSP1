/*
 * tlsdll.c: a DLL with thread local storage (__declspec(thread)), for tlstest.c. No C run-time, so the directory
 * of the storage, which the run-time brings, is written out here: the linker takes the symbol _tls_used for it.
 */
#include <windows.h>

ULONG _tls_index = 0;
#pragma data_seg(".tls")
char _tls_start = 0;
#pragma data_seg(".tls$ZZZ")
char _tls_end = 0;
#pragma data_seg()
#pragma const_seg(".rdata$T")
const IMAGE_TLS_DIRECTORY _tls_used = { (ULONG_PTR)&_tls_start, (ULONG_PTR)&_tls_end, (ULONG_PTR)&_tls_index, 0, 0, 0 };
#pragma const_seg()

__declspec(thread) int g_value = 0x5A5A1234;
__declspec(thread) char g_fill[3000] = { 1, 2, 3 };

__declspec(dllexport) int TlsValue(void) { return g_value + g_fill[2]; }
__declspec(dllexport) void TlsSet(int v) { g_value = v; }

BOOL WINAPI DllEntry(HINSTANCE h, DWORD why, void *reserved) { return TRUE; }
