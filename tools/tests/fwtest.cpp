// fwtest.cpp: the Internet Connection Firewall by XP's own interfaces.
//   fwtest alg        install the network component MS_ALG, as setup does (netsetup, edc.cpp)
//   fwtest list       the connections, with their firewall
//   fwtest on SECS    firewall on for every LAN connection, SECS later off again (0: it stays on)
//   fwtest off
// Built without the C run-time: a64.sh "cl -nologo -c -Zl -GS- -O1 -Oi- fwtest.cpp && link -nologo -subsystem:console -entry:start
//   -nodefaultlib -out:fwtest.exe fwtest.obj kernel32.lib user32.lib ole32.lib oleaut32.lib"
#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include "netcfgx.h"
#include "netcon.h"
#include "hnetcfg.h"
static const GUID clsidCfg = { 0x5B035261, 0x40F9, 0x11D1, { 0xAA, 0xEC, 0x00, 0x80, 0x5F, 0xC1, 0x27, 0x0E } };
static const GUID iidCfg = { 0xC0E8AE93, 0x306E, 0x11D1, { 0xAA, 0xCF, 0x00, 0x80, 0x5F, 0xC1, 0x27, 0x0E } };
static const GUID iidLock = { 0xC0E8AE9F, 0x306E, 0x11D1, { 0xAA, 0xCF, 0x00, 0x80, 0x5F, 0xC1, 0x27, 0x0E } };
static const GUID iidSetup = { 0xC0E8AE9D, 0x306E, 0x11D1, { 0xAA, 0xCF, 0x00, 0x80, 0x5F, 0xC1, 0x27, 0x0E } };
static const GUID clsService = { 0x4D36E974, 0xE325, 0x11CE, { 0xBF, 0xC1, 0x08, 0x00, 0x2B, 0xE1, 0x03, 0x18 } };
static const GUID clsidShare = { 0x5C63C1AD, 0x3956, 0x4FF8, { 0x84, 0x86, 0x40, 0x03, 0x47, 0x58, 0x31, 0x5B } };
static const GUID iidShare = { 0xC08956B7, 0x1CD3, 0x11D1, { 0xB1, 0xC5, 0x00, 0x80, 0x5F, 0xC1, 0x27, 0x0E } };
static const GUID iidEnumVar = { 0x00020404, 0, 0, { 0xC0, 0, 0, 0, 0, 0, 0, 0x46 } };
static const GUID iidConn = { 0xC08956A1, 0x1CD3, 0x11D1, { 0xB1, 0xC5, 0x00, 0x80, 0x5F, 0xC1, 0x27, 0x0E } };
static const GUID clsidMgr = { 0x46C166AA, 0x3108, 0x11D4, { 0x93, 0x48, 0x00, 0xC0, 0x4F, 0x8E, 0xEB, 0x71 } };
static const GUID iidFw = { 0x85D18B72, 0x3032, 0x11D4, { 0x93, 0x48, 0x00, 0xC0, 0x4F, 0x8E, 0xEB, 0x71 } };
static const GUID iidMgr = { 0x85D18B6C, 0x3032, 0x11D4, { 0x93, 0x48, 0x00, 0xC0, 0x4F, 0x8E, 0xEB, 0x71 } };
static void say(const char* f, ...)
{
	char s[600]; DWORD w; va_list a; va_start(a, f); wvsprintfA(s, f, a); lstrcatA(s, "\r\n");
	WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s, lstrlenA(s), &w, 0);
}
static HRESULT alg()
{
	INetCfg* p; INetCfgLock* l; INetCfgClassSetup* s; INetCfgComponent* c = 0; LPWSTR who = 0; OBO_TOKEN t; BYTE* b = (BYTE*)&t;
	HRESULT hr = CoCreateInstance(clsidCfg, 0, CLSCTX_SERVER, iidCfg, (void**)&p); say("network configuration: %08x", hr); if (FAILED(hr)) return hr;
	hr = p->QueryInterface(iidLock, (void**)&l); if (FAILED(hr)) return hr;
	hr = l->AcquireWriteLock(15000, L"fwtest", &who); say("lock: %08x %S", hr, who ? who : L""); if (hr != S_OK) return hr;
	hr = p->Initialize(0); say("initialize: %08x", hr);
	if (SUCCEEDED(hr)) {
		if (p->FindComponent(L"ms_alg", &c) == S_OK) say("ms_alg is there");
		else {
			hr = p->QueryNetCfgClass(&clsService, iidSetup, (void**)&s); say("class: %08x", hr);
			for (int i = 0; i < sizeof t; i++) ((volatile BYTE*)b)[i] = 0;
			t.Type = OBO_USER;
			if (SUCCEEDED(hr)) { hr = s->Install(L"ms_alg", &t, 0, 0, 0, 0, &c); say("install: %08x", hr); }
			if (SUCCEEDED(hr)) { hr = p->Apply(); say("apply: %08x", hr); }
		}
		p->Uninitialize();
	}
	l->ReleaseWriteLock();
	return hr;
}
// as the Advanced page of a connection does it (netshell, lanui.cpp): INetSharingConfiguration asks the person at the screen first
static HRESULT change(INetConnection* c, BOOL on)
{
	IHNetCfgMgr* m; IHNetConnection* h; IHNetFirewalledConnection* f;
	HRESULT hr = CoCreateInstance(clsidMgr, 0, CLSCTX_ALL, iidMgr, (void**)&m); if (FAILED(hr)) return hr;
	hr = m->GetIHNetConnectionForINetConnection(c, &h); if (FAILED(hr)) return hr;
	if (on) return h->Firewall(&f);
	hr = h->GetControlInterface(iidFw, (void**)&f);
	return FAILED(hr) ? hr : f->Unfirewall();
}
static HRESULT each(int what)	// 0 list, 1 on, 2 off
{
	INetSharingManager* m; INetSharingEveryConnectionCollection* e; IUnknown* u; IEnumVARIANT* v; VARIANT x; ULONG n; VARIANT_BOOL f;
	HRESULT hr = CoCreateInstance(clsidShare, 0, CLSCTX_SERVER, iidShare, (void**)&m); say("sharing manager: %08x", hr); if (FAILED(hr)) return hr;
	hr = m->get_EnumEveryConnection(&e); say("connections: %08x", hr); if (FAILED(hr)) return hr;
	hr = e->get__NewEnum(&u); if (FAILED(hr)) return hr;
	hr = u->QueryInterface(iidEnumVar, (void**)&v); if (FAILED(hr)) return hr;
	VariantInit(&x);
	while (v->Next(1, &x, &n) == S_OK) {
		INetConnection* c; INetConnectionProps* p; INetSharingConfiguration* s; BSTR name = 0; NETCON_MEDIATYPE mt = NCM_NONE;
		if (FAILED(x.punkVal->QueryInterface(iidConn, (void**)&c))) continue;
		if (SUCCEEDED(m->get_NetConnectionProps(c, &p))) { p->get_Name(&name); p->get_MediaType(&mt); }
		hr = m->get_INetSharingConfigurationForINetConnection(c, &s);
		if (FAILED(hr)) { say("%S: %08x", name ? name : L"?", hr); continue; }
		if (what && mt == NCM_LAN) { hr = change(c, what == 1); say("%S: %s %08x", name, what == 1 ? "on" : "off", hr); }
		f = 0; hr = s->get_InternetFirewallEnabled(&f); say("%S, medium %d: firewall %s (%08x)", name ? name : L"?", mt, f ? "ON" : "off", hr);
		VariantClear(&x);
	}
	return S_OK;
}
extern "C" void start()
{
	char* a = GetCommandLineA(); int secs = 0;
	while (*a && *a != ' ') a++; while (*a == ' ') a++;
	CoInitializeEx(0, COINIT_APARTMENTTHREADED);
	CoInitializeSecurity(0, -1, 0, 0, RPC_C_AUTHN_LEVEL_DEFAULT, RPC_C_IMP_LEVEL_IMPERSONATE, 0, 0, 0);
	if (a[0] == 'a') alg();
	else if (a[0] == 'l') each(0);
	else if (a[0] == 'o' && a[1] == 'f') each(2);
	else { for (a += 2; *a; a++) if (*a >= '0' && *a <= '9') secs = secs * 10 + *a - '0'; each(1); if (secs) { Sleep(secs * 1000); each(2); } }
	say("end"); ExitProcess(0);
}
