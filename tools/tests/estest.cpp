//
// estest: the event system (es.dll, the EventSystem service) through its public interface: a subscription
// stored, found, stored again, removed; a subscription with fields no honest caller sends; and two filter
// strings that used to exhaust the service. Each line ends in "ok" or "WRONG". With an argument, the output
// goes to that file too.
//
// For the review of 2026-12-30 (docs/review, batch 5c): the service checks what it is sent itself.
//
//   cl -nologo -EHsc estest.cpp -link ole32.lib oleaut32.lib uuid.lib
//

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <eventsys.h>

static FILE *Out;
static int Wrong;

static void Say(const char *What, HRESULT hr, int Good)
{
    printf("%s (%08lx): %s\n", What, (unsigned long)hr, Good ? "ok" : "WRONG");
    if (Out != NULL) {
        fprintf(Out, "%s (%08lx): %s\r\n", What, (unsigned long)hr, Good ? "ok" : "WRONG");
        fflush(Out);
    }
    if (!Good) Wrong++;
}

static long Count(IEventSystem *es, const wchar_t *Criteria, HRESULT *phr)
{
    IUnknown *unk = NULL;
    IEventObjectCollection *col = NULL;
    int ErrorIndex = 0;
    long n = -1;
    BSTR what = SysAllocString(PROGID_EventSubscriptionCollection);    // (the collection; the other name gives an enumerator)
    BSTR crit = SysAllocString(Criteria);

    *phr = es->Query(what, crit, &ErrorIndex, &unk);
    if (SUCCEEDED(*phr) && unk != NULL) {
        HRESULT hrQI = unk->QueryInterface(__uuidof(IEventObjectCollection), (void **)&col);
        if (SUCCEEDED(hrQI)) {
            HRESULT hrCount = col->get_Count(&n);
            if (FAILED(hrCount)) { printf("  (get_Count %08lx)\n", (unsigned long)hrCount); n = -1; }
            col->Release();
        } else {
            printf("  (no IEventObjectCollection: %08lx)\n", (unsigned long)hrQI);
        }
        unk->Release();
    }
    SysFreeString(what);
    SysFreeString(crit);
    return n;
}

static HRESULT Store(IEventSystem *es, const wchar_t *Name, const wchar_t *Subscriber, const wchar_t *Description)
{
    IEventSubscription *sub = NULL;
    HRESULT hr = CoCreateInstance(CLSID_CEventSubscription, NULL, CLSCTX_SERVER, IID_IEventSubscription, (void **)&sub);
    if (FAILED(hr)) return hr;

    BSTR s;
    s = SysAllocString(L"{11111111-2222-3333-4444-5555AAAA0001}"); hr = sub->put_SubscriptionID(s); SysFreeString(s);
    s = SysAllocString(Name); sub->put_SubscriptionName(s); SysFreeString(s);
    s = SysAllocString(L"{D5978620-5B9F-11D1-8DD2-00AA004ABD5E}"); sub->put_EventClassID(s); SysFreeString(s);
    s = SysAllocString(Subscriber); HRESULT hrSub = sub->put_SubscriberCLSID(s); SysFreeString(s);
    if (Description != NULL) { s = SysAllocString(Description); sub->put_Description(s); SysFreeString(s); }
    {
        // (two properties, which the service keeps in a bag beside the subscription)
        VARIANT v;
        VariantInit(&v); v.vt = VT_I4; v.lVal = 5;
        s = SysAllocString(L"number"); sub->PutPublisherProperty(s, &v); SysFreeString(s);
        v.vt = VT_BSTR; v.bstrVal = SysAllocString(L"some text");
        s = SysAllocString(L"text"); sub->PutSubscriberProperty(s, &v); SysFreeString(s);
        VariantClear(&v);
    }

    s = SysAllocString(PROGID_EventSubscription);
    hr = es->Store(s, sub);
    SysFreeString(s);
    sub->Release();
    return FAILED(hrSub) ? hrSub : hr;
}

// A subscriber object of the program's own, for a transient subscription.
class Subscriber : public IUnknown
{
public:
    Subscriber() : m_cRef(1) {}
    STDMETHODIMP QueryInterface(REFIID riid, void **ppv)
    {
        if (riid == IID_IUnknown) { *ppv = this; AddRef(); return S_OK; }
        *ppv = NULL; return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() { return InterlockedIncrement(&m_cRef); }
    STDMETHODIMP_(ULONG) Release() { return InterlockedDecrement(&m_cRef); }
    LONG m_cRef;
};

// A transient subscription: stored with an object of this process as its subscriber, gone when removed.
static void Transient(IEventSystem *es)
{
    static Subscriber subscriber;
    IEventSubscription *sub = NULL;
    HRESULT hr = CoCreateInstance(CLSID_CEventSubscription, NULL, CLSCTX_SERVER, IID_IEventSubscription, (void **)&sub);
    BSTR s;
    long n;
    int ErrorIndex = 0;

    if (FAILED(hr)) { Say("a subscription object", hr, 0); return; }
    s = SysAllocString(L"{11111111-2222-3333-4444-5555AAAA0002}"); sub->put_SubscriptionID(s); SysFreeString(s);
    s = SysAllocString(L"estest transient"); sub->put_SubscriptionName(s); SysFreeString(s);
    s = SysAllocString(L"{D5978620-5B9F-11D1-8DD2-00AA004ABD5E}"); sub->put_EventClassID(s); SysFreeString(s);
    hr = sub->put_SubscriberInterface(&subscriber);
    Say("a subscriber object of this program", hr, SUCCEEDED(hr));
    s = SysAllocString(PROGID_EventSubscription);
    hr = es->Store(s, sub);
    SysFreeString(s);
    sub->Release();
    Say("store a transient subscription", hr, SUCCEEDED(hr));
    n = Count(es, L"SubscriptionName == 'estest transient'", &hr);
    printf("  (%ld of that name, %ld of its identifier, %ld in all)\n", n,
           Count(es, L"SubscriptionID == '{11111111-2222-3333-4444-5555AAAA0002}'", &hr), Count(es, L"ALL", &hr));
    Say("find it", hr, n == 1);
    {
        BSTR what = SysAllocString(PROGID_EventSubscription);
        BSTR crit = SysAllocString(L"SubscriptionName == 'estest transient'");
        hr = es->Remove(what, crit, &ErrorIndex);
        SysFreeString(what);
        SysFreeString(crit);
    }
    Say("remove it", hr, SUCCEEDED(hr));
    n = Count(es, L"SubscriptionName == 'estest transient'", &hr);
    printf("  (%ld of that name)\n", n);
    Say("it is gone", hr, n == 0);
}

int __cdecl main(int argc, char **argv)
{
    IEventSystem *es = NULL;
    HRESULT hr;
    long n0, n;
    static wchar_t big[20000];
    int i, at;

    if (argc > 1) Out = fopen(argv[1], "w");
    CoInitializeEx(NULL, COINIT_MULTITHREADED);

    hr = CoCreateInstance(CLSID_CEventSystem, NULL, CLSCTX_SERVER, IID_IEventSystem, (void **)&es);
    Say("the event system", hr, SUCCEEDED(hr));
    if (FAILED(hr)) return 1;

    // (estest FILE transient: the transient case alone)
    if (argc > 2 && strcmp(argv[2], "transient") == 0) {
        Transient(es);
        printf("estest: %s\n", Wrong ? "FAILED" : "ok");
        if (Out != NULL) fclose(Out);
        return Wrong != 0;
    }

    n0 = Count(es, L"ALL", &hr);
    printf("  (%ld subscriptions)\n", n0);
    Say("query of all subscriptions", hr, SUCCEEDED(hr) && n0 >= 0);

    hr = Store(es, L"estest", L"{00000000-0000-0000-0000-00000000ABCD}", NULL);
    Say("store a subscription", hr, SUCCEEDED(hr));
    n = Count(es, L"SubscriptionName == 'estest'", &hr);
    Say("find it by its name", hr, n == 1);

    hr = Store(es, L"estest", L"{00000000-0000-0000-0000-00000000ABCD}", L"stored a second time");
    Say("store it again, changed", hr, SUCCEEDED(hr));
    n = Count(es, L"SubscriptionName == 'estest'", &hr);
    Say("still one of that name", hr, n == 1);

    Transient(es);

    // a subscriber that is no class identifier: 300 characters went into a buffer of 256 on the stack of
    // whoever fired the event
    for (i = 0; i < 300; i++) big[i] = L'A';
    big[300] = 0;
    hr = Store(es, L"estest", big, NULL);
    Say("a subscriber of 300 characters is refused", hr, FAILED(hr));
    n = Count(es, L"SubscriptionName == 'estest'", &hr);
    Say("and the subscription it was refused for is still there", hr, n == 1);

    // 30 factors of two terms: 2^30 conjunctions when multiplied out
    at = 0;
    for (i = 0; i < 30; i++)
        at += swprintf(big + at, L"%s(SubscriptionName == 'a%d' OR SubscriptionName == 'b%d')", i ? L" AND " : L"", i, i);
    n = Count(es, big, &hr);
    Say("a filter of 30 factors fails", hr, FAILED(hr));

    // 3,000 parentheses
    for (i = 0; i < 3000; i++) big[i] = L'(';
    at = 3000 + swprintf(big + 3000, L"SubscriptionName == 'x'");
    for (i = 0; i < 3000; i++) big[at + i] = L')';
    big[at + 3000] = 0;
    n = Count(es, big, &hr);
    Say("a filter of 3,000 parentheses fails", hr, FAILED(hr));

    {
        int ErrorIndex = 0;
        BSTR what = SysAllocString(PROGID_EventSubscription);
        BSTR crit = SysAllocString(L"SubscriptionName == 'estest'");
        hr = es->Remove(what, crit, &ErrorIndex);
        SysFreeString(what);
        SysFreeString(crit);
    }
    Say("remove it", hr, SUCCEEDED(hr));
    n = Count(es, L"ALL", &hr);
    printf("  (%ld subscriptions)\n", n);
    Say("as many subscriptions as at the start; the service answers", hr, SUCCEEDED(hr) && n == n0);

    es->Release();
    CoUninitialize();
    printf("estest: %s\n", Wrong ? "FAILED" : "ok");
    if (Out != NULL) { fprintf(Out, "estest: %s\r\n", Wrong ? "FAILED" : "ok"); fclose(Out); }
    return Wrong != 0;
}
